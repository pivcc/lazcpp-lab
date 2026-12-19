#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"

#include <atomic>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

// RH1: 50 short-lived worker threads TLS storm + move-only return & exception propagation in runOnUI
LAB_TEST("runtime_hazards/worker_tls_storm_and_return_types", ctx) {
    auto &rt = ctx.runtime();
    auto app = laz::Application::instance();

    // Shared state survives even if a timeout throws FailSignal while queued postToUI tasks drain
    struct Rh1State {
        std::atomic<int> syncExecuted{0};
        std::atomic<int> asyncExecuted{0};
        std::atomic<int> wrongThread{0};
        std::atomic<int> returnMismatch{0};
        std::atomic<int> exMismatch{0};
    };
    auto st = std::make_shared<Rh1State>();
    auto resBefore = lab::sampleResources();

    constexpr int kWaves = 5;
    constexpr int kPerWave = 10; // 50 short-lived OS threads total

    for (int wave = 0; wave < kWaves; ++wave) {
        auto doneInWave = std::make_shared<std::atomic<int>>(0);
        std::vector<std::thread> threads;
        threads.reserve(kPerWave);
        for (int i = 0; i < kPerWave; ++i) {
            int id = wave * kPerWave + i;
            threads.emplace_back([&rt, st, doneInWave, id]() {
                try {
                    // 1. Move-only unique_ptr return across thread boundary
                    auto ptr = rt.runOnUI([st, id]() -> std::unique_ptr<int> {
                        if (!laz::Runtime::isUIThread()) st->wrongThread.fetch_add(1);
                        st->syncExecuted.fetch_add(1);
                        return std::make_unique<int>(1000 + id);
                    });
                    if (!ptr || *ptr != 1000 + id) st->returnMismatch.fetch_add(1);

                    // 2. Every 10th thread verifies UTF-8 string return + exact exception rethrow
                    if (id % 10 == 0) {
                        std::string s = rt.runOnUI([id]() -> std::string {
                            return "线程-" + std::to_string(id);
                        });
                        if (s != "线程-" + std::to_string(id)) st->returnMismatch.fetch_add(1);

                        bool caughtExact = false;
                        try {
                            rt.runOnUI([id]() -> int {
                                throw std::invalid_argument("rh1-ex-" + std::to_string(id));
                            });
                        } catch (const std::invalid_argument &ex) {
                            caughtExact = (std::string(ex.what()) == "rh1-ex-" + std::to_string(id));
                        } catch (...) {
                            caughtExact = false;
                        }
                        if (!caughtExact) st->exMismatch.fetch_add(1);
                    }

                    // 3. Fire-and-forget postToUI right before OS thread exits
                    rt.postToUI([st]() {
                        if (!laz::Runtime::isUIThread()) st->wrongThread.fetch_add(1);
                        st->asyncExecuted.fetch_add(1);
                    });
                } catch (...) {
                    st->exMismatch.fetch_add(1);
                }
                doneInWave->fetch_add(1);
            });
        }

        // Pump UI thread until all workers finish (never block UI thread in join() before pumping)
        bool waveOk = lab::LabDriver::waitUntil([&]() {
            return doneInWave->load() == kPerWave;
        }, 10000, 2);
        if (!waveOk) {
            // Extra drain pump before detaching any stuck worker so UI thread never deadlocks
            lab::LabDriver::yield(10, 5);
            for (auto &t : threads) {
                if (t.joinable()) {
                    if (doneInWave->load() == kPerWave) t.join();
                    else t.detach();
                }
            }
            LAB_CHECK(ctx, false, "worker TLS storm wave timed out (possible deadlock)");
        }
        for (auto &t : threads) {
            if (t.joinable()) t.join();
        }
    }

    bool asyncDrained = lab::LabDriver::waitUntil([&]() {
        return st->asyncExecuted.load() == kWaves * kPerWave;
    }, 5000, 5);
    app.processMessages();

    auto resAfter = lab::sampleResources();
    LAB_CHECK(ctx, st->syncExecuted.load() == 50,
              "expected 50 sync runOnUI executions, got " + std::to_string(st->syncExecuted.load()));
    LAB_CHECK(ctx, asyncDrained && st->asyncExecuted.load() == 50,
              "expected 50 async postToUI executions, got " + std::to_string(st->asyncExecuted.load()));
    LAB_CHECK(ctx, st->wrongThread.load() == 0, "UI tasks ran off UI thread");
    LAB_CHECK(ctx, st->returnMismatch.load() == 0, "move-only unique_ptr or UTF-8 return mismatch");
    LAB_CHECK(ctx, st->exMismatch.load() == 0, "cross-thread exception propagation mismatch");
    if (resBefore.fd >= 0 && resAfter.fd >= 0) {
        LAB_CHECK(ctx, resAfter.fd - resBefore.fd <= 8,
                  "FD leak across 50 short-lived worker threads: " + std::to_string(resBefore.fd) +
                  " -> " + std::to_string(resAfter.fd));
    }

    ctx.noteMetric("threads=50 sync=50 async=50 uniquePtr=ok exRethrow=5");
}

