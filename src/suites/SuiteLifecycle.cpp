#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"

#include <cmath>
#include <string>

LAB_TEST("lifecycle/nested_tree_soak", ctx) {
    const int rounds = std::max(10, ctx.config().cycles);
    auto form = laz::Form::createStandalone();
    form->name("LifeSoakForm").setStr("Position", "poDesigned").bounds(40, 40, 520, 360);
    form->show();
    lab::LabDriver::yield(4, 2);

    // Warm up once before taking baseline
    {
        auto p = form->add<laz::Panel>().align(LAZ_AL_CLIENT);
        auto pc = p.add<laz::PageControl>().align(LAZ_AL_CLIENT);
        auto t0 = pc.addTab("Warm");
        auto b = t0.add<laz::Button>("Warm").bounds(10, 10, 80, 28);
        b.onClick([]() {});
        lab::LabDriver::yield(2, 1);
        LAZ_INVOKE(laz_free, p.raw());
        lab::LabDriver::yield(2, 1);
    }

    auto before = lab::sampleResources();
    for (int i = 0; i < rounds; ++i) {
        auto root = form->add<laz::Panel>().align(LAZ_AL_CLIENT);
        auto pc = root.add<laz::PageControl>().align(LAZ_AL_CLIENT);
        auto t0 = pc.addTab("PageA");
        auto t1 = pc.addTab("PageB");
        auto sb = t0.add<laz::ScrollBox>().align(LAZ_AL_CLIENT);
        auto ed = sb.add<laz::Edit>("val").bounds(10, 10, 160, 24);
        auto cb = sb.add<laz::ComboBox>().bounds(10, 44, 160, 24).addItem("A").addItem("B").itemIndex(0);
        auto bt = t1.add<laz::Button>("Hit").bounds(10, 10, 90, 28);
        ed.onChange([]() {});
        cb.onChange([]() {});
        bt.onClick([]() {});
        pc.tabIndex(1);
        lab::LabDriver::yield(1, 0);
        LAZ_INVOKE(laz_free, root.raw());
    }
    lab::LabDriver::yield(4, 2);
    auto after = lab::sampleResources();
    form->hide();

    LAB_CHECK(ctx, after.callbacks == before.callbacks,
              "callback leak after nested tree soak: " + std::to_string(before.callbacks) +
              " -> " + std::to_string(after.callbacks));
    if (before.gdi >= 0 && after.gdi >= 0) {
        LAB_CHECK(ctx, (after.gdi - before.gdi) <= 16,
                  "GDI leak: " + std::to_string(before.gdi) + " -> " + std::to_string(after.gdi));
        LAB_CHECK(ctx, (after.user - before.user) <= 16,
                  "USER leak: " + std::to_string(before.user) + " -> " + std::to_string(after.user));
    }
    if (before.fd >= 0 && after.fd >= 0) {
        LAB_CHECK(ctx, (after.fd - before.fd) <= 4,
                  "FD leak: " + std::to_string(before.fd) + " -> " + std::to_string(after.fd));
    }
    double rssDelta = after.rssMb - before.rssMb;
#if defined(__SANITIZE_ADDRESS__)
    constexpr bool kUnderAsan = true;
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer)
    constexpr bool kUnderAsan = true;
#  else
    constexpr bool kUnderAsan = false;
#  endif
#else
    constexpr bool kUnderAsan = false;
#endif
    if (!kUnderAsan) {
        LAB_CHECK(ctx, rssDelta < 24.0, "RSS grew excessively: +" + std::to_string(rssDelta) + " MB");
    }
    ctx.noteMetric("rounds=" + std::to_string(rounds) +
                   " rssDelta=" + std::to_string(rssDelta) + "MB" + (kUnderAsan ? "(asan)" : ""));
}

LAB_TEST("lifecycle/destroy_self_in_callback", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("SelfDestroyForm").setStr("Position", "poDesigned").bounds(40, 40, 320, 180);
    auto btn = form->add<laz::Button>("SelfDestruct").bounds(16, 16, 120, 28);
    int fired = 0;
    LazHandle rawBtn = btn.raw();
    btn.onClick([&]() {
        ++fired;
        LAZ_INVOKE(laz_free, rawBtn);
    });
    btn.click();
    lab::LabDriver::yield(4, 2);
    LAB_CHECK(ctx, fired == 1, "self-destroy callback fired once");
    LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 0, "self-destroy freed its own CallbackBox");
}

LAB_TEST("lifecycle/destroy_sibling_and_parent_in_callback", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("ParentDestroyForm").setStr("Position", "poDesigned").bounds(40, 40, 360, 220);

    // 1. Destroy sibling with attached callback
    auto panel1 = form->add<laz::Panel>().bounds(10, 10, 320, 80);
    auto b1 = panel1.add<laz::Button>("KillSibling").bounds(10, 10, 120, 28);
    auto b2 = panel1.add<laz::Button>("Victim").bounds(150, 10, 120, 28);
    b2.onClick([]() {});
    b2.onMouseDown([](int32_t, uint32_t, int32_t, int32_t) {});
    LazHandle victimRaw = b2.raw();
    b1.onClick([&]() { LAZ_INVOKE(laz_free, victimRaw); });
    LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 3, "3 callbacks before sibling destroy");
    b1.click();
    lab::LabDriver::yield(3, 2);
    LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 1, "sibling callbacks freed (only b1 left)");

    // 2. Destroy parent container from inside child button callback
    auto panel2 = form->add<laz::Panel>().bounds(10, 100, 320, 90);
    auto childA = panel2.add<laz::Button>("KillParent").bounds(10, 10, 120, 28);
    auto childB = panel2.add<laz::Edit>("Other").bounds(150, 10, 140, 24);
    childB.onChange([]() {});
    LazHandle parentRaw = panel2.raw();
    childA.onClick([&]() { LAZ_INVOKE(laz_free, parentRaw); });
    childA.click();
    lab::LabDriver::yield(4, 2);
    LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 1, "parent destroy freed all child callbacks");
}

