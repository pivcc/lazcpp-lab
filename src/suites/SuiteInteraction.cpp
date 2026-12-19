#include "core/LabHarness.hpp"
#include "core/EventSpy.hpp"
#include "core/LabDriver.hpp"

#include <string>

LAB_TEST("interaction/mouse_click_and_dblclick", ctx) {
    if (!lab::LabDriver::nativeInputAvailable()) {
        ctx.xfail("Native OS input driver unavailable on this host (no XTest/Accessibility)");
    }

    lab::EventSpy spy;
    ctx.attachSpy(&spy);

    auto form = laz::Form::createStandalone();
    form->name("InteractMouseForm").borderStyle("bsNone").setStr("Position", "poDesigned").bounds(60, 60, 400, 240);
    ctx.attachForm(form->raw());

    auto btn = form->add<laz::Button>("HitMe").name("BtnHit").bounds(20, 20, 120, 32);
    btn.onMouseDown([&](int32_t, uint32_t, int32_t, int32_t) { spy.record("Btn:Down"); });
    btn.onMouseUp([&](int32_t, uint32_t, int32_t, int32_t) { spy.record("Btn:Up"); });
    btn.onClick([&]() { spy.record("Btn:Click"); });

    auto pad = form->add<laz::Panel>().name("DblPad").bounds(20, 72, 220, 100).bevelOuter("bvLowered");
    pad.onDblClick([&]() { spy.record("Pad:DblClick"); });

    form->show();
    lab::LabDriver::yield(6, 5);

    LAB_CHECK(ctx, lab::LabDriver::clickControl(form->raw(), btn.raw()), "clickControl succeeded");
    bool clicked = lab::LabDriver::waitUntil([&]() { return spy.contains("Btn:Click"); }, 1000, 10);
    LAB_CHECK(ctx, clicked, "OS click triggered Button OnClick:\n" + spy.dump());
    LAB_CHECK(ctx, spy.hasSubsequence({"Btn:Down", "Btn:Up"}), "MouseDown preceded MouseUp:\n" + spy.dump());

    LAB_CHECK(ctx, lab::LabDriver::doubleClickControl(form->raw(), pad.raw()), "doubleClickControl succeeded");
    bool dbl = lab::LabDriver::waitUntil([&]() { return spy.contains("Pad:DblClick"); }, 1000, 10);
    LAB_CHECK(ctx, dbl, "OS double-click triggered Panel OnDblClick:\n" + spy.dump());

    form->hide();
    ctx.clearForensics();
}

LAB_TEST("interaction/keyboard_typing_and_focus", ctx) {
    if (!lab::LabDriver::nativeInputAvailable()) {
        ctx.xfail("Native OS input driver unavailable on this host");
    }

    lab::EventSpy spy;
    ctx.attachSpy(&spy);

    auto form = laz::Form::createStandalone();
    form->name("InteractKeyForm").borderStyle("bsNone").setStr("Position", "poDesigned").bounds(60, 60, 400, 200);
    ctx.attachForm(form->raw());

    auto ed1 = form->add<laz::Edit>("").name("Ed1").text("").bounds(20, 20, 240, 26);
    auto ed2 = form->add<laz::Edit>("").name("Ed2").text("").bounds(20, 62, 240, 26);
    ed1.onChange([&]() { spy.record("Ed1:Change"); });
    ed2.onChange([&]() { spy.record("Ed2:Change"); });

    form->show();
    lab::LabDriver::yield(6, 5);

    LAB_CHECK(ctx, lab::LabDriver::typeAscii(form->raw(), ed1.raw(), "LazLab123"), "typeAscii into Ed1");
    bool got1 = lab::LabDriver::waitUntil([&]() { return ed1.text() == "LazLab123"; }, 1000, 10);
    LAB_CHECK(ctx, got1, "Ed1 received typed text, got: '" + ed1.text() + "'");
    LAB_CHECK(ctx, spy.count("Ed1:Change") >= 1, "Ed1 OnChange fired during typing");

    LAB_CHECK(ctx, lab::LabDriver::typeAscii(form->raw(), ed2.raw(), "FocusOK"), "typeAscii into Ed2");
    bool got2 = lab::LabDriver::waitUntil([&]() { return ed2.text() == "FocusOK"; }, 1000, 10);
    LAB_CHECK(ctx, got2, "Ed2 received typed text, got: '" + ed2.text() + "'");

    form->hide();
    ctx.clearForensics();
}

LAB_TEST("interaction/mouse_wheel_and_splitter_drag", ctx) {
    if (!lab::LabDriver::nativeInputAvailable()) {
        ctx.xfail("Native OS input driver unavailable on this host");
    }

    auto form = laz::Form::createStandalone();
    form->name("InteractWheelSplitForm").borderStyle("bsNone").setStr("Position", "poDesigned").bounds(60, 60, 500, 260);
    ctx.attachForm(form->raw());

    auto left = form->add<laz::Panel>().name("LeftP").caption("").align(LAZ_AL_LEFT).width(150).bevelOuter("bvLowered");
    auto split = form->add<laz::Splitter>(LAZ_AL_LEFT).name("Split").left(150).width(8);
    auto right = form->add<laz::Panel>().name("RightP").caption("").align(LAZ_AL_CLIENT).bevelOuter("bvLowered");

    int lastWheel = 0;
    int wheelHits = 0;
    right.onMouseWheel([&](int32_t delta, uint32_t, int32_t, int32_t, bool &handled) {
        lastWheel = delta;
        ++wheelHits;
        handled = true;
    });

    form->show();
    lab::LabDriver::yield(6, 5);

    LAB_CHECK(ctx, lab::LabDriver::wheelControl(form->raw(), right.raw(), 120), "wheel up injected");
    bool upHit = lab::LabDriver::waitUntil([&]() { return wheelHits >= 1 && lastWheel > 0; }, 1000, 10);
    LAB_CHECK(ctx, upHit, "OnMouseWheel up fired with positive delta (got " + std::to_string(lastWheel) + ")");

    LAB_CHECK(ctx, lab::LabDriver::wheelControl(form->raw(), right.raw(), -120), "wheel down injected");
    bool downHit = lab::LabDriver::waitUntil([&]() { return wheelHits >= 2 && lastWheel < 0; }, 1000, 10);
    LAB_CHECK(ctx, downHit, "OnMouseWheel down fired with negative delta (got " + std::to_string(lastWheel) + ")");

    int32_t wBefore = 0;
    LAZ_INVOKE(laz_get_bounds, left.raw(), nullptr, nullptr, &wBefore, nullptr);
    LAB_CHECK(ctx, lab::LabDriver::dragControl(form->raw(), split.raw(), 60, 0), "splitter drag injected");
    lab::LabDriver::yield(6, 5);
    int32_t wAfter = 0;
    LAZ_INVOKE(laz_get_bounds, left.raw(), nullptr, nullptr, &wAfter, nullptr);

    ctx.noteMetric("wheelHits=" + std::to_string(wheelHits) +
                   " splitW=" + std::to_string(wBefore) + "->" + std::to_string(wAfter));
    LAB_CHECK(ctx, wAfter > wBefore + 15,
              "Splitter drag did not grow left pane (" + std::to_string(wBefore) + " -> " + std::to_string(wAfter) + ")");
    form->hide();
    ctx.clearForensics();
}
