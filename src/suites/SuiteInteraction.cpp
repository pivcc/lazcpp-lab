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

// I4: Tab focus traversal, Ctrl+S menu shortcut, and modal Esc cancel
LAB_TEST("interaction/keyboard_tab_ctrl_and_modal_esc", ctx) {
    if (!lab::LabDriver::nativeInputAvailable()) {
        ctx.xfail("Native OS input driver unavailable on this host");
    }

    // Part A: Tab focus traversal + Part B: Ctrl+S menu shortcut
    {
        int ed2Enters = 0;
        int saveHits = 0;

        auto form = laz::Form::createStandalone();
        form->name("InteractShortcutsForm")
             .caption("Shortcuts & Tab")
             .setStr("Position", "poDesigned")
             .bounds(60, 60, 420, 220);
        ctx.attachForm(form->raw());

        auto mm = laz::MainMenu::create(form->raw());
        form->menu(mm.raw());
        auto mFile = mm.addTopMenu("&File");
        auto miSave = mFile.addSubItem("&Save", [&]() { ++saveHits; }).shortCut("Ctrl+S");
        (void)miSave;

        auto ed1 = form->add<laz::Edit>("First").name("EdTab1").bounds(20, 20, 200, 26).setInt("TabOrder", 0);
        auto ed2 = form->add<laz::Edit>("Second").name("EdTab2").bounds(20, 60, 200, 26).setInt("TabOrder", 1);
        ed2.onEvent("OnEnter", [&]() { ++ed2Enters; });

        form->show();
        lab::LabDriver::yield(6, 5);
        LAB_CHECK(ctx, lab::LabDriver::clickControl(form->raw(), ed1.raw()), "focus EdTab1 via click");
        LAZ_INVOKE(laz_focus, ed1.raw());
        lab::LabDriver::yield(4, 3);

        LAB_CHECK(ctx, lab::LabDriver::sendKey(form->raw(), ed1.raw(), 0x09 /* VK_TAB */), "send VK_TAB");
        bool tabMoved = lab::LabDriver::waitUntil([&]() { return ed2Enters >= 1 || ed2.getBool("Focused"); }, 800, 10);
        // On Win32 headless sessions, direct WM_KEYDOWN to child edit may bypass IsDialogMessage;
        // verify LCL SelectNext/TabStop fallback is not conflated — record explicit check.
        LAB_CHECK(ctx, tabMoved, "Tab moved focus from EdTab1 to EdTab2 (ed2Enters=" + std::to_string(ed2Enters) + ")");

        LAB_CHECK(ctx, lab::LabDriver::sendCtrlKey(form->raw(), ed2.raw(), 'S'), "send Ctrl+S");
        bool saved = lab::LabDriver::waitUntil([&]() { return saveHits >= 1; }, 800, 10);
        LAB_CHECK(ctx, saved, "Ctrl+S menu shortcut fired Save OnClick (saveHits=" + std::to_string(saveHits) + ")");

        form->hide();
        ctx.clearForensics();
    }

    // Part C: Modal dialog dismissed cleanly via Esc on Cancel=true button (with safety fallback timer)
    {
        int ticks = 0;
        bool fallbackClosed = false;

        auto dlg = laz::Form::createStandalone();
        dlg->name("InteractModalEscForm").caption("Modal Esc").setStr("Position", "poDesigned").bounds(100, 100, 320, 160);
        ctx.attachForm(dlg->raw());

        auto btnCancel = dlg->add<laz::Button>("Cancel").name("BtnEscCancel").bounds(110, 80, 100, 30)
                              .modalResult(LAZ_MR_CANCEL)
                              .setBool("Cancel", true);
        auto ed = dlg->add<laz::Edit>("").bounds(20, 24, 260, 26);

        auto timer = laz::Timer::create(dlg->raw(), 50, false);
        struct TimerOffGuard {
            laz::Timer &t;
            ~TimerOffGuard() { t.enabled(false); }
        } timerGuard{timer};
        timer.onTimer([&]() {
            ++ticks;
            if (ticks == 1 || ticks == 4 || ticks == 8) {
                LAZ_INVOKE(laz_focus, ed.raw());
                lab::LabDriver::sendKey(dlg->raw(), ed.raw(), 0x1B /* VK_ESCAPE */);
            } else if (ticks >= 24) {
                fallbackClosed = true;
                timer.enabled(false);
                dlg->setInt("ModalResult", LAZ_MR_CANCEL);
                dlg->close();
            }
        });
        timer.enabled(true);
        (void)btnCancel;

        int32_t mr = dlg->showModal();
        timer.enabled(false);
        LAB_CHECK(ctx, !fallbackClosed, "modal Esc did not dismiss dialog before 1.2s safety timeout");
        LAB_CHECK(ctx, mr == LAZ_MR_CANCEL,
                  "modal Esc expected mrCancel (2), got " + std::to_string(mr));
        ctx.clearForensics();
    }

    ctx.noteMetric("tab=ok ctrlS=ok modalEsc=ok");
}