LAB_TEST("lifecycle/runtime_reparent", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("ReparentForm").setStr("Position", "poDesigned").bounds(40, 40, 420, 200);
    auto panelA = form->add<laz::Panel>().bounds(10, 10, 180, 160);
    auto panelB = form->add<laz::Panel>().bounds(210, 10, 180, 160);
    auto btn = panelA.add<laz::Button>("Mover").bounds(16, 16, 120, 28);

    int hits = 0;
    btn.onClick([&]() { ++hits; });
    form->show();
    lab::LabDriver::yield(3, 2);

    for (int i = 0; i < 6; ++i) {
        LazHandle target = (i % 2 == 0) ? panelB.raw() : panelA.raw();
        LAZ_INVOKE(laz_set_parent, btn.raw(), target);
        lab::LabDriver::yield(2, 1);
        LAB_CHECK(ctx, LAZ_INVOKE(laz_get_parent, btn.raw()) == target, "parent updated cleanly");
        btn.click();
    }
    form->hide();
    LAB_CHECK(ctx, hits == 6, "reparented button clicked 6 times");
}

LAB_TEST("lifecycle/rapid_rebind_and_clear_event", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("RebindForm").setStr("Position", "poDesigned").bounds(40, 40, 320, 180);
    auto btn = form->add<laz::Button>("Multi").bounds(16, 16, 120, 28);

    int lastTag = 0;
    for (int i = 1; i <= 200; ++i) {
        btn.onClick([&, i]() { lastTag = i; });
        btn.onMouseDown([](int32_t, uint32_t, int32_t, int32_t) {});
        btn.onMouseMove([](uint32_t, int32_t, int32_t) {});
        btn.onKeyDown([](uint16_t &, uint32_t) {});
    }
    LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 4, "200 rebinds keep exactly 4 active slots");
    btn.click();
    LAB_CHECK(ctx, lastTag == 200, "latest bound closure ran");

    btn.clearEvent("OnClick");
    btn.clearEvent("OnMouseDown");
    btn.clearEvent("OnMouseMove");
    btn.clearEvent("OnKeyDown");
    LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 0, "generalized clearEvent freed all 4 slots");
    lastTag = 0;
    btn.click();
    LAB_CHECK(ctx, lastTag == 0, "cleared OnClick no longer fires");
}

LAB_TEST("lifecycle/grid_rebind_and_detach_in_select_cell", ctx) {
    // Tests deferred slot teardown (DetachOrFree / FInCall / PGridDispatchFrame)
    // when OnSelectCell clears or replaces its own callback while dispatching.
    // Note: freeing the grid handle synchronously inside OnSelectCell is avoided
    // here because LCL's TCustomGrid.CheckPosition/MoveExtend touches Self right
    // after SelectCell returns.
    auto form = laz::Form::createStandalone();
    form->name("GridSelectSelfForm").setStr("Position", "poDesigned").bounds(40, 40, 360, 220);

    // 1. Clear OnSelectCell from inside itself during CreateWnd -> CheckPosition -> SelectCell
    {
        auto sg = form->add<laz::StringGrid>(4, 4).bounds(12, 12, 320, 180);
        sg.cell(0, 0, "H0").cell(1, 1, "V1");
        int hits = 0;
        sg.onSelectCell([&](int32_t, int32_t, bool &canSelect) {
            ++hits;
            canSelect = true;
            sg.onSelectCell(nullptr);
        });
        LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 1, "1 OnSelectCell slot before show");
        form->show();
        lab::LabDriver::yield(4, 2);
        form->hide();
        LAB_CHECK(ctx, hits == 1, "OnSelectCell fired once and cleared itself (hits=" + std::to_string(hits) + ")");
        LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 0, "deferred detach freed cleared OnSelectCell CallbackBox");
        LAZ_INVOKE(laz_free, sg.raw());
        lab::LabDriver::yield(2, 1);
    }

    // 2. Replace OnSelectCell with a new handler from inside itself, then free the grid cleanly
    {
        auto sg = form->add<laz::StringGrid>(4, 4).bounds(12, 12, 320, 180);
        int firstHits = 0;
        int secondHits = 0;
        sg.onSelectCell([&](int32_t, int32_t, bool &canSelect) {
            ++firstHits;
            canSelect = true;
            sg.onSelectCell([&](int32_t, int32_t, bool &canSel2) {
                ++secondHits;
                canSel2 = true;
            });
        });
        form->show();
        lab::LabDriver::yield(4, 2);
        form->hide();
        LAB_CHECK(ctx, firstHits == 1, "initial OnSelectCell fired once");
        LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 1, "rebind replaced slot leaving exactly 1 active CallbackBox");
        LAZ_INVOKE(laz_free, sg.raw());
        lab::LabDriver::yield(2, 1);
        LAB_CHECK(ctx, laz::Runtime::activeCallbackCount() == 0, "freeing grid released replacement OnSelectCell CallbackBox");
    }
}
