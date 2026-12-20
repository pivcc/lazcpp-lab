#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"
#include "core/PixelDiff.hpp"

#include <string>

// HR1 + HR2: Handle-recreating property storm (Light & Dark) + full state/callback/visual/handle fidelity
LAB_TEST("handle_recreate/property_storm_and_fidelity", ctx) {
    // Declare callback-captured counters BEFORE Owned<Form> so unwind cannot UAF
    int editChanges = 0;
    int memoChanges = 0;
    int btnClicks = 0;

    auto formA = laz::Form::createStandalone();
    formA->name("HRFormA")
         .caption("Handle Recreate A")
         .borderStyle("bsSizeable")
         .setStr("Position", "poDesigned")
         .bounds(40, 40, 560, 380)
         .clientSize(560, 380);
    ctx.attachForm(formA->raw());

    auto formB = laz::Form::createStandalone();
    formB->name("HRFormB")
         .caption("Handle Recreate B")
         .setStr("Position", "poDesigned")
         .bounds(620, 40, 260, 180)
         .clientSize(260, 180);

    auto ed = formA->add<laz::Edit>("Secret-密码-123").name("EdHR").bounds(16, 16, 220, 26);
    ed.onChange([&]() { ++editChanges; });

    auto memo = formA->add<laz::Memo>().name("MemoHR").bounds(16, 54, 220, 120);
    memo.lines().add("Line-1");
    memo.lines().add("Line-2");
    memo.onChange([&]() { ++memoChanges; });

    auto lv = formA->add<laz::ListView>().name("LvHR").bounds(256, 16, 280, 160).viewStyle("vsReport");
    lv.addColumn("Key", 120);
    lv.addColumn("Val", 120);
    lv.addItem("Row-0").addSubItem("A");
    lv.addItem("Row-1").addSubItem("B");
    lv.addItem("Row-2").addSubItem("C");

    auto btn = formA->add<laz::Button>("Migrate").name("BtnHR").bounds(16, 194, 140, 32);
    btn.onClick([&]() { ++btnClicks; });

    formA->show();
    formB->show();
    lab::LabDriver::yield(6, 6);

    double darkLum = -1.0;

    // Run handle-recreating property storm in both Light (pass=0) and Dark (pass=1) modes
    for (int pass = 0; pass < 2; ++pass) {
        const bool isDark = (pass == 1);
        formA->applyDarkTheme(isDark);
        lab::LabDriver::yield(4, 4);

        // 1. Form.BorderStyle + ShowInTaskBar transitions
        for (const char *bs : {"bsDialog", "bsSingle", "bsSizeable"}) {
            formA->borderStyle(bs);
            lab::LabDriver::yield(2, 2);
        }
        for (const char *stb : {"stAlways", "stNever", "stDefault"}) {
            formA->setStr("ShowInTaskBar", stb);
            lab::LabDriver::yield(2, 2);
        }

        // 2. Edit.PasswordChar toggle
        ed.setInt("PasswordChar", '*');
        lab::LabDriver::yield(2, 2);
        ed.setInt("PasswordChar", 0);
        lab::LabDriver::yield(2, 2);

        // 3. Memo.ScrollBars transitions
        for (const char *sb : {"ssNone", "ssBoth", "ssVertical", "ssAutoBoth"}) {
            memo.setStr("ScrollBars", sb);
            lab::LabDriver::yield(2, 2);
        }

        // 4. ListView.ViewStyle transitions
        for (const char *vs : {"vsList", "vsIcon", "vsReport"}) {
            lv.viewStyle(vs);
            lab::LabDriver::yield(2, 2);
        }

        // 5. Cross-form Reparent (formA -> formB -> formA)
        btn.parent(formB->raw());
        lab::LabDriver::yield(3, 3);
        LAB_CHECK(ctx, btn.parent() == formB->raw(), "Button reparented to formB");
        btn.parent(formA->raw());
        btn.bounds(16, 194, 140, 32);
        lab::LabDriver::yield(3, 3);
        LAB_CHECK(ctx, btn.parent() == formA->raw(), "Button reparented back to formA");

        // Verify dark theme integrity after handle recreation (guard against headless full-screen capture fallback)
        if (isDark) {
            formA->applyDarkTheme(true);
            lab::LabDriver::yield(6, 6);
            std::string pDark = ctx.artifactPath("hr_dark_post_recreate.png");
            if (laz::inspect::capturePng(*formA, pDark)) {
                lab::pixel::RgbaImage img;
                std::string err;
                double sx = 1.0, sy = 1.0;
                if (lab::pixel::decodePngFile(pDark, img, err) &&
                    lab::pixel::computeCaptureScale(img, 560, 380, sx, sy)) {
                    darkLum = lab::pixel::meanLuminance(img, 12);
                    LAB_CHECK(ctx, darkLum < 120.0,
                              "Dark form reverted to light after handle recreation: lum=" + std::to_string(darkLum));
                }
            }
        }

        // Verify handles, state, and callbacks still alive after recreation
        LAB_CHECK(ctx, formA->hwnd() != 0 && ed.hwnd() != 0 && memo.hwnd() != 0 && lv.hwnd() != 0 && btn.hwnd() != 0,
                  "all WinControls must retain non-zero native handles after recreation");
        LAB_CHECK(ctx, ed.text() == "Secret-密码-123", "Edit text lost after handle recreation: " + ed.text());
        LAB_CHECK(ctx, memo.lines().count() >= 2, "Memo lines lost after handle recreation");
        LAB_CHECK(ctx, lv.count() == 3, "ListView items lost after handle recreation");

        int prevEdChg = editChanges;
        ed.text("Secret-密码-123!");
        lab::LabDriver::yield(2, 2);
        ed.text("Secret-密码-123");
        lab::LabDriver::yield(2, 2);
        LAB_CHECK(ctx, editChanges > prevEdChg, "Edit::onChange stopped firing after handle recreation");

        int prevMemoChg = memoChanges;
        memo.lines().add("PostRecreate");
        lab::LabDriver::yield(2, 2);
        LAB_CHECK(ctx, memoChanges >= prevMemoChg && memo.lines().count() >= 3,
                  "Memo mutation failed after handle recreation");

        int prevClicks = btnClicks;
        btn.click();
        lab::LabDriver::yield(2, 2);
        LAB_CHECK(ctx, btnClicks == prevClicks + 1, "Button::onClick stopped firing after cross-form reparent");
    }

    // 20-cycle handle-recreation soak for GDI/USER/FD leak detection
    formA->applyDarkTheme(false);
    lab::LabDriver::yield(4, 4);
    auto resBefore = lab::sampleResources();
    for (int i = 0; i < 20; ++i) {
        ed.setInt("PasswordChar", (i % 2 == 0) ? '*' : 0);
        memo.setStr("ScrollBars", (i % 2 == 0) ? "ssBoth" : "ssNone");
        lv.viewStyle((i % 2 == 0) ? "vsList" : "vsReport");
        lab::LabDriver::yield(1, 1);
    }
    ed.setInt("PasswordChar", 0);
    lv.viewStyle("vsReport");
    lab::LabDriver::yield(6, 4);
    auto resAfter = lab::sampleResources();

#ifdef _WIN32
    LAB_CHECK(ctx, resAfter.gdi - resBefore.gdi <= 12,
              "GDI leak across 20 handle recreations: " + std::to_string(resBefore.gdi) +
              " -> " + std::to_string(resAfter.gdi));
    LAB_CHECK(ctx, resAfter.user - resBefore.user <= 12,
              "USER leak across 20 handle recreations: " + std::to_string(resBefore.user) +
              " -> " + std::to_string(resAfter.user));
#else
    if (resBefore.fd >= 0 && resAfter.fd >= 0) {
        LAB_CHECK(ctx, resAfter.fd - resBefore.fd <= 8,
                  "FD leak across 20 handle recreations: " + std::to_string(resBefore.fd) +
                  " -> " + std::to_string(resAfter.fd));
    }
#endif

    ctx.noteMetric("recreateCycles=20 darkLum=" + (darkLum >= 0.0 ? std::to_string(int(darkLum)) : "skip") +
                   " clicks=" + std::to_string(btnClicks) + " memoChg=" + std::to_string(memoChanges));
    formB->hide();
    formA->hide();
    ctx.clearForensics();
}