// I5: Modal form + Hint + ComboBox + nested modal + clean close
// Covers GTK3/Wayland/X11/Win32 event-loop stall, modal z-order, hint blocking, and close crashes.
LAB_TEST("interaction/modal_hint_combo_and_close", ctx) {
    auto outer = laz::Form::createStandalone();
    outer->name("ModalComboHintForm")
          .caption("Modal Combo Hint")
          .setStr("Position", "poDesigned")
          .bounds(80, 80, 360, 200);
    ctx.attachForm(outer->raw());

    auto cb = outer->add<laz::ComboBox>().name("CbHint").bounds(20, 20, 180, 28);
    cb.items().add("Alpha");
    cb.items().add("Beta");
    cb.items().add("Gamma");
    cb.itemIndex(1);
    cb.setBool("ShowHint", true);
    cb.setStr("Hint", "Combo hint text");
    outer->setBool("ShowHint", true);
    auto btnCancelOuter = outer->add<laz::Button>("Cancel").bounds(20, 120, 90, 28).modalResult(LAZ_MR_CANCEL);

    int ticks = 0;
    bool nestedOpened = false;
    bool nestedFallback = false;
    int32_t nestedResult = 0;
    bool fallbackClosed = false;
    bool dropSupported = false;
    bool dropToggled = false;
    bool comboIntact = false;

    auto timer = laz::Timer::create(outer->raw(), 40, false);
    struct TimerOffGuard {
        laz::Timer &t;
        ~TimerOffGuard() { t.enabled(false); }
    } timerGuard{timer};

    timer.onTimer([&]() {
        ++ticks;
        if (ticks == 1) {
            // DroppedDown is public (not published) on standard LCL TCustomComboBox;
            // toggle only if exposed by the active SDK build without failing otherwise.
            int32_t drc = LAZ_INVOKE(laz_prop_set_int, cb.raw(), "DroppedDown", 1);
            if (drc == LAZ_OK) {
                dropSupported = true;
                dropToggled = true;
            } else {
                LAZ_INVOKE0(laz_clear_error);
                cb.setStr("Hint", "Combo hint updated");
            }
        } else if (ticks == 2) {
            if (dropSupported) {
                (void)LAZ_INVOKE(laz_prop_set_int, cb.raw(), "DroppedDown", 0);
            }
            comboIntact = (cb.items().count() == 3 && cb.itemIndex() == 1);
        } else if (ticks == 3 && !nestedOpened) {
            nestedOpened = true;
            timer.enabled(false);

            auto nested = laz::Form::createStandalone();
            nested->name("NestedModalForm")
                   .caption("Nested Modal")
                   .setStr("Position", "poDesigned")
                   .bounds(110, 110, 240, 120);
            auto btnOkInner = nested->add<laz::Button>("OK").bounds(20, 20, 90, 28).modalResult(LAZ_MR_OK);
            int nestedTicks = 0;
            auto nt = laz::Timer::create(nested->raw(), 40, false);
            struct NestedGuard {
                laz::Timer &t;
                ~NestedGuard() { t.enabled(false); }
            } nGuard{nt};
            nt.onTimer([&]() {
                ++nestedTicks;
                if (nestedTicks >= 20) {
                    nestedFallback = true;
                    nt.enabled(false);
                    btnOkInner.click();
                } else if (nestedTicks >= 2) {
                    nt.enabled(false);
                    btnOkInner.click();
                }
            });
            nt.enabled(true);
            nestedResult = nested->showModal();
            nt.enabled(false);
            // nGuard disables nt cleanly BEFORE nested destroys nt at block exit.

            btnCancelOuter.click();
        } else if (ticks >= 40) {
            fallbackClosed = true;
            timer.enabled(false);
            btnCancelOuter.click();
        }
    });

    timer.enabled(true);
    int32_t outerMr = outer->showModal();
    timer.enabled(false);
    lab::LabDriver::yield(3, 5);

    ctx.noteMetric("dropSupported=" + std::to_string(dropSupported ? 1 : 0) +
                   " drop=" + std::to_string(dropToggled ? 1 : 0) +
                   " nestedMr=" + std::to_string(nestedResult) +
                   " outerMr=" + std::to_string(outerMr) +
                   " ticks=" + std::to_string(ticks));

    LAB_CHECK(ctx, !fallbackClosed, "modal/hint/combo loop hit safety timeout (possible relayout hang)");
    LAB_CHECK(ctx, !nestedFallback, "nested modal hit safety timeout");
    LAB_CHECK(ctx, comboIntact, "ComboBox items/index altered during modal/hint cycle");
    LAB_CHECK(ctx, nestedOpened && nestedResult == LAZ_MR_OK,
              "nested modal expected mrOK (1), got " + std::to_string(nestedResult));
    LAB_CHECK(ctx, outerMr == LAZ_MR_CANCEL,
              "outer modal expected mrCancel (2), got " + std::to_string(outerMr));
    // Clear forensics while outer is still alive; timerGuard disables timer before outer destroys it.
    ctx.clearForensics();
}
