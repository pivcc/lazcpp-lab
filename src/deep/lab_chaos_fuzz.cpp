// Phase 5 Suite 15: Deterministic Stateful Chaos Monkey (CF1 + WAL) & Mutation LFM/TPF0 Fuzzer (CF2)
// Runs as an isolated subprocess binary (`lab_chaos_fuzz`).

#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"

#include <atomic>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

std::vector<uint8_t> buildSeedTpf0() {
    std::vector<uint8_t> b = {'T', 'P', 'F', '0'};
    auto putS = [&](const std::string &s) {
        b.push_back(static_cast<uint8_t>(s.size() & 0xFFu));
        b.insert(b.end(), s.begin(), s.end());
    };
    putS("TForm");
    putS("SeedBinForm");
    putS("Caption"); b.push_back(6); putS("SeedTPF0");
    b.push_back(0); // end props
    putS("TButton");
    putS("SeedBtn");
    putS("Caption"); b.push_back(6); putS("OK");
    b.push_back(0); // end child props
    b.push_back(0); // end child children
    b.push_back(0); // end root children
    return b;
}

struct ChildRec {
    LazHandle h = nullptr;
    LazHandle parentForm = nullptr;
    std::string cls;
};

struct FormSlot {
    laz::Owned<laz::Form> form;
    bool dark = false;
    std::vector<ChildRec> children;
};

struct WorkersJoinGuard {
    std::vector<std::thread> &threads;
    ~WorkersJoinGuard() {
        for (auto &w : threads) {
            if (w.joinable()) w.join();
        }
    }
};