// RH2: Nested message-pump re-entrancy (showModal & processMessages inside OnClick + mid-handler destruction)
LAB_TEST("runtime_hazards/nested_message_pump_reentrancy", ctx) {
    // Declare all callback-captured locals BEFORE Owned<Form> so unwind cannot UAF
    lab::EventSpy spy;
    int innerClicks = 0;
    int modalResult = 0;
    bool panelDestroyed = false;
    bool outerHandlerFinished = false;

    auto form = laz::Form::createStandalone();
    form->name("RH2Form").caption("RH2 Reentrancy").bounds(60, 60, 380, 220);
    ctx.attachForm(form->raw());
    ctx.attachSpy(&spy);

    auto btnOuter = form->add<laz::Button>("Outer").name("BtnOuter").bounds(16, 16, 120, 30);
    auto btnInner = form->add<laz::Button>("Inner").name("BtnInner").bounds(150, 16, 120, 30);

    btnInner.onClick([&]() {
        ++innerClicks;
        spy.record("InnerClick");
    });

    btnOuter.onClick([&]() {
        spy.record("OuterStart");
        // Pump messages re-entrantly inside OnClick
        laz::Application::instance().processMessages();

        // Open a nested modal form from inside OnClick
        auto dlg = laz::Form::createStandalone();
        dlg->name("RH2Modal").caption("Nested Modal").bounds(120, 120, 260, 140);
        auto btnOk = dlg->add<laz::Button>("OK").bounds(16, 16, 90, 28).modalResult(LAZ_MR_OK);
        auto t = laz::Timer::create(dlg->raw(), 30, false);
        t.onTimer([&]() {
            t.enabled(false);
            spy.record("ModalTimerFire");
            // Re-entrantly click another control on the outer form during modal loop
            btnInner.click();
            btnOk.click();
        });
        t.enabled(true);
        modalResult = dlg->showModal();
        spy.record("OuterEnd");
    });

    form->show();
    lab::LabDriver::yield(4, 4);

    btnOuter.click();
    lab::LabDriver::yield(4, 4);

    LAB_CHECK(ctx, modalResult == LAZ_MR_OK, "nested modalResult expected mrOK, got " + std::to_string(modalResult));
    LAB_CHECK(ctx, innerClicks == 1, "re-entrant inner click expected 1");
    LAB_CHECK(ctx, spy.hasSubsequence({"OuterStart", "ModalTimerFire", "InnerClick", "OuterEnd"}),
              "re-entrancy event sequence mismatch:\n" + spy.dump());

    // Part B: Re-entrant processMessages() while timer destroys parent panel of active button
    auto hostPanel = form->add<laz::Panel>().name("DoomedHost").bounds(16, 70, 320, 90);
    auto doomedBtn = hostPanel.add<laz::Button>("SelfPumpDestroy").bounds(12, 12, 160, 30);

    auto killTimer = laz::Timer::create(form->raw(), 15, false);
    killTimer.onTimer([&]() {
        killTimer.enabled(false);
        if (!panelDestroyed) {
            panelDestroyed = true;
            LAZ_INVOKE(laz_free, hostPanel.raw());
        }
    });

    doomedBtn.onClick([&]() {
        killTimer.enabled(true);
        lab::LabDriver::waitUntil([&]() { return panelDestroyed; }, 1000, 5);
        killTimer.enabled(false);
        outerHandlerFinished = true;
    });

    doomedBtn.click();
    lab::LabDriver::yield(6, 4);

    LAB_CHECK(ctx, panelDestroyed && outerHandlerFinished,
              "re-entrant parent destruction during OnClick did not complete cleanly");

    ctx.noteMetric("modalMr=1 innerClicks=1 midHandlerDestroy=ok");
    form->hide();
    ctx.clearForensics();
}