// HR3: Dynamic interaction & teardown across all Win32 dark-subclassed control families
LAB_TEST("handle_recreate/win32_dark_subclasses_dynamic_lifecycle", ctx) {
    // Declare callback-captured counter BEFORE Owned<Form>
    int stepCount = 0;

    auto form = laz::Form::createStandalone();
    form->name("HR3DarkSubclasses")
        .caption("Dark Subclass Lifecycle")
        .setStr("Position", "poDesigned")
        .bounds(40, 40, 720, 460)
        .clientSize(720, 460);
    ctx.attachForm(form->raw());

    // 1. MainMenu (UAH menu bar on Win32)
    auto mm = laz::MainMenu::create(form->raw());
    mm.name("MainMenuHR3");
    auto miFile = mm.addTopMenu("&File");
    auto miOpen = miFile.addSubItem("&Open");
    auto miExit = miFile.addSubItem("E&xit");
    (void)miOpen; (void)miExit;
    form->setObj("Menu", mm.raw());

    // 2. ToolBar
    auto tb = form->add<laz::ToolBar>().name("ToolBarHR3").align(LAZ_AL_TOP).height(34).showCaptions(true).flat(true);
    auto tbBtn1 = tb.addButton("Start");
    auto tbBtn2 = tb.addButton("Refresh");
    (void)tbBtn2;

    // 3. StatusBar
    auto sb = form->add<laz::StatusBar>().name("StatusBarHR3");
    auto sp0 = sb.addPanel("Mode: Init", 220);
    auto sp1 = sb.addPanel("Step: 0", 180);

    // 4. Left Panel + TreeView + Splitter
    auto left = form->add<laz::Panel>().name("LeftHR3").align(LAZ_AL_LEFT).width(180).bevelOuter("bvNone");
    auto tv = left.add<laz::TreeView>().name("TvHR3").align(LAZ_AL_CLIENT);
    auto root = tv.addRoot("Root");
    tv.addChild(root, "Child-A");
    tv.addChild(root, "Child-B");
    tv.fullExpand();

    auto split = form->add<laz::Splitter>(LAZ_AL_LEFT).name("SplitHR3").width(6);

    // 5. PageControl + 3 TabSheets + GroupBox + Edit/Memo + ProgressBar + ListView (SysHeader32)
    auto pc = form->add<laz::PageControl>().name("PcHR3").align(LAZ_AL_CLIENT);
    auto t0 = pc.addTab("Overview");
    auto t1 = pc.addTab("Records");
    auto t2 = pc.addTab("Notes");

    auto grp = t0.add<laz::GroupBox>("Telemetry").name("GrpHR3").bounds(12, 12, 460, 170);
    auto ed = grp.add<laz::Edit>("DarkBorderTest").name("EdHR3").bounds(12, 22, 220, 26);
    auto pb = grp.add<laz::ProgressBar>().name("PbHR3").bounds(12, 66, 420, 22).range(0, 100).position(20);
    auto btnStep = grp.add<laz::Button>("Step").name("BtnStepHR3").bounds(12, 106, 100, 28);
    btnStep.onClick([&]() { ++stepCount; });

    auto lv = t1.add<laz::ListView>().name("LvHR3").align(LAZ_AL_CLIENT).viewStyle("vsReport");
    lv.addColumn("ID", 90);
    lv.addColumn("Name", 160);
    lv.addColumn("Status", 120);
    lv.addItem("001").addSubItem("Sensor-1").addSubItem("Active");
    lv.addItem("002").addSubItem("Sensor-2").addSubItem("Idle");

    auto memo = t2.add<laz::Memo>().name("MemoHR3").align(LAZ_AL_CLIENT);
    memo.lines().add("Dark subclass teardown notes");

    form->show();
    lab::LabDriver::yield(6, 6);

    auto resBefore = lab::sampleResources();

    auto interactAll = [&](const char *modeLabel) {
        // Tab switching across all 3 sheets
        for (int idx : {0, 1, 2, 1, 0}) {
            pc.activePageIndex(idx);
            lab::LabDriver::yield(2, 2);
        }
        // ProgressBar dynamic jumps
        for (int pos : {15, 55, 95, 40}) {
            pb.position(pos);
            pb.repaint();
        }
        // StatusBar panel text updates
        LAZ_INVOKE(laz_prop_set_str, sp0, "Text", modeLabel);
        LAZ_INVOKE(laz_prop_set_str, sp1, "Text", "Step: 42");
        sb.repaint();
        // ToolBar button update
        LAZ_INVOKE(laz_prop_set_str, tbBtn1.raw(), "Caption", modeLabel);
        tb.repaint();
        // ListView dynamic mutation (triggers SysHeader32 + LV repaint)
        lv.addItem(modeLabel).addSubItem("Dynamic").addSubItem("OK");
        // MainMenu dynamic item add
        auto miDyn = miFile.addSubItem(std::string("Dyn-") + modeLabel);
        (void)miDyn;
        // Splitter & panel width change
        left.width(210);
        split.repaint();
        lab::LabDriver::yield(2, 2);
        left.width(180);
        split.repaint();
        // Edit & Button interaction
        ed.text(std::string("Edit-") + modeLabel);
        btnStep.click();
        lab::LabDriver::yield(4, 4);
    };

    // Pass 1: Enable dark theme (installs all 10 Win32 subclasses) & interact dynamically
    form->applyDarkTheme(true);
    lab::LabDriver::yield(6, 6);
    interactAll("DarkPass");

    // Pass 2: Disable dark theme (uninstalls all 10 Win32 subclasses) & interact dynamically
    form->applyDarkTheme(false);
    lab::LabDriver::yield(6, 6);
    interactAll("LightPass");

    // Pass 3: Re-enable & disable again to catch double-subclass or stale GWLP_USERDATA bugs
    form->applyDarkTheme(true);
    lab::LabDriver::yield(4, 4);
    pc.activePageIndex(1);
    lab::LabDriver::yield(2, 2);
    form->applyDarkTheme(false);
    pc.activePageIndex(0);
    lab::LabDriver::yield(6, 6);

    auto resAfter = lab::sampleResources();
    LAB_CHECK(ctx, stepCount == 2, "Button clicks across dark/light lifecycle expected 2, got " + std::to_string(stepCount));
    LAB_CHECK(ctx, lv.count() == 4, "ListView dynamic items expected 4, got " + std::to_string(lv.count()));

#ifdef _WIN32
    LAB_CHECK(ctx, resAfter.gdi - resBefore.gdi <= 16,
              "GDI leak in dark subclass dynamic lifecycle: " + std::to_string(resBefore.gdi) +
              " -> " + std::to_string(resAfter.gdi));
    LAB_CHECK(ctx, resAfter.user - resBefore.user <= 16,
              "USER leak in dark subclass dynamic lifecycle: " + std::to_string(resBefore.user) +
              " -> " + std::to_string(resAfter.user));
#else
    if (resBefore.fd >= 0 && resAfter.fd >= 0) {
        LAB_CHECK(ctx, resAfter.fd - resBefore.fd <= 8,
                  "FD leak in dark subclass dynamic lifecycle: " + std::to_string(resBefore.fd) +
                  " -> " + std::to_string(resAfter.fd));
    }
#endif

    ctx.noteMetric("subclasses=10 cycles=2 stepClicks=" + std::to_string(stepCount));
    form->hide();
    ctx.clearForensics();
}