int runChaosMonkey(laz::Runtime &rt, uint64_t seed, int steps, const std::string &walPath) {
    std::ofstream wal;
    if (!walPath.empty()) {
        std::filesystem::path wp = lab::utf8Path(walPath);
        std::error_code ec;
        if (!wp.parent_path().empty()) std::filesystem::create_directories(wp.parent_path(), ec);
        wal.open(wp, std::ios::binary | std::ios::trunc);
    }
    auto logStep = [&](int step, const char *op, const std::string &detail) {
        if (wal.is_open()) {
            wal << "seed=" << seed << " step=" << step << " op=" << op << " " << detail << "\n";
            wal.flush();
        }
    };

    std::mt19937_64 rng(seed);
    std::vector<FormSlot> pool;
    auto sharedHits = std::make_shared<std::atomic<int>>(0);
    auto asyncPending = std::make_shared<std::atomic<int>>(0);
    std::vector<std::thread> workers;
    WorkersJoinGuard joinGuard{workers};

    static const char *kClasses[] = {
        "TButton", "TEdit", "TMemo", "TLabel", "TCheckBox", "TListBox",
        "TPanel", "TProgressBar", "TTrackBar", "TStringGrid", "TTreeView",
        "TSpinEdit", "TPageControl"
    };
    constexpr int kNumClasses = static_cast<int>(sizeof(kClasses) / sizeof(kClasses[0]));

    auto ensureForm = [&]() -> size_t {
        if (pool.empty()) {
            FormSlot s;
            s.form = laz::Form::createStandalone();
            s.form->setStr("Position", "poDesigned").bounds(40, 40, 420, 280);
            s.form->show();
            pool.push_back(std::move(s));
        }
        return static_cast<size_t>(rng() % pool.size());
    };

    for (int step = 0; step < steps; ++step) {
        int op = static_cast<int>(rng() % 12);
        switch (op) {
            case 0: { // Create or close form (pool size 1..3)
                if (pool.size() < 3) {
                    logStep(step, "create_form", "pool=" + std::to_string(pool.size()));
                    FormSlot s;
                    s.form = laz::Form::createStandalone();
                    int off = static_cast<int>(pool.size()) * 30;
                    s.form->setStr("Position", "poDesigned").bounds(40 + off, 40 + off, 420, 280);
                    s.form->show();
                    pool.push_back(std::move(s));
                } else {
                    size_t idx = static_cast<size_t>(rng() % pool.size());
                    logStep(step, "destroy_form", "idx=" + std::to_string(idx));
                    LazHandle closingRaw = pool[idx].form->raw();
                    // Re-parent any control from other forms that was reparented onto closingRaw
                    for (size_t oi = 0; oi < pool.size(); ++oi) {
                        if (oi == idx) continue;
                        for (auto &ch : pool[oi].children) {
                            if (ch.parentForm == closingRaw) {
                                LAZ_INVOKE(laz_set_parent, ch.h, pool[oi].form->raw());
                                ch.parentForm = pool[oi].form->raw();
                            }
                        }
                    }
                    pool[idx].form->hide();
                    pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(idx));
                }
                break;
            }
            case 1: { // Create random control
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                if (slot.children.size() < 24) {
                    const char *cls = kClasses[rng() % kNumClasses];
                    logStep(step, "create_ctrl", cls);
                    LazHandle h = LAZ_INVOKE(laz_create_control, cls, slot.form->raw(), slot.form->raw());
                    if (h) {
                        int x = static_cast<int>(rng() % 280);
                        int y = static_cast<int>(rng() % 180);
                        LAZ_INVOKE(laz_set_bounds, h, x, y, 110, 28);
                        slot.children.push_back({h, slot.form->raw(), cls});
                    }
                }
                break;
            }
            case 2: { // Destroy random control
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                if (!slot.children.empty()) {
                    size_t ci = static_cast<size_t>(rng() % slot.children.size());
                    logStep(step, "destroy_ctrl", slot.children[ci].cls);
                    LazHandle h = slot.children[ci].h;
                    slot.children.erase(slot.children.begin() + static_cast<std::ptrdiff_t>(ci));
                    LAZ_INVOKE(laz_free, h);
                }
                break;
            }
            case 3: { // Reparent random control across forms
                if (pool.size() >= 2) {
                    size_t src = static_cast<size_t>(rng() % pool.size());
                    size_t dst = (src + 1) % pool.size();
                    if (!pool[src].children.empty()) {
                        size_t ci = static_cast<size_t>(rng() % pool[src].children.size());
                        auto &rec = pool[src].children[ci];
                        logStep(step, "reparent", rec.cls);
                        LAZ_INVOKE(laz_set_parent, rec.h, pool[dst].form->raw());
                        rec.parentForm = pool[dst].form->raw();
                        // Ownership stays with src form; closing dst re-parents back to src before destroy
                    }
                }
                break;
            }
            case 4: { // Handle-recreating property mutation (PasswordChar / ScrollBars / BorderStyle)
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                if (!slot.children.empty()) {
                    size_t ci = static_cast<size_t>(rng() % slot.children.size());
                    auto &c = slot.children[ci];
                    if (c.cls == "TEdit") {
                        int ch = (rng() % 2 == 0) ? '*' : 0;
                        logStep(step, "recreate_edit", "pwd=" + std::to_string(ch));
                        LAZ_INVOKE(laz_prop_set_int, c.h, "PasswordChar", ch);
                    } else if (c.cls == "TMemo") {
                        const char *sb = (rng() % 2 == 0) ? "ssBoth" : "ssNone";
                        logStep(step, "recreate_memo", sb);
                        LAZ_INVOKE(laz_prop_set_str, c.h, "ScrollBars", sb);
                    } else {
                        const char *bs = (rng() % 2 == 0) ? "bsSizeable" : "bsDialog";
                        logStep(step, "recreate_form", bs);
                        slot.form->borderStyle(bs);
                    }
                }
                break;
            }
            case 5: { // Data mutation (Text / Items / Grid / Tree / Spin / Progress)
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                if (!slot.children.empty()) {
                    size_t ci = static_cast<size_t>(rng() % slot.children.size());
                    auto &c = slot.children[ci];
                    logStep(step, "mutate_data", c.cls);
                    if (c.cls == "TEdit") {
                        LAZ_INVOKE(laz_prop_set_str, c.h, "Text", ("T-" + std::to_string(step)).c_str());
                    } else if (c.cls == "TListBox") {
                        LazHandle items = LAZ_INVOKE(laz_prop_get_obj, c.h, "Items");
                        if (items) {
                            if (LAZ_INVOKE(laz_strings_count, items) > 8) LAZ_INVOKE(laz_strings_clear, items);
                            else LAZ_INVOKE(laz_strings_add, items, ("Item-" + std::to_string(step)).c_str());
                        }
                    } else if (c.cls == "TStringGrid") {
                        LAZ_INVOKE(laz_grid_set_cell, c.h, 0, 0, ("Cell-" + std::to_string(step)).c_str());
                    } else if (c.cls == "TTreeView") {
                        if (LAZ_INVOKE(laz_tree_count, c.h) > 10) LAZ_INVOKE(laz_tree_clear, c.h);
                        else LAZ_INVOKE(laz_tree_add_root, c.h, ("Node-" + std::to_string(step)).c_str());
                    } else if (c.cls == "TProgressBar") {
                        LAZ_INVOKE(laz_prop_set_int, c.h, "Position", static_cast<int64_t>(rng() % 101));
                    } else if (c.cls == "TSpinEdit") {
                        LAZ_INVOKE(laz_prop_set_int, c.h, "Value", static_cast<int64_t>(rng() % 50));
                    } else {
                        LAZ_INVOKE(laz_prop_set_str, c.h, "Caption", ("Cap-" + std::to_string(step)).c_str());
                    }
                }
                break;
            }
            case 6: { // Toggle dark theme
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                slot.dark = !slot.dark;
                logStep(step, "theme_toggle", slot.dark ? "dark" : "light");
                slot.form->applyDarkTheme(slot.dark);
                break;
            }
            case 7: { // Rebind or clear OnClick callback
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                if (!slot.children.empty()) {
                    size_t ci = static_cast<size_t>(rng() % slot.children.size());
                    auto &c = slot.children[ci];
                    if (c.cls == "TButton") {
                        laz::Button btn(c.h);
                        if (rng() % 3 == 0) {
                            logStep(step, "clear_event", "OnClick");
                            btn.clearEvent("OnClick");
                        } else {
                            logStep(step, "bind_and_click", "OnClick");
                            btn.onClick([sharedHits]() { sharedHits->fetch_add(1); });
                            btn.click();
                        }
                    }
                }
                break;
            }
            case 8: { // Ephemeral self-destroying button inside OnClick
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                logStep(step, "self_destroy_btn", "click");
                auto ephem = slot.form->add<laz::Button>("Boom").bounds(10, 10, 60, 24);
                LazHandle eh = ephem.raw();
                ephem.onClick([eh, sharedHits]() {
                    sharedHits->fetch_add(1);
                    LAZ_INVOKE(laz_free, eh);
                });
                ephem.click();
                break;
            }
            case 9: { // Background worker postToUI / AliveToken
                if (workers.size() < 4) {
                    size_t fi = ensureForm();
                    auto token = pool[fi].form->aliveToken();
                    asyncPending->fetch_add(1);
                    logStep(step, "worker_post", "aliveToken");
                    workers.emplace_back([&rt, token, sharedHits, asyncPending]() {
                        // Decrement asyncPending ONLY when the UI task executes OR is destroyed on cancel
                        std::shared_ptr<void> pendingGuard(nullptr, [asyncPending](void *) {
                            asyncPending->fetch_sub(1);
                        });
                        try {
                            rt.postToUI(token, [sharedHits, pendingGuard]() {
                                sharedHits->fetch_add(1);
                            });
                        } catch (...) {
                            // pendingGuard destructor decrements asyncPending automatically
                        }
                    });
                } else {
                    for (auto &w : workers) if (w.joinable()) w.join();
                    workers.clear();
                }
                break;
            }
            case 10: { // Resize / state change
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                int w = 240 + static_cast<int>(rng() % 360);
                int h = 160 + static_cast<int>(rng() % 240);
                logStep(step, "resize", std::to_string(w) + "x" + std::to_string(h));
                slot.form->bounds(50, 50, w, h);
                break;
            }
            case 11:
            default: {
                logStep(step, "pump", "");
                laz::Application::instance().processMessages();
                break;
            }
        }
        if (step % 25 == 0) {
            laz::Application::instance().processMessages();
        }
    }

    for (auto &w : workers) if (w.joinable()) w.join();
    workers.clear();
    bool drained = lab::LabDriver::waitUntil([&]() { return asyncPending->load() == 0; }, 5000, 5);
    laz::Application::instance().processMessages();

    // Clean teardown
    for (auto &slot : pool) {
        if (slot.form) slot.form->hide();
    }
    pool.clear();
    lab::LabDriver::yield(6, 4);

    if (wal.is_open()) wal.close();

    int64_t cbAfter = laz::Runtime::activeCallbackCount();
    if (!drained || cbAfter != 0) {
        std::cout << "[FAIL ] chaos_fuzz/CF1_stateful_chaos_monkey | seed=" << seed
                  << " steps=" << steps << " drained=" << (drained ? "yes" : "no")
                  << " callbackLeak=" << cbAfter << "\n" << std::flush;
        return 1;
    }
    std::cout << "[PASS ] chaos_fuzz/CF1_stateful_chaos_monkey | seed=" << seed
              << " steps=" << steps << " cbHits=" << sharedHits->load() << " cbAfter=0\n" << std::flush;
    return 0;
}

