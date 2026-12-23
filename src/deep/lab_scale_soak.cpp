// Phase 5 Suite 16: Scale Stress & Steady-State Soak Slow-Leak Radar (SS1-SS5)
// Runs as an isolated subprocess binary (`lab_scale_soak`).

#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#  include <process.h>
#else
#  include <unistd.h>
#endif

namespace {

// Ordinary Least Squares linear regression (slope & R^2) over post-warmup samples
struct LinRegResult {
    double slope = 0.0; // units per round
    double r2 = 0.0;
};

LinRegResult olsRegression(const std::vector<double> &ys) {
    LinRegResult res;
    const size_t n = ys.size();
    if (n < 3) return res;

    double sumX = 0.0, sumY = 0.0;
    for (size_t i = 0; i < n; ++i) {
        sumX += static_cast<double>(i);
        sumY += ys[i];
    }
    double meanX = sumX / static_cast<double>(n);
    double meanY = sumY / static_cast<double>(n);

    double sxx = 0.0, syy = 0.0, sxy = 0.0;
    for (size_t i = 0; i < n; ++i) {
        double dx = static_cast<double>(i) - meanX;
        double dy = ys[i] - meanY;
        sxx += dx * dx;
        syy += dy * dy;
        sxy += dx * dy;
    }
    if (sxx <= 1e-12) return res;
    res.slope = sxy / sxx;
    if (syy <= 1e-12) {
        res.r2 = 0.0;
    } else {
        double r = sxy / std::sqrt(sxx * syy);
        res.r2 = r * r;
    }
    return res;
}

// SS1: 1,000 mixed widgets on a single form -> resize -> Light/Dark/Light -> single-shot destroy
int runSS1() {
    auto t0 = std::chrono::steady_clock::now();
    int64_t cbBefore = laz::Runtime::activeCallbackCount();
    {
        auto form = laz::Form::createStandalone();
        form->name("SS1Form").caption("1000 Widgets Stress").setStr("Position", "poDesigned").bounds(20, 20, 900, 620);

        constexpr int kTotal = 1000;
        for (int i = 0; i < kTotal; ++i) {
            int col = i % 20;
            int row = i / 20;
            int x = col * 44;
            int y = row * 24;
            switch (i % 5) {
                case 0: form->add<laz::Label>("L").bounds(x, y, 40, 20); break;
                case 1: form->add<laz::Button>("B").bounds(x, y, 40, 20); break;
                case 2: form->add<laz::Edit>("E").bounds(x, y, 40, 20); break;
                case 3: form->add<laz::CheckBox>("C").bounds(x, y, 40, 20); break;
                default: form->add<laz::Panel>().bounds(x, y, 40, 20); break;
            }
        }
        form->show();
        lab::LabDriver::yield(4, 2);
        form->bounds(20, 20, 1100, 720);
        lab::LabDriver::yield(2, 2);
        form->applyDarkTheme(true);
        lab::LabDriver::yield(2, 2);
        form->applyDarkTheme(false);
        lab::LabDriver::yield(2, 2);
        form->hide();
    }
    lab::LabDriver::yield(4, 2);
    int64_t cbAfter = laz::Runtime::activeCallbackCount();
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    if (cbAfter != cbBefore) {
        std::cout << "[FAIL ] scale_soak/SS1_1000_widgets_single_form | cbLeak=" << (cbAfter - cbBefore) << "\n" << std::flush;
        return 1;
    }
    std::cout << "[PASS ] scale_soak/SS1_1000_widgets_single_form | widgets=1000 elapsedMs=" << std::fixed
              << std::setprecision(1) << ms << "\n" << std::flush;
    return 0;
}

// SS2: Giant data views (Memo 10k, StringGrid 500x50, TreeView 5k, ListView 10k normal + 1M virtual)
int runSS2() {
    auto t0 = std::chrono::steady_clock::now();
    auto form = laz::Form::createStandalone();
    form->name("SS2Form").caption("Giant Data Views").setStr("Position", "poDesigned").bounds(30, 30, 760, 520);

    // 1. Memo 10,000 lines
    auto memo = form->add<laz::Memo>().bounds(8, 8, 180, 240);
    {
        std::string big;
        big.reserve(10000 * 18);
        for (int i = 0; i < 10000; ++i) {
            big += "MemoLine-";
            big += std::to_string(i);
            big += '\n';
        }
        memo.lines().text(big);
        int32_t cnt = memo.lines().count();
        if (cnt < 10000) {
            std::cout << "[FAIL ] scale_soak/SS2_giant_data_views | Memo expected 10000 lines, got " << cnt << "\n" << std::flush;
            return 1;
        }
        memo.lines().clear();
    }

    // 2. StringGrid 500 x 50 (25,000 cells)
    auto grid = form->add<laz::StringGrid>(50, 500).bounds(196, 8, 180, 240);
    for (int r = 0; r < 500; ++r) {
        for (int c = 0; c < 50; ++c) {
            if (r == 0 || r == 499 || c == 0 || c == 49 || (r * 50 + c) % 5 == 0) {
                grid.cell(c, r, "V" + std::to_string(r) + "_" + std::to_string(c));
            }
        }
    }
    if (grid.cell(49, 499) != "V499_49") {
        std::cout << "[FAIL ] scale_soak/SS2_giant_data_views | Grid corner mismatch\n" << std::flush;
        return 1;
    }
    grid.clear();

    // 3. TreeView 5,000 nodes (50-deep chain + 500 wide siblings + 4,450 leaves)
    auto tv = form->add<laz::TreeView>().bounds(384, 8, 180, 240);
    LAZ_INVOKE(laz_call_method, tv.raw(), "BeginUpdate", nullptr, 0, nullptr);
    LazHandle deepCur = LAZ_INVOKE(laz_tree_add_root, tv.raw(), "Deep0");
    for (int d = 1; d < 50; ++d) {
        deepCur = LAZ_INVOKE(laz_tree_add_child, tv.raw(), deepCur, ("Deep" + std::to_string(d)).c_str());
    }
    std::vector<LazHandle> wideRoots;
    wideRoots.reserve(500);
    for (int w = 0; w < 500; ++w) {
        wideRoots.push_back(LAZ_INVOKE(laz_tree_add_root, tv.raw(), ("W" + std::to_string(w)).c_str()));
    }
    for (int k = 0; k < 4450; ++k) {
        LAZ_INVOKE(laz_tree_add_child, tv.raw(), wideRoots[static_cast<size_t>(k % 500)], "Leaf");
    }
    LAZ_INVOKE(laz_call_method, tv.raw(), "EndUpdate", nullptr, 0, nullptr);
    if (tv.count() != 5000) {
        std::cout << "[FAIL ] scale_soak/SS2_giant_data_views | TreeView expected 5000 nodes, got " << tv.count() << "\n" << std::flush;
        return 1;
    }
    tv.clear();

    // 4. ListView: 10,000 normal items -> clear -> 1,000,000 virtual OwnerData items
    auto lv = form->add<laz::ListView>().bounds(572, 8, 180, 240).viewStyle("vsReport");
    lv.addColumn("Idx", 150);
    LAZ_INVOKE(laz_call_method, lv.raw(), "BeginUpdate", nullptr, 0, nullptr);
    for (int i = 0; i < 10000; ++i) {
        LAZ_INVOKE(laz_lv_add_item, lv.raw(), "Row");
    }
    LAZ_INVOKE(laz_call_method, lv.raw(), "EndUpdate", nullptr, 0, nullptr);
    if (lv.count() != 10000) {
        std::cout << "[FAIL ] scale_soak/SS2_giant_data_views | ListView normal expected 10000, got " << lv.count() << "\n" << std::flush;
        return 1;
    }
    lv.clear();

    lv.setBool("OwnerData", true);
    lv.onData([](laz::ListItem item, int32_t idx) {
        item.caption("Virt-" + std::to_string(idx));
    });
    LazVal oneMillion = laz::detail::makeArgInt(1000000);
    if (LAZ_INVOKE(laz_call_method, lv.raw(), "SetItemCount", &oneMillion, 1, nullptr) != LAZ_OK ||
        lv.count() != 1000000) {
        std::cout << "[FAIL ] scale_soak/SS2_giant_data_views | ListView 1M virtual failed (count=" << lv.count() << ")\n" << std::flush;
        return 1;
    }
    form->show();
    lab::LabDriver::yield(4, 4);
    LazVal zeroCnt = laz::detail::makeArgInt(0);
    LAZ_INVOKE(laz_call_method, lv.raw(), "SetItemCount", &zeroCnt, 1, nullptr);
    form->hide();

    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "[PASS ] scale_soak/SS2_giant_data_views | memo=10k grid=500x50 tree=5k lv=10k+1M elapsedMs="
              << std::fixed << std::setprecision(1) << ms << "\n" << std::flush;
    return 0;
}

// SS3: 16-thread 20,000 postToUI + 1,600 interleaved runOnUI + high-frequency Timer flood while UI thread mutates forms
int runSS3(laz::Runtime &rt) {
    auto t0 = std::chrono::steady_clock::now();
    struct FloodState {
        std::atomic<int> asyncCount{0};
        std::atomic<int> syncCount{0};
        std::atomic<int> timerTicks{0};
        std::atomic<int> workersDone{0};
        std::atomic<int> workerErrors{0};
        std::atomic<bool> abortFlag{false};
    };
    auto st = std::make_shared<FloodState>();

    auto host = laz::Form::createStandalone();
    host->name("SS3Host").bounds(40, 40, 260, 140);
    auto timer = laz::Timer::create(host->raw(), 5, false);
    timer.onTimer([st]() { st->timerTicks.fetch_add(1); });
    host->show();
    timer.enabled(true);

    static constexpr int kThreads = 16;
    static constexpr int kAsyncPerThread = 1250; // 20,000 total postToUI
    static constexpr int kSyncPerThread = 100;   // 1,600 total runOnUI

    std::vector<std::thread> workers;
    workers.reserve(kThreads);
    struct JoinOrAbortGuard {
        std::vector<std::thread> &threads;
        std::shared_ptr<FloodState> state;
        ~JoinOrAbortGuard() {
            state->abortFlag.store(true);
            for (auto &w : threads) {
                if (w.joinable()) w.join();
            }
        }
    } workerGuard{workers, st};

    for (int t = 0; t < kThreads; ++t) {
        workers.emplace_back([&rt, st]() {
            try {
                int syncSent = 0;
                for (int i = 0; i < kAsyncPerThread && !st->abortFlag.load(std::memory_order_acquire); ++i) {
                    rt.postToUI([st]() { st->asyncCount.fetch_add(1); });
                    if (i % 12 == 0 && syncSent < kSyncPerThread && !st->abortFlag.load(std::memory_order_acquire)) {
                        int v = rt.runOnUI([st]() {
                            st->syncCount.fetch_add(1);
                            return 1;
                        });
                        (void)v;
                        ++syncSent;
                    }
                }
                while (syncSent < kSyncPerThread && !st->abortFlag.load(std::memory_order_acquire)) {
                    int v = rt.runOnUI([st]() {
                        st->syncCount.fetch_add(1);
                        return 1;
                    });
                    (void)v;
                    ++syncSent;
                }
            } catch (...) {
                st->workerErrors.fetch_add(1);
            }
            st->workersDone.fetch_add(1);
        });
    }

    // UI thread concurrently creates/destroys 20 ephemeral forms while pumping the message flood
    int ephemeralForms = 0;
    bool allDone = lab::LabDriver::waitUntil([&]() {
        if (ephemeralForms < 20) {
            auto ef = laz::Form::createStandalone();
            ef->add<laz::Button>("Temp").bounds(8, 8, 80, 24);
            ef->show();
            laz::Application::instance().processMessages();
            ef->hide();
            ++ephemeralForms;
        }
        return st->workersDone.load() == kThreads;
    }, 30000, 1);

    if (!allDone) {
        st->abortFlag.store(true, std::memory_order_release);
        timer.enabled(false);
        // Pump for up to 5s so any in-flight runOnUI can unblock cleanly before joining
        bool drainedOnAbort = lab::LabDriver::waitUntil([&]() {
            return st->workersDone.load() == kThreads;
        }, 5000, 2);
        std::cout << "[FAIL ] scale_soak/SS3_concurrent_message_flood | worker timeout (done="
                  << st->workersDone.load() << "/" << kThreads << ")\n" << std::flush;
        if (!drainedOnAbort) {
            // Never detach threads referencing `&rt` and tear down Runtime -> exit immediately!
            std::_Exit(1);
        }
        for (auto &w : workers) if (w.joinable()) w.join();
        return 1;
    }
    for (auto &w : workers) if (w.joinable()) w.join();

    bool asyncDrained = lab::LabDriver::waitUntil([&]() {
        return st->asyncCount.load() == kThreads * kAsyncPerThread;
    }, 15000, 2);

    // Ensure at least one timer tick fired even on super-fast machines
    if (st->timerTicks.load() == 0) {
        lab::LabDriver::waitUntil([&]() { return st->timerTicks.load() > 0; }, 1000, 5);
    }

    timer.enabled(false);
    host->hide();
    host.reset();
    lab::LabDriver::yield(4, 2);

    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (!asyncDrained || st->workerErrors.load() != 0 ||
        st->syncCount.load() != kThreads * kSyncPerThread ||
        st->timerTicks.load() <= 0 ||
        laz::Runtime::activeCallbackCount() != 0) {
        std::cout << "[FAIL ] scale_soak/SS3_concurrent_message_flood | async=" << st->asyncCount.load()
                  << " sync=" << st->syncCount.load() << " timerTicks=" << st->timerTicks.load()
                  << " errs=" << st->workerErrors.load()
                  << " cb=" << laz::Runtime::activeCallbackCount() << "\n" << std::flush;
        return 1;
    }
    std::cout << "[PASS ] scale_soak/SS3_concurrent_message_flood | threads=16 post=" << st->asyncCount.load()
              << " sync=" << st->syncCount.load() << " timerTicks=" << st->timerTicks.load()
              << " elapsedMs=" << std::fixed << std::setprecision(1) << ms << "\n" << std::flush;
    return 0;
}

// SS4: Steady-state soak with Warmup + OLS linear regression R^2 slope gate
int runSS4(int totalRounds) {
    const int warmup = std::min(100, std::max(15, totalRounds / 5));
    std::vector<double> rssKb;
    rssKb.reserve(static_cast<size_t>(std::max(1, totalRounds - warmup)));

    lab::ResourceSample steadyStart{};
    lab::ResourceSample steadyEnd{};
    bool capturedStart = false;

    for (int r = 0; r < totalRounds; ++r) {
        {
            auto form = laz::Form::createStandalone();
            form->name("SS4SoakForm").setStr("Position", "poDesigned").bounds(40, 40, 480, 320);
            auto pnl = form->add<laz::Panel>().align(LAZ_AL_CLIENT);
            auto pc = pnl.add<laz::PageControl>().align(LAZ_AL_CLIENT);
            auto t0 = pc.addTab("Data");
            auto btn = t0.add<laz::Button>("Act").bounds(8, 8, 80, 26);
            btn.onClick([]() {});
            t0.add<laz::Edit>("Soak").bounds(96, 8, 140, 24);
            t0.add<laz::CheckBox>("Chk").bounds(244, 8, 80, 22);
            t0.add<laz::ProgressBar>().bounds(8, 42, 260, 18).position(50);
            auto grd = t0.add<laz::StringGrid>(3, 3).bounds(8, 68, 220, 110);
            grd.cell(0, 0, "A");
            auto tv = t0.add<laz::TreeView>().bounds(236, 68, 180, 110);
            tv.addRoot("R");

            form->show();
            lab::LabDriver::yield(1, 0);
            if (r % 2 == 0) {
                form->applyDarkTheme(true);
                form->applyDarkTheme(false);
            }
            form->hide();
        }
        lab::LabDriver::yield(1, 0);

        if (r >= warmup) {
            auto s = lab::sampleResources();
            if (!capturedStart) {
                steadyStart = s;
                capturedStart = true;
            }
            steadyEnd = s;
            rssKb.push_back(s.rssMb * 1024.0);
        }
    }

    auto reg = olsRegression(rssKb);
    int64_t cbDelta = steadyEnd.callbacks - steadyStart.callbacks;
    int64_t gdiDelta = (steadyStart.gdi >= 0 && steadyEnd.gdi >= 0) ? (steadyEnd.gdi - steadyStart.gdi) : 0;
    int64_t userDelta = (steadyStart.user >= 0 && steadyEnd.user >= 0) ? (steadyEnd.user - steadyStart.user) : 0;
    int64_t fdDelta = (steadyStart.fd >= 0 && steadyEnd.fd >= 0) ? (steadyEnd.fd - steadyStart.fd) : 0;

    bool failed = false;
    std::ostringstream reason;
    if (cbDelta != 0 || steadyEnd.callbacks != 0) {
        failed = true;
        reason << "cbDelta=" << cbDelta << "(end=" << steadyEnd.callbacks << ") ";
    }
    if (gdiDelta > 8) { failed = true; reason << "gdiDelta=" << gdiDelta << " "; }
    if (userDelta > 8) { failed = true; reason << "userDelta=" << userDelta << " "; }
    if (fdDelta > 6) { failed = true; reason << "fdDelta=" << fdDelta << " "; }
    // Correlation gate on RSS: only flag sustained linear leak (slope > 4 KB/round AND R^2 > 0.80)
    if (rssKb.size() < 20) {
        failed = true;
        reason << "insufficientSamples=" << rssKb.size() << " ";
    } else if (reg.slope > 4.0 && reg.r2 > 0.80) {
        failed = true;
        reason << "rssLeak(slope=" << std::fixed << std::setprecision(2) << reg.slope
               << "KB/r, R2=" << reg.r2 << ") ";
    }

    std::ostringstream metrics;
    metrics << "rounds=" << totalRounds << "(warmup=" << warmup << ") rssSlope=" << std::fixed
            << std::setprecision(2) << reg.slope << "KB/r R2=" << std::setprecision(3) << reg.r2
            << " gdi=" << gdiDelta << " user=" << userDelta << " fd=" << fdDelta;

    if (failed) {
        std::cout << "[FAIL ] scale_soak/SS4_steady_state_soak_radar | " << metrics.str()
                  << " -> " << reason.str() << "\n" << std::flush;
        return 1;
    }
    std::cout << "[PASS ] scale_soak/SS4_steady_state_soak_radar | " << metrics.str() << "\n" << std::flush;
    return 0;
}

bool writeSolidBmp24ForSoak(const std::filesystem::path &path, int w, int h) {
    if (w <= 0 || h <= 0) return false;
    const int rowStride = ((w * 3 + 3) / 4) * 4;
    const uint32_t imgSize = static_cast<uint32_t>(rowStride * h);
    const uint32_t fileSize = 54u + imgSize;
    std::vector<uint8_t> buf(fileSize, 0x33);
    buf[0] = 'B'; buf[1] = 'M';
    buf[2] = static_cast<uint8_t>(fileSize & 0xFFu);
    buf[3] = static_cast<uint8_t>((fileSize >> 8) & 0xFFu);
    buf[4] = static_cast<uint8_t>((fileSize >> 16) & 0xFFu);
    buf[5] = static_cast<uint8_t>((fileSize >> 24) & 0xFFu);
    buf[6] = buf[7] = buf[8] = buf[9] = 0;
    buf[10] = 54; buf[11] = buf[12] = buf[13] = 0;
    buf[14] = 40; buf[15] = buf[16] = buf[17] = 0;
    buf[18] = static_cast<uint8_t>(w & 0xFF);
    buf[19] = static_cast<uint8_t>((w >> 8) & 0xFF);
    buf[20] = buf[21] = 0;
    buf[22] = static_cast<uint8_t>(h & 0xFF);
    buf[23] = static_cast<uint8_t>((h >> 8) & 0xFF);
    buf[24] = buf[25] = 0;
    buf[26] = 1; buf[27] = 0;
    buf[28] = 24; buf[29] = 0;
    for (int i = 30; i < 34; ++i) buf[i] = 0;
    buf[34] = static_cast<uint8_t>(imgSize & 0xFFu);
    buf[35] = static_cast<uint8_t>((imgSize >> 8) & 0xFFu);
    buf[36] = static_cast<uint8_t>((imgSize >> 16) & 0xFFu);
    buf[37] = static_cast<uint8_t>((imgSize >> 24) & 0xFFu);
    for (int i = 38; i < 54; ++i) buf[i] = 0;
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(reinterpret_cast<const char *>(buf.data()), static_cast<std::streamsize>(buf.size()));
    return ofs.good();
}

// SS5: SynEdit 5K-line load/nav/clear stress (full preset) + TImage repeated-load leak soak.
int runSS5(int totalRounds) {
    int fail = 0;
#ifdef _WIN32
    const unsigned long pid = static_cast<unsigned long>(_getpid());
#else
    const unsigned long pid = static_cast<unsigned long>(getpid());
#endif
    const auto nowTick = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    const auto tmpDir = std::filesystem::temp_directory_path() /
                        ("lazcpp_lab_ss5_" + std::to_string(pid) + "_" + std::to_string(nowTick));
    std::error_code ec;
    std::filesystem::create_directories(tmpDir, ec);
    if (ec) {
        std::cout << "[FAIL ] scale_soak/SS5 | failed to create temp dir: " << ec.message() << "\n" << std::flush;
        return 1;
    }
    struct DirCleanup {
        std::filesystem::path p;
        ~DirCleanup() {
            std::error_code e;
            std::filesystem::remove_all(p, e);
        }
    } cleanup{tmpDir};

    // Part A: SynEdit 5,000-line stress (only when TSynEdit is registered in full preset).
    {
        auto form = laz::Form::createStandalone();
        form->name("SS5SynForm").setStr("Position", "poDesigned").bounds(40, 40, 640, 420);
        LazHandle syn = LAZ_INVOKE(laz_create_control, "TSynEdit", form->raw(), form->raw());
        if (syn) {
            LAZ_INVOKE(laz_set_bounds, syn, 0, 0, 620, 380);
            const auto synFile = tmpDir / "big_5k.txt";
            bool wroteOk = false;
            {
                std::ofstream ofs(synFile, std::ios::binary | std::ios::trunc);
                const std::string longTail(512, 'x');
                for (int i = 1; i <= 5000; ++i) {
                    if (i % 500 == 0) {
                        ofs << "line_" << i << " " << longTail << "\n";
                    } else if (i % 100 == 0) {
                        ofs << "line_" << i << " UTF8_\xE6\xB5\x8B\xE8\xAF\x95_\xCE\xB2_\xCE\xA9\n";
                    } else {
                        ofs << "line_" << i << " int val = " << (i * 3) << ";\n";
                    }
                }
                ofs.flush();
                wroteOk = ofs.good();
            }
            const std::string synPath = lab::toUtf8(synFile);
            LazVal loadArg = laz::detail::makeArgStr(synPath.c_str());
            LazVal lineMid = laz::detail::makeArgInt(2500);
            LazVal lineEnd = laz::detail::makeArgInt(5000);
            LazVal lineTop = laz::detail::makeArgInt(1);

            bool synOk = wroteOk;
            form->show();
            for (int r = 0; r < 5 && synOk; ++r) {
                synOk = (LAZ_INVOKE(laz_call_method, syn, "LoadFromFile", &loadArg, 1, nullptr) == LAZ_OK) &&
                        (LAZ_INVOKE(laz_call_method, syn, "GotoLine", &lineMid, 1, nullptr) == LAZ_OK) &&
                        (LAZ_INVOKE(laz_call_method, syn, "GotoLine", &lineEnd, 1, nullptr) == LAZ_OK) &&
                        (LAZ_INVOKE(laz_call_method, syn, "GotoLine", &lineTop, 1, nullptr) == LAZ_OK);
                if (synOk) {
                    int64_t lineCnt = -1;
                    if (LAZ_INVOKE(laz_prop_get_int, syn, "Lines.Count", &lineCnt) == LAZ_OK) {
                        synOk = (lineCnt == 5000);
                    } else {
                        LAZ_INVOKE0(laz_clear_error);
                    }
                }
                lab::LabDriver::yield(1, 0);
                if (synOk) {
                    synOk = (LAZ_INVOKE(laz_call_method, syn, "ClearAll", nullptr, 0, nullptr) == LAZ_OK);
                }
            }
            form->hide();
            if (!synOk) {
                std::cout << "[FAIL ] scale_soak/SS5a_synedit_5k_stress\n" << std::flush;
                ++fail;
            } else {
                std::cout << "[PASS ] scale_soak/SS5a_synedit_5k_stress | lines=5000 rounds=5\n" << std::flush;
            }
        } else {
            LAZ_INVOKE0(laz_clear_error);
            std::cout << "[SKIP ] scale_soak/SS5a_synedit_5k_stress | TSynEdit unavailable (non-full preset)\n" << std::flush;
        }
    }

    // Part B: TImage repeated-load/replace steady-state leak soak (all presets; 64x64 BMP ≈ 16 KB RGBA).
    {
        const auto bmpFile = tmpDir / "soak_64x64.bmp";
        if (!writeSolidBmp24ForSoak(bmpFile, 64, 64)) {
            std::cout << "[FAIL ] scale_soak/SS5b_image_reload_soak | failed to write bmp fixture\n" << std::flush;
            return fail + 1;
        }
        const std::string bmpPath = lab::toUtf8(bmpFile);
        const int rounds = std::max(80, totalRounds);
        const int warmup = std::min(40, rounds / 4);
        std::vector<double> rssKb;
        rssKb.reserve(static_cast<size_t>(std::max(1, rounds - warmup)));

        auto form = laz::Form::createStandalone();
        form->name("SS5ImgForm").setStr("Position", "poDesigned").bounds(40, 40, 160, 160);
        LazHandle img = LAZ_INVOKE(laz_create_control, "TImage", form->raw(), form->raw());
        if (!img) {
            std::cout << "[FAIL ] scale_soak/SS5b_image_reload_soak | failed to create TImage\n" << std::flush;
            return fail + 1;
        }
        LAZ_INVOKE(laz_set_bounds, img, 0, 0, 64, 64);
        form->show();

        lab::ResourceSample steadyStart{};
        lab::ResourceSample steadyEnd{};
        bool capturedStart = false;
        int loadErrs = 0;

        for (int r = 0; r < rounds; ++r) {
            if (LAZ_INVOKE(laz_image_load_file, img, bmpPath.c_str()) != LAZ_OK) {
                ++loadErrs;
            }
            LAZ_INVOKE(laz_repaint, img);
            if (r % 4 == 0) lab::LabDriver::yield(1, 0);
            if (r >= warmup) {
                auto s = lab::sampleResources();
                if (!capturedStart) {
                    steadyStart = s;
                    capturedStart = true;
                }
                steadyEnd = s;
                rssKb.push_back(s.rssMb * 1024.0);
            }
        }
        form->hide();

        auto reg = olsRegression(rssKb);
        int64_t cbDelta = steadyEnd.callbacks - steadyStart.callbacks;
        int64_t gdiDelta = (steadyStart.gdi >= 0 && steadyEnd.gdi >= 0) ? (steadyEnd.gdi - steadyStart.gdi) : 0;
        int64_t userDelta = (steadyStart.user >= 0 && steadyEnd.user >= 0) ? (steadyEnd.user - steadyStart.user) : 0;
        int64_t fdDelta = (steadyStart.fd >= 0 && steadyEnd.fd >= 0) ? (steadyEnd.fd - steadyStart.fd) : 0;

        bool imgFail = (loadErrs > 0) || (cbDelta != 0 || steadyEnd.callbacks != 0) ||
                       (gdiDelta > 8) || (userDelta > 8) || (fdDelta > 6) ||
                       (rssKb.size() >= 20 && reg.slope > 4.0 && reg.r2 > 0.80);
        std::ostringstream metrics;
        metrics << "rounds=" << rounds << "(warmup=" << warmup << ") loadErrs=" << loadErrs
                << " rssSlope=" << std::fixed << std::setprecision(2) << reg.slope
                << "KB/r R2=" << std::setprecision(3) << reg.r2
                << " gdi=" << gdiDelta << " user=" << userDelta << " fd=" << fdDelta;
        if (imgFail) {
            std::cout << "[FAIL ] scale_soak/SS5b_image_reload_soak | " << metrics.str() << "\n" << std::flush;
            ++fail;
        } else {
            std::cout << "[PASS ] scale_soak/SS5b_image_reload_soak | " << metrics.str() << "\n" << std::flush;
        }
    }

    return fail;
}

} // namespace

int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    int soakRounds = 60;
    bool onlySS5 = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--dll" && i + 1 < argc) dllPath = argv[++i];
        else if (a == "--soak-rounds" && i + 1 < argc) soakRounds = std::max(35, std::atoi(argv[++i]));
        else if (a == "--only-ss5") onlySS5 = true;
    }

    try {
        laz::Runtime rt(dllPath);
        auto app = laz::Application::instance();
        app.title("lab_scale_soak").initialize();

        int fail = 0;
        if (!onlySS5) {
            fail += runSS1();
            fail += runSS2();
            fail += runSS3(rt);
            fail += runSS4(soakRounds);
        }
        fail += runSS5(soakRounds);
        return fail == 0 ? 0 : 1;
    } catch (const std::exception &ex) {
        std::cerr << "FATAL: " << ex.what() << "\n";
        return 2;
    }
}