// RH3: Destroy during frequent repaint/invalidate + Owned<T> & StringList move/self-move/reset edges
LAB_TEST("runtime_hazards/destroy_during_repaint_and_owned_move", ctx) {
    int paintCalls = 0;
    int freedRounds = 0;
    for (int round = 0; round < 10; ++round) {
        bool panelFreed = false;
        auto form = laz::Form::createStandalone();
        form->name("RH3Form").caption("RH3 Repaint Destroy").bounds(50, 50, 300, 200);
        auto panel = form->add<laz::Panel>().align(LAZ_AL_CLIENT);
        auto pb = panel.add<laz::PaintBox>().align(LAZ_AL_CLIENT);

        pb.onPaint([&]() {
            ++paintCalls;
            auto c = pb.canvas();
            c.brush(0x305080, 0).rectangle(0, 0, 280, 180);
        });

        auto t = laz::Timer::create(form->raw(), 5, false);
        t.onTimer([&]() {
            if (!panelFreed) {
                pb.invalidate();
                pb.repaint();
                panelFreed = true;
                t.enabled(false);
                // Destroy panel while repaint/invalidate is hot
                LAZ_INVOKE(laz_free, panel.raw());
            }
        });

        form->show();
        lab::LabDriver::yield(1, 2);
        t.enabled(true);
        pb.invalidate();
        bool ok = lab::LabDriver::waitUntil([&]() { return panelFreed; }, 1000, 3);
        t.enabled(false);
        if (ok) ++freedRounds;
        // Immediately destroy form with queued paints still settling
        form->invalidate();
        form.reset();
        lab::LabDriver::yield(2, 2);
    }
    LAB_CHECK(ctx, freedRounds == 10 && paintCalls >= 8,
              "expected 10 hot-repaint destroys with active paints (got freed=" + std::to_string(freedRounds) +
              " paints=" + std::to_string(paintCalls) + ")");

    // Owned<Form> move semantics, self-move-assignment, and idempotent reset()
    {
        auto a = laz::Form::createStandalone();
        a->caption("Owned-A");
        LazHandle hA = a.raw();
        LAB_CHECK(ctx, static_cast<bool>(a) && hA != nullptr, "Owned a valid");

        // Move constructor
        laz::Owned<laz::Form> b(std::move(a));
        LAB_CHECK(ctx, !a && b.raw() == hA, "Owned move-construct transfers handle");

        // Move assignment over existing live handle (must free previous handle cleanly)
        auto c = laz::Form::createStandalone();
        c->caption("Owned-C");
        c = std::move(b);
        LAB_CHECK(ctx, !b && c.raw() == hA && c->caption() == "Owned-A",
                  "Owned move-assign frees previous and transfers handle");

        // Self-move-assignment must be safe no-op
        auto *cPtr = &c;
        *cPtr = std::move(c);
        LAB_CHECK(ctx, static_cast<bool>(c) && c.raw() == hA && c->caption() == "Owned-A",
                  "Owned self-move-assign must preserve live handle");

        // Multiple reset() calls must be idempotent
        c.reset();
        c.reset();
        LAB_CHECK(ctx, !c && c.raw() == nullptr, "Owned double reset idempotent");
    }

    // StringList move semantics, self-move-assignment, and idempotent reset()
    {
        laz::StringList s1;
        s1.add("alpha");
        s1.add("beta");
        laz::StringList s2(std::move(s1));
        LAB_CHECK(ctx, !s1 && s2.count() == 2 && s2.at(1) == "beta", "StringList move-construct");

        laz::StringList s3;
        s3.add("old");
        s3 = std::move(s2);
        LAB_CHECK(ctx, !s2 && s3.count() == 2 && s3.at(0) == "alpha", "StringList move-assign");

        auto *s3Ptr = &s3;
        *s3Ptr = std::move(s3);
        LAB_CHECK(ctx, static_cast<bool>(s3) && s3.count() == 2, "StringList self-move-assign");

        s3.reset();
        s3.reset();
        LAB_CHECK(ctx, !s3, "StringList double reset");
    }

    ctx.noteMetric("repaintDestroyRounds=10 paints=" + std::to_string(paintCalls) + " ownedMove=ok");
}