int runLfmTpf0Fuzzer(uint64_t seed, int iters, const std::string &sourceDir) {
    lab::TempDirGuard tmpDir("lazcpp_lab_cf2_fuzz");

    // Load seeds: ComplexLayout.lfm (required), minimal multi-widget LFM, and binary TPF0
    std::vector<std::vector<uint8_t>> seeds;
    std::filesystem::path complexPath = lab::utf8Path(sourceDir) / "forms" / "ComplexLayout.lfm";
    if (!std::filesystem::is_regular_file(complexPath)) {
        std::cout << "[FAIL ] chaos_fuzz/CF2_lfm_tpf0_mutation_fuzzer | missing required fixture: "
                  << lab::toUtf8(complexPath) << "\n" << std::flush;
        return 1;
    }
    {
        std::ifstream f(complexPath, std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (bytes.empty()) {
            std::cout << "[FAIL ] chaos_fuzz/CF2_lfm_tpf0_mutation_fuzzer | empty fixture ComplexLayout.lfm\n" << std::flush;
            return 1;
        }
        seeds.push_back(std::move(bytes));
    }
    {
        const std::string simple =
            "object SeedF: TForm\n  Width = 300\n  Height = 200\n"
            "  object B1: TButton\n    Caption = 'Hi'\n  end\nend\n";
        seeds.emplace_back(simple.begin(), simple.end());
    }
    seeds.push_back(buildSeedTpf0());

    std::mt19937_64 rng(seed ^ 0x9E3779B97F4A7C15ULL);
    int diskTested = 0;

    for (int i = 0; i < iters; ++i) {
        std::vector<uint8_t> buf = seeds[rng() % seeds.size()];
        int mut = static_cast<int>(rng() % 7);
        switch (mut) {
            case 0: // Random bit/byte flips
                for (int k = 0; k < 4 && !buf.empty(); ++k) {
                    buf[rng() % buf.size()] ^= static_cast<uint8_t>(1u << (rng() % 8));
                }
                break;
            case 1: // Random truncation
                if (buf.size() > 1) buf.resize(rng() % buf.size());
                break;
            case 2: // Delete random slice (cuts object/end/item tokens)
                if (buf.size() > 12) {
                    size_t p = rng() % (buf.size() - 6);
                    size_t len = 1 + (rng() % std::min<size_t>(24, buf.size() - p));
                    buf.erase(buf.begin() + static_cast<std::ptrdiff_t>(p),
                              buf.begin() + static_cast<std::ptrdiff_t>(p + len));
                }
                break;
            case 3: { // 200-level deep nesting bomb
                std::string deep;
                deep.reserve(4096);
                deep += "object DeepRoot: TForm\n";
                for (int d = 0; d < 200; ++d) {
                    deep += "object P" + std::to_string(d) + ": TPanel\n";
                }
                for (int d = 0; d < 195; ++d) deep += "end\n"; // also mismatched end
                buf.assign(deep.begin(), deep.end());
                break;
            }
            case 4: // Inject invalid UTF-8 / NUL / control bytes
                if (!buf.empty()) {
                    size_t p = rng() % buf.size();
                    buf[p] = (rng() % 2 == 0) ? 0x00 : 0xFE;
                    if (p + 1 < buf.size()) buf[p + 1] = 0xFF;
                }
                break;
            case 5: { // Corrupt TPF0 stream with random header/tag mutations
                buf = buildSeedTpf0();
                if (buf.size() > 5) {
                    size_t p = 4 + (rng() % (buf.size() - 4));
                    buf[p] = static_cast<uint8_t>(rng() & 0xFFu);
                }
                break;
            }
            case 6:
            default: { // Duplicate component names + bogus property values
                const std::string dup =
                    "object DupForm: TForm\n"
                    "  object Same: TButton\n    Left = 999999999999\n  end\n"
                    "  object Same: TButton\n    Align = alNoSuchEnum\n  end\n"
                    "end\n";
                buf.assign(dup.begin(), dup.end());
                break;
            }
        }

        auto form = laz::Form::createStandalone();
        if (!buf.empty()) {
            (void)LAZ_INVOKE(laz_load_lfm_memory, form->raw(), buf.data(), static_cast<int32_t>(buf.size()));
        }
        if (i % 50 == 0) {
            auto fp = tmpDir.child("mut_" + std::to_string(i) + ".lfm");
            {
                std::ofstream ofs(fp, std::ios::binary | std::ios::trunc);
                if (!buf.empty()) ofs.write(reinterpret_cast<const char *>(buf.data()), static_cast<std::streamsize>(buf.size()));
            }
            auto fDisk = laz::Form::createStandalone();
            (void)LAZ_INVOKE(laz_load_lfm_file, fDisk->raw(), lab::toUtf8(fp).c_str());
            ++diskTested;
        }
    }

    // Recovery check: valid LFM must still load cleanly with issues=0 after fuzz storm!
    {
        auto goodForm = laz::Form::createStandalone();
        int32_t rc = LAZ_INVOKE(laz_load_lfm_file, goodForm->raw(), lab::toUtf8(complexPath).c_str());
        if (rc != LAZ_OK) {
            std::cout << "[FAIL ] chaos_fuzz/CF2_lfm_tpf0_mutation_fuzzer | recovery ComplexLayout.lfm failed rc="
                      << rc << "\n" << std::flush;
            return 1;
        }
        goodForm->show();
        lab::LabDriver::yield(4, 4);
        auto rep = laz::inspect::checkLayout(*goodForm);
        goodForm->hide();
        if (!rep.ok()) {
            std::cout << "[FAIL ] chaos_fuzz/CF2_lfm_tpf0_mutation_fuzzer | post-fuzz recovery layout broken\n"
                      << std::flush;
            return 1;
        }
    }

    std::cout << "[PASS ] chaos_fuzz/CF2_lfm_tpf0_mutation_fuzzer | seed=" << seed
              << " iters=" << iters << " diskIters=" << diskTested << " recovery=ok\n" << std::flush;
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    uint64_t seed = 42;
    int steps = 1000;
    int fuzzIters = 500;
    std::string walPath;
    std::string sourceDir = LAZCPP_LAB_SOURCE_DIR;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--dll" && i + 1 < argc) dllPath = argv[++i];
        else if (a == "--seed" && i + 1 < argc) seed = static_cast<uint64_t>(std::strtoull(argv[++i], nullptr, 10));
        else if (a == "--steps" && i + 1 < argc) steps = std::max(10, std::atoi(argv[++i]));
        else if (a == "--fuzz-iters" && i + 1 < argc) fuzzIters = std::max(10, std::atoi(argv[++i]));
        else if (a == "--wal" && i + 1 < argc) walPath = argv[++i];
        else if (a == "--source-dir" && i + 1 < argc) sourceDir = argv[++i];
    }

    try {
        laz::Runtime rt(dllPath);
        auto app = laz::Application::instance();
        app.title("lab_chaos_fuzz").initialize();

        int fail = 0;
        fail += runChaosMonkey(rt, seed, steps, walPath);
        fail += runLfmTpf0Fuzzer(seed, fuzzIters, sourceDir);
        return fail == 0 ? 0 : 1;
    } catch (const std::exception &ex) {
        std::cerr << "FATAL: " << ex.what() << "\n";
        return 2;
    }
}
