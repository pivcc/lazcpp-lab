// Local extreme torture binary (`lab_extreme_chaos`):
// 1) Multi-seed chaos monkey targeting LAB-21 family (resize/scroll/mutate -> IMMEDIATE destroy before pump)
// 2) Synchronous callback re-entrancy self/parent/sibling destruction storms (OnClick/OnChange/OnResize/OnTimer)
// 3) Full complex/heavy widget pool (StringGrid/TreeView/ListView/ScrollBox/Memo/ListBox/ComboBox/PageControl/Splitter/SynEdit/Chart/LedGauge)
// 4) Hostile environment tests: extreme geometry, invalid UTF-8/ZWJ/bidi/128KB strings, pathological paths, NaN/Inf/INT_MIN/MAX props.

#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {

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

// Hostile probes: extreme geometry, pathological text, pathological paths, NaN/Inf/overflow props.
int runHostileProbes(const std::string &sourceDir) {
    int fails = 0;

    // H1: LAB-21-class immediate destroy AFTER resize/content mutation (BEFORE processMessages) across ALL scrollable/container controls!
    {
        static const char *kScrollables[] = {
            "TStringGrid", "TTreeView", "TListView", "TScrollBox", "TMemo",
            "TListBox", "TComboBox", "TPageControl", "TSplitter", "TPanel",
            "TSynEdit", "TChart", "TLazLedGauge"
        };
        for (const char *cls : kScrollables) {
            for (int round = 0; round < 5; ++round) {
                auto f = laz::Form::createStandalone();
                f->setStr("Position", "poDesigned").bounds(30, 30, 360, 260);
                LazHandle c = LAZ_INVOKE(laz_create_control, cls, f->raw(), f->raw());
                if (!c) break; // class not registered in this build
                LAZ_INVOKE(laz_prop_set_int, c, "Align", static_cast<int64_t>(LAZ_AL_CLIENT));
                if (std::strcmp(cls, "TMemo") == 0) {
                    LAZ_INVOKE(laz_prop_set_str, c, "ScrollBars", "ssBoth");
                    LazHandle lines = LAZ_INVOKE(laz_prop_get_obj, c, "Lines");
                    if (lines) {
                        for (int k = 0; k < 40; ++k) LAZ_INVOKE(laz_strings_add, lines, "Line with text to force scrollbars");
                    }
                } else if (std::strcmp(cls, "TStringGrid") == 0) {
                    LAZ_INVOKE(laz_prop_set_int, c, "ColCount", 25);
                    LAZ_INVOKE(laz_prop_set_int, c, "RowCount", 60);
                    LAZ_INVOKE(laz_grid_set_cell, c, 1, 1, "TriggerScroll");
                } else if (std::strcmp(cls, "TTreeView") == 0) {
                    for (int k = 0; k < 30; ++k) LAZ_INVOKE(laz_tree_add_root, c, "LongTreeNodeNameToForceScrollbars_123456");
                    LAZ_INVOKE(laz_tree_full_expand, c);
                } else if (std::strcmp(cls, "TListView") == 0) {
                    LAZ_INVOKE(laz_prop_set_str, c, "ViewStyle", "vsReport");
                    LAZ_INVOKE(laz_lv_add_column, c, "ColA", 180);
                    for (int k = 0; k < 30; ++k) LAZ_INVOKE(laz_lv_add_item, c, "ListViewItemRowToScroll");
                } else if (std::strcmp(cls, "TListBox") == 0) {
                    LazHandle items = LAZ_INVOKE(laz_prop_get_obj, c, "Items");
                    if (items) {
                        for (int k = 0; k < 40; ++k) LAZ_INVOKE(laz_strings_add, items, "ListItemLongText_1234567890");
                    }
                } else if (std::strcmp(cls, "TScrollBox") == 0) {
                    LazHandle inner = LAZ_INVOKE(laz_create_control, "TPanel", f->raw(), c);
                    if (inner) LAZ_INVOKE(laz_set_bounds, inner, 0, 0, 900, 900);
                }
                f->show();
                // Trigger layout/scroll resize storm, then IMMEDIATELY destroy BEFORE processMessages!
                f->bounds(30, 30, 140 + round * 40, 120 + round * 25);
                f->borderStyle((round % 2 == 0) ? "bsDialog" : "bsSizeable");
                f->bounds(40, 40, 220, 160);
                if (round % 2 == 0) {
                    LAZ_INVOKE(laz_free, c);
                }
                f.reset();
                laz::Application::instance().processMessages();
            }
        }
        std::cout << "[PASS ] extreme/H1_async_destroy_scrollable_storm\n" << std::flush;
    }

    // H2: Extreme geometry & aspect ratios (0x0, 1x1, 1x2000, 2000x1, 16384x16384, negative coords/sizes)
    {
        auto f = laz::Form::createStandalone();
        f->setStr("Position", "poDesigned").bounds(40, 40, 320, 240);
        LazHandle btn = LAZ_INVOKE(laz_create_control, "TButton", f->raw(), f->raw());
        LazHandle grid = LAZ_INVOKE(laz_create_control, "TStringGrid", f->raw(), f->raw());
        LazHandle memo = LAZ_INVOKE(laz_create_control, "TMemo", f->raw(), f->raw());
        LazHandle tree = LAZ_INVOKE(laz_create_control, "TTreeView", f->raw(), f->raw());
        LazHandle syn = LAZ_INVOKE(laz_create_control, "TSynEdit", f->raw(), f->raw());
        LazHandle chart = LAZ_INVOKE(laz_create_control, "TChart", f->raw(), f->raw());
        f->show();
        lab::LabDriver::yield(2, 2);

        struct Rect { int l, t, w, h; };
        static const Rect kRects[] = {
            {0, 0, 0, 0}, {0, 0, 1, 1}, {10, 10, 1, 2000}, {10, 10, 2000, 1},
            {-32000, -32000, 100, 100}, {-100, -100, -50, -50}, {50, 50, 400, 300},
            {0, 0, 8192, 8192}, {20, 20, 320, 240}
        };
        for (const auto &r : kRects) {
            if (btn) LAZ_INVOKE(laz_set_bounds, btn, r.l, r.t, r.w, r.h);
            if (grid) LAZ_INVOKE(laz_set_bounds, grid, r.l, r.t, r.w, r.h);
            if (memo) LAZ_INVOKE(laz_set_bounds, memo, r.l, r.t, r.w, r.h);
            if (tree) LAZ_INVOKE(laz_set_bounds, tree, r.l, r.t, r.w, r.h);
            if (syn) LAZ_INVOKE(laz_set_bounds, syn, r.l, r.t, r.w, r.h);
            if (chart) LAZ_INVOKE(laz_set_bounds, chart, r.l, r.t, r.w, r.h);
            // Avoid massive 8192x8192 top-level form backing store OOM on headless Xvfb, test up to 2000x2000
            if (r.w <= 2000 && r.h <= 2000) {
                f->bounds(r.l, r.t, r.w, r.h);
            }
            laz::Application::instance().processMessages();
        }
        f->hide();
        f.reset();
        lab::LabDriver::yield(3, 2);
        std::cout << "[PASS ] extreme/H2_extreme_geometry_and_ratios\n" << std::flush;
    }

    // H3: Pathological text (invalid UTF-8, ZWJ emoji, RTL bidi, combining chars, 128KB payload)
    {
        auto f = laz::Form::createStandalone();
        LazHandle ed = LAZ_INVOKE(laz_create_control, "TEdit", f->raw(), f->raw());
        LazHandle memo = LAZ_INVOKE(laz_create_control, "TMemo", f->raw(), f->raw());
        LazHandle grid = LAZ_INVOKE(laz_create_control, "TStringGrid", f->raw(), f->raw());
        LazHandle tree = LAZ_INVOKE(laz_create_control, "TTreeView", f->raw(), f->raw());
        LazHandle syn = LAZ_INVOKE(laz_create_control, "TSynEdit", f->raw(), f->raw());
        std::string huge(131072, 'X');
        std::vector<std::string> payloads = {
            "",
            "\xFF\xFE\x80\xC0\xAF\xED\xA0\x80", // invalid UTF-8 & surrogate
            "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7\xE2\x80\x8D\xF0\x9F\x91\xA6", // ZWJ family
            "\xE2\x80\xAE" "abc_\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9" "\xE2\x80\xAC", // bidi RTL
            "e\xCC\x81\xCC\x82\xCC\x83\xCC\x84\xCC\x85", // stacked combining marks
            huge
        };
        f->show();
        for (const auto &p : payloads) {
            if (ed) LAZ_INVOKE(laz_prop_set_str, ed, "Text", p.c_str());
            if (memo) {
                LazHandle l = LAZ_INVOKE(laz_prop_get_obj, memo, "Lines");
                if (l) LAZ_INVOKE(laz_strings_set_text, l, p.c_str());
            }
            if (grid) LAZ_INVOKE(laz_grid_set_cell, grid, 0, 0, p.c_str());
            if (tree) (void)LAZ_INVOKE(laz_tree_add_root, tree, p.c_str());
            if (syn) {
                LazHandle l = LAZ_INVOKE(laz_prop_get_obj, syn, "Lines");
                if (l) LAZ_INVOKE(laz_strings_set_text, l, p.c_str());
            }
            laz::Application::instance().processMessages();
        }
        f.reset();
        lab::LabDriver::yield(3, 2);
        std::cout << "[PASS ] extreme/H3_pathological_text_and_128kb\n" << std::flush;
    }

    // H4: Pathological filesystem paths (spaces, #, %, !, CJK, emoji) for LFM & image load
    {
        std::error_code ec;
        auto base = std::filesystem::temp_directory_path(ec) / u8"laz_#1 %20 !中文 🚀 dir";
        std::filesystem::create_directories(base, ec);
        auto lfmSrc = lab::utf8Path(sourceDir) / "forms" / "ComplexLayout.lfm";
        auto lfmDst = base / u8"测试 form #1!.lfm";
        std::filesystem::copy_file(lfmSrc, lfmDst, std::filesystem::copy_options::overwrite_existing, ec);
        if (!ec) {
            auto f = laz::Form::createStandalone();
            std::string dstUtf8 = lab::toUtf8(lfmDst);
            int32_t rc = LAZ_INVOKE(laz_load_lfm_file, f->raw(), dstUtf8.c_str());
            if (rc != LAZ_OK) {
                std::cout << "[FAIL ] extreme/H4_hostile_paths | load_lfm rc=" << rc
                          << " err=" << LAZ_INVOKE0(laz_last_error_message) << "\n" << std::flush;
                ++fails;
            } else {
                // Also load 0-byte & bogus image from hostile path
                auto badImg = base / u8"bad #%.png";
                { std::ofstream o(badImg, std::ios::binary); }
                LazHandle img = LAZ_INVOKE(laz_create_control, "TImage", f->raw(), f->raw());
                int32_t irc = LAZ_INVOKE(laz_image_load_file, img, lab::toUtf8(badImg).c_str());
                if (irc == LAZ_OK) {
                    std::cout << "[FAIL ] extreme/H4_hostile_paths | 0-byte image unexpectedly succeeded\n" << std::flush;
                    ++fails;
                } else {
                    std::cout << "[PASS ] extreme/H4_hostile_paths\n" << std::flush;
                }
            }
        }
        std::filesystem::remove_all(base, ec);
    }

    // H5: Synchronous callback re-entrancy self/parent/sibling destruction
    {
        int64_t cbBefore = laz::Runtime::activeCallbackCount();
        // Self-destroy inside TButton.OnClick
        for (int i = 0; i < 10; ++i) {
            auto f = laz::Form::createStandalone();
            f->show();
            auto btn = f->add<laz::Button>("Self").bounds(10, 10, 80, 28);
            LazHandle bh = btn.raw();
            btn.onClick([bh]() { LAZ_INVOKE(laz_free, bh); });
            btn.click();
            laz::Application::instance().processMessages();
        }
        // Destroy sibling AND parent panel inside TEdit.OnChange
        for (int i = 0; i < 10; ++i) {
            auto f = laz::Form::createStandalone();
            f->show();
            LazHandle panel = LAZ_INVOKE(laz_create_control, "TPanel", f->raw(), f->raw());
            LazHandle ed = LAZ_INVOKE(laz_create_control, "TEdit", f->raw(), panel);
            LazHandle sib = LAZ_INVOKE(laz_create_control, "TMemo", f->raw(), panel);
            (void)sib;
            laz::Edit edit(ed);
            edit.onChange([panel]() {
                LAZ_INVOKE(laz_free, panel);
            });
            LAZ_INVOKE(laz_prop_set_str, ed, "Text", "trigger-parent-free");
            laz::Application::instance().processMessages();
        }
        // Destroy owner form inside TTimer.OnTimer
        {
            std::atomic<int> fired{0};
            auto *fp = new laz::Owned<laz::Form>(laz::Form::createStandalone());
            (*fp)->show();
            LazHandle tmr = LAZ_INVOKE(laz_create, "TTimer", (*fp)->raw());
            LAZ_INVOKE(laz_prop_set_int, tmr, "Interval", 15);
            LAZ_INVOKE(laz_on_notify, tmr, "OnTimer",
                [](LazHandle, void *ud) {
                    auto *ctx = static_cast<std::pair<laz::Owned<laz::Form>*, std::atomic<int>*>*>(ud);
                    ctx->second->fetch_add(1);
                    auto *oldForm = ctx->first;
                    ctx->first = nullptr;
                    delete oldForm;
                },
                new std::pair<laz::Owned<laz::Form>*, std::atomic<int>*>(fp, &fired),
                [](void *ud) {
                    delete static_cast<std::pair<laz::Owned<laz::Form>*, std::atomic<int>*>*>(ud);
                });
            LAZ_INVOKE(laz_prop_set_int, tmr, "Enabled", 1);
            bool ok = lab::LabDriver::waitUntil([&]() { return fired.load() > 0; }, 1500, 5);
            laz::Application::instance().processMessages();
            if (!ok) {
                std::cout << "[FAIL ] extreme/H5_reentrant_callback_destroy | timer never fired\n" << std::flush;
                ++fails;
            }
        }
        // Wait for any async callback box destruction
        lab::LabDriver::yield(4, 4);
        int64_t cbAfter = laz::Runtime::activeCallbackCount();
        if (cbAfter != cbBefore) {
            std::cout << "[FAIL ] extreme/H5_reentrant_callback_destroy | cbLeak=" << (cbAfter - cbBefore) << "\n" << std::flush;
            ++fails;
        } else {
            std::cout << "[PASS ] extreme/H5_reentrant_callback_destroy\n" << std::flush;
        }
    }

    // H6: Extreme numeric RTTI (NaN/Inf/INT64_MIN/MAX/Font.Size<=0/ColCount<=0)
    {
        auto f = laz::Form::createStandalone();
        LazHandle grid = LAZ_INVOKE(laz_create_control, "TStringGrid", f->raw(), f->raw());
        LazHandle sp = LAZ_INVOKE(laz_create_control, "TFloatSpinEdit", f->raw(), f->raw());
        LazHandle pb = LAZ_INVOKE(laz_create_control, "TProgressBar", f->raw(), f->raw());
        f->show();
        if (grid) {
            LAZ_INVOKE(laz_prop_set_int, grid, "ColCount", -5);
            LAZ_INVOKE(laz_prop_set_int, grid, "ColCount", 0);
            LAZ_INVOKE(laz_prop_set_int, grid, "RowCount", -3);
            LAZ_INVOKE(laz_prop_set_int, grid, "Font.Size", 0);
            LAZ_INVOKE(laz_prop_set_int, grid, "Font.Size", -20);
            LAZ_INVOKE(laz_prop_set_int, grid, "Font.Size", 12);
        }
        if (sp) {
            LAZ_INVOKE(laz_prop_set_float, sp, "Value", std::numeric_limits<double>::quiet_NaN());
            LAZ_INVOKE(laz_prop_set_float, sp, "Value", std::numeric_limits<double>::infinity());
            LAZ_INVOKE(laz_prop_set_float, sp, "Value", -std::numeric_limits<double>::infinity());
            LAZ_INVOKE(laz_prop_set_float, sp, "Value", 1e300);
        }
        if (pb) {
            LAZ_INVOKE(laz_prop_set_int, pb, "Min", std::numeric_limits<int32_t>::max());
            LAZ_INVOKE(laz_prop_set_int, pb, "Max", std::numeric_limits<int32_t>::min());
            LAZ_INVOKE(laz_prop_set_int, pb, "Position", -1000);
            LAZ_INVOKE(laz_prop_set_int, pb, "Position", 1000000);
        }
        laz::Application::instance().processMessages();
        f.reset();
        lab::LabDriver::yield(3, 2);
        std::cout << "[PASS ] extreme/H6_extreme_numeric_rtti\n" << std::flush;
    }

    return fails;
}