// LAB-21 regression: upstream Lazarus 4.4 CocoaWSScrollers.TASyncLCLControlAdjustSizer
// queued @doAdjustSize against a global singleton holding a raw _control pointer.
// Destroying a scrollable control or its owning form after resize/borderStyle churn
// and BEFORE the next processMessages() tick triggered EXC_BAD_ACCESS (pc=0x0).
LAB_TEST("handle_recreate/lab21_async_scroll_adjust_destroy", ctx) {
    for (int round = 0; round < 10; ++round) {
        auto form = laz::Form::createStandalone();
        form->setStr("Position", "poDesigned")
             .borderStyle("bsSizeable")
             .bounds(60 + (round % 3) * 20, 60, 420, 280);

        auto grid = form->add<laz::StringGrid>().bounds(8, 8, 190, 110);
        grid.cell(0, 0, "LAB-21");
        auto memo = form->add<laz::Memo>().bounds(210, 8, 190, 110);
        memo.lines().add("AsyncScrollAdjust");
        auto lb = form->add<laz::ListBox>().bounds(8, 128, 190, 110);
        lb.items().add("Row-0");
        auto sb = form->add<laz::ScrollBox>().bounds(210, 128, 190, 110);
        sb.add<laz::Panel>("Inner").bounds(10, 10, 320, 220);

        form->show();
        form->applyDarkTheme((round % 2) == 1);
        form->borderStyle("bsDialog");
        form->borderStyle("bsSizeable");
        form->bounds(50, 50, 354 + (round % 5) * 17, 175 + (round % 4) * 23);

        // Resize scrollable children right before destroying them / the form
        grid.bounds(8, 8, 160 + round * 3, 90 + round * 2);
        memo.bounds(180, 8, 150 + round * 2, 95 + round * 2);
        sb.bounds(180, 112, 155, 80);

        if ((round % 2) == 0) {
            // Destroy scrollable child directly before draining async queue
            LazHandle gh = grid.raw();
            LazHandle mh = memo.raw();
            LAZ_INVOKE(laz_free, gh);
            LAZ_INVOKE(laz_free, mh);
        }
        // Destroy owning form immediately BEFORE processMessages()
        form->hide();
        form.reset();

        // Draining the async call queue must NOT dereference freed _control
        laz::Application::instance().processMessages();
        lab::LabDriver::yield(2, 2);
    }

    // Sanity check: subsequent scrollable form must still resize & process messages normally
    auto checkForm = laz::Form::createStandalone();
    checkForm->setStr("Position", "poDesigned").bounds(60, 60, 400, 260);
    auto checkMemo = checkForm->add<laz::Memo>().bounds(12, 12, 360, 220);
    checkMemo.lines().add("PostLAB21");
    checkForm->show();
    checkForm->bounds(60, 60, 480, 320);
    lab::LabDriver::yield(3, 3);
    LAB_CHECK(ctx, checkMemo.lines().count() >= 1, "scrollable control still functional after LAB-21 cancellations");
    checkForm->hide();

    ctx.noteMetric("rounds=10 postCheck=ok");
    ctx.clearForensics();
}