int runOneExtremeSeed(laz::Runtime &rt, uint64_t seed, int steps, const std::string &walPath) {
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
        "TButton", "TEdit", "TMemo", "TLabel", "TCheckBox", "TListBox", "TComboBox",
        "TPanel", "TScrollBox", "TSplitter", "TProgressBar", "TTrackBar",
        "TStringGrid", "TTreeView", "TListView", "TSpinEdit", "TPageControl",
        "TSynEdit", "TChart", "TLazLedGauge"
    };
    constexpr int kNumClasses = static_cast<int>(sizeof(kClasses) / sizeof(kClasses[0]));

    auto ensureForm = [&]() -> size_t {
        if (pool.empty()) {
            FormSlot s;
            s.form = laz::Form::createStandalone();
            s.form->setStr("Position", "poDesigned").bounds(40, 40, 400, 280);
            s.form->show();
            pool.push_back(std::move(s));
        }
        return static_cast<size_t>(rng() % pool.size());
    };

    auto destroyFormIdx = [&](size_t idx) {
        LazHandle closingRaw = pool[idx].form->raw();
        for (size_t oi = 0; oi < pool.size(); ++oi) {
            if (oi == idx) continue;
            for (auto &ch : pool[oi].children) {
                if (ch.parentForm == closingRaw) {
                    LAZ_INVOKE(laz_set_parent, ch.h, pool[oi].form->raw());
                    ch.parentForm = pool[oi].form->raw();
                }
            }
        }
        pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(idx));
    };

    for (int step = 0; step < steps; ++step) {
        int op = static_cast<int>(rng() % 14);
        switch (op) {
            case 0: {
                if (pool.size() < 3) {
                    logStep(step, "create_form", "pool=" + std::to_string(pool.size()));
                    FormSlot s;
                    s.form = laz::Form::createStandalone();
                    s.form->setStr("Position", "poDesigned").bounds(40 + static_cast<int>(pool.size()) * 25, 40, 400, 280);
                    s.form->show();
                    pool.push_back(std::move(s));
                } else {
                    size_t idx = static_cast<size_t>(rng() % pool.size());
                    logStep(step, "destroy_form_no_pump", "idx=" + std::to_string(idx));
                    destroyFormIdx(idx);
                }
                break;
            }
            case 1: {
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                if (slot.children.size() < 20) {
                    const char *cls = kClasses[rng() % kNumClasses];
                    logStep(step, "create_ctrl", cls);
                    LazHandle h = LAZ_INVOKE(laz_create_control, cls, slot.form->raw(), slot.form->raw());
                    if (h) {
                        LAZ_INVOKE(laz_set_bounds, h, static_cast<int>(rng() % 240), static_cast<int>(rng() % 160), 120, 40);
                        slot.children.push_back({h, slot.form->raw(), cls});
                    }
                }
                break;
            }
            case 2: {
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
            case 3: { // LAB-21 combo: resize/mutate THEN immediately destroy form with NO pump!
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                logStep(step, "resize_then_destroy_form", "fi=" + std::to_string(fi));
                slot.form->bounds(20, 20, 120 + static_cast<int>(rng() % 400), 100 + static_cast<int>(rng() % 300));
                slot.form->borderStyle((rng() % 2 == 0) ? "bsDialog" : "bsSizeable");
                slot.form->bounds(30, 30, 200 + static_cast<int>(rng() % 250), 150 + static_cast<int>(rng() % 200));
                destroyFormIdx(fi);
                break;
            }
            case 4: { // Reparent across forms
                if (pool.size() >= 2) {
                    size_t src = static_cast<size_t>(rng() % pool.size());
                    size_t dst = (src + 1) % pool.size();
                    if (!pool[src].children.empty()) {
                        size_t ci = static_cast<size_t>(rng() % pool[src].children.size());
                        auto &rec = pool[src].children[ci];
                        logStep(step, "reparent", rec.cls);
                        LAZ_INVOKE(laz_set_parent, rec.h, pool[dst].form->raw());
                        rec.parentForm = pool[dst].form->raw();
                    }
                }
                break;
            }
            case 5: { // Handle-recreating props (BorderStyle / ScrollBars / ViewStyle / PasswordChar / BiDiMode)
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                if (!slot.children.empty()) {
                    size_t ci = static_cast<size_t>(rng() % slot.children.size());
                    auto &c = slot.children[ci];
                    logStep(step, "recreate_prop", c.cls);
                    if (c.cls == "TListView") {
                        static const char *kVS[] = {"vsIcon", "vsSmallIcon", "vsList", "vsReport"};
                        LAZ_INVOKE(laz_prop_set_str, c.h, "ViewStyle", kVS[rng() % 4]);
                    } else if (c.cls == "TMemo") {
                        LAZ_INVOKE(laz_prop_set_str, c.h, "ScrollBars", (rng() % 2 == 0) ? "ssBoth" : "ssNone");
                    } else if (c.cls == "TEdit") {
                        LAZ_INVOKE(laz_prop_set_int, c.h, "PasswordChar", (rng() % 2 == 0) ? '*' : 0);
                    } else {
                        slot.form->borderStyle((rng() % 2 == 0) ? "bsSizeable" : "bsDialog");
                    }
                }
                break;
            }
            case 6: { // Data mutations forcing scrollbar/layout updates
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                if (!slot.children.empty()) {
                    size_t ci = static_cast<size_t>(rng() % slot.children.size());
                    auto &c = slot.children[ci];
                    logStep(step, "mutate_data", c.cls);
                    if (c.cls == "TStringGrid") {
                        LAZ_INVOKE(laz_prop_set_int, c.h, "ColCount", 2 + static_cast<int>(rng() % 12));
                        LAZ_INVOKE(laz_prop_set_int, c.h, "RowCount", 2 + static_cast<int>(rng() % 25));
                        LAZ_INVOKE(laz_grid_set_cell, c.h, 0, 0, "X");
                    } else if (c.cls == "TTreeView") {
                        if (LAZ_INVOKE(laz_tree_count, c.h) > 15) LAZ_INVOKE(laz_tree_clear, c.h);
                        else LAZ_INVOKE(laz_tree_add_root, c.h, "Node");
                    } else if (c.cls == "TListView") {
                        if (LAZ_INVOKE(laz_lv_count, c.h) > 15) LAZ_INVOKE(laz_lv_clear, c.h);
                        else (void)LAZ_INVOKE(laz_lv_add_item, c.h, "LVItem");
                    } else if (c.cls == "TPageControl") {
                        if (LAZ_INVOKE(laz_pc_page_count, c.h) < 4) (void)LAZ_INVOKE(laz_pc_add_tab, c.h, "Tab");
                        LAZ_INVOKE(laz_pc_set_active_index, c.h, static_cast<int>(rng() % 4));
                    } else if (c.cls == "TListBox" || c.cls == "TComboBox") {
                        LazHandle it = LAZ_INVOKE(laz_prop_get_obj, c.h, "Items");
                        if (it) {
                            if (LAZ_INVOKE(laz_strings_count, it) > 12) LAZ_INVOKE(laz_strings_clear, it);
                            else LAZ_INVOKE(laz_strings_add, it, "Item");
                        }
                    } else if (c.cls == "TMemo" || c.cls == "TSynEdit") {
                        LazHandle l = LAZ_INVOKE(laz_prop_get_obj, c.h, "Lines");
                        if (l) {
                            if (LAZ_INVOKE(laz_strings_count, l) > 12) LAZ_INVOKE(laz_strings_clear, l);
                            else LAZ_INVOKE(laz_strings_add, l, "Long scrollable line 0123456789");
                        }
                    } else if (c.cls == "TLazLedGauge") {
                        LAZ_INVOKE(laz_prop_set_int, c.h, "Value", static_cast<int64_t>(rng() % 101));
                    }
                }
                break;
            }
            case 7: { // Theme toggle
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                slot.dark = !slot.dark;
                logStep(step, "theme", slot.dark ? "dark" : "light");
                slot.form->applyDarkTheme(slot.dark);
                break;
            }
            case 8: { // Visible/Enabled/BiDiMode flips
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                logStep(step, "visibility_bidi", "");
                if (rng() % 2 == 0) {
                    LAZ_INVOKE(laz_prop_set_int, slot.form->raw(), "Enabled", rng() % 2);
                } else {
                    LAZ_INVOKE(laz_prop_set_str, slot.form->raw(), "BiDiMode",
                               (rng() % 2 == 0) ? "bdLeftToRight" : "bdRightToLeft");
                }
                break;
            }
            case 9: { // Re-entrant self-destroying button inside OnClick
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                logStep(step, "self_destroy_btn", "");
                auto ephem = slot.form->add<laz::Button>("B").bounds(5, 5, 40, 22);
                LazHandle eh = ephem.raw();
                ephem.onClick([eh, sharedHits]() {
                    sharedHits->fetch_add(1);
                    LAZ_INVOKE(laz_free, eh);
                });
                ephem.click();
                break;
            }
            case 10: { // Worker postToUI racing with destroy_form
                if (workers.size() < 4) {
                    size_t fi = ensureForm();
                    auto token = pool[fi].form->aliveToken();
                    asyncPending->fetch_add(1);
                    logStep(step, "worker_post", "");
                    workers.emplace_back([&rt, token, sharedHits, asyncPending]() {
                        std::shared_ptr<void> g(nullptr, [asyncPending](void *) {
                            asyncPending->fetch_sub(1);
                        });
                        try {
                            rt.postToUI(token, [sharedHits, g]() { sharedHits->fetch_add(1); });
                        } catch (...) {}
                    });
                } else {
                    for (auto &w : workers) if (w.joinable()) w.join();
                    workers.clear();
                }
                break;
            }
            case 11: { // Extreme resize including tiny 1x1 and thin 1x800
                size_t fi = ensureForm();
                auto &slot = pool[fi];
                int r = static_cast<int>(rng() % 5);
                int w = (r == 0) ? 1 : (r == 1) ? 800 : 120 + static_cast<int>(rng() % 420);
                int h = (r == 0) ? 1 : (r == 2) ? 1 : 80 + static_cast<int>(rng() % 320);
                logStep(step, "resize", std::to_string(w) + "x" + std::to_string(h));
                slot.form->bounds(40, 40, w, h);
                break;
            }
            case 12:
            case 13:
            default: {
                logStep(step, "pump", "");
                laz::Application::instance().processMessages();
                break;
            }
        }
        if (step % 35 == 0) {
            laz::Application::instance().processMessages();
        }
    }

    for (auto &w : workers) if (w.joinable()) w.join();
    workers.clear();
    bool drained = lab::LabDriver::waitUntil([&]() { return asyncPending->load() == 0; }, 5000, 5);
    laz::Application::instance().processMessages();
    pool.clear();
    lab::LabDriver::yield(4, 3);
    if (wal.is_open()) wal.close();

    int64_t cbAfter = laz::Runtime::activeCallbackCount();
    if (!drained || cbAfter != 0) {
        std::cout << "[FAIL ] extreme/chaos | seed=" << seed << " drained=" << drained << " cbLeak=" << cbAfter << "\n" << std::flush;
        return 1;
    }
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    uint64_t startSeed = 1;
    int numSeeds = 20;
    int steps = 250;
    std::string walDir;
    bool onlyHostiles = false;
    bool skipHostiles = false;
    std::string sourceDir = LAZCPP_LAB_SOURCE_DIR;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--dll" && i + 1 < argc) dllPath = argv[++i];
        else if (a == "--start-seed" && i + 1 < argc) startSeed = static_cast<uint64_t>(std::strtoull(argv[++i], nullptr, 10));
        else if (a == "--seeds" && i + 1 < argc) numSeeds = std::max(1, std::atoi(argv[++i]));
        else if (a == "--steps" && i + 1 < argc) steps = std::max(10, std::atoi(argv[++i]));
        else if (a == "--wal-dir" && i + 1 < argc) walDir = argv[++i];
        else if (a == "--only-hostiles") onlyHostiles = true;
        else if (a == "--skip-hostiles") skipHostiles = true;
        else if (a == "--source-dir" && i + 1 < argc) sourceDir = argv[++i];
    }

    try {
        laz::Runtime rt(dllPath);
        laz::Application::instance().title("lab_extreme_chaos").initialize();

        int fails = 0;
        if (!skipHostiles) {
            fails += runHostileProbes(sourceDir);
        }
        if (!onlyHostiles) {
            int okSeeds = 0;
            for (int i = 0; i < numSeeds; ++i) {
                uint64_t seed = startSeed + static_cast<uint64_t>(i);
                std::string walPath = walDir.empty() ? "" : (walDir + "/seed_" + std::to_string(seed) + ".wal");
                int r = runOneExtremeSeed(rt, seed, steps, walPath);
                if (r == 0) ++okSeeds;
                else ++fails;
            }
            std::cout << "[SUMMARY] extreme/multi_seed_chaos | ok=" << okSeeds << "/" << numSeeds
                      << " stepsPerSeed=" << steps << " totalOps=" << (numSeeds * steps) << "\n" << std::flush;
        }
        return fails == 0 ? 0 : 1;
    } catch (const std::exception &ex) {
        std::cerr << "FATAL: " << ex.what() << "\n";
        return 2;
    }
}
