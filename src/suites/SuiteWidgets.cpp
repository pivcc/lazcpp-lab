#include "core/LabHarness.hpp"
#include "core/EventSpy.hpp"
#include "core/LabDriver.hpp"
#include "lazcpp_widgets.hpp"

#include <cmath>
#include <string>
#include <vector>

LAB_TEST("widgets/menus_toolbar_statusbar", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("MenusForm").setStr("Position", "poDesigned").bounds(40, 40, 560, 320);

    auto mm = laz::MainMenu::create(form->raw());
    form->menu(mm.raw());
    auto mFile = mm.addTopMenu("&File");
    int saveHits = 0;
    auto miSave = mFile.addSubItem("&Save", [&]() { ++saveHits; }).shortCut("Ctrl+S");
    auto miSub  = mFile.addSubItem("&Export");
    auto miCsv  = miSub.addSubItem("CSV...");
    LAB_CHECK(ctx, miSave.caption() == "&Save" && miCsv.caption() == "CSV...", "nested MainMenu captions");
    miSave.caption("&Save As");
    LAB_CHECK(ctx, miSave.caption() == "&Save As", "MenuItem caption update");

    auto tb = form->add<laz::ToolBar>().align(LAZ_AL_TOP).height(34).showCaptions(true).flat(true);
    auto tbRun = tb.addButton("Run");
    tb.addSeparator();
    auto tbStop = tb.addButton("Stop");
    LAB_CHECK(ctx, tbRun.caption() == "Run" && tbStop.caption() == "Stop", "ToolBar buttons");

    auto sb = form->add<laz::StatusBar>();
    LazHandle p0 = sb.addPanel("Idle", 160);
    LazHandle p1 = sb.addPanel("0 Hz", 120);
    sb.setPanelText(p0, "Connected").setPanelWidth(p0, 200);
    sb.setPanelText(p1, "1000 Hz");
    LAB_CHECK(ctx, sb.panelText(p0) == "Connected" && sb.panelText(p1) == "1000 Hz", "StatusBar panel updates");

    form->show();
    lab::LabDriver::yield(4, 3);
    form->hide();
    (void)saveHits;
}

LAB_TEST("widgets/data_views_and_virtual_listview", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("DataViewsForm").setStr("Position", "poDesigned").bounds(40, 40, 720, 480);

    // 1. TreeView 3-level hierarchy
    auto tv = form->add<laz::TreeView>().bounds(12, 12, 220, 200);
    auto r0 = tv.addRoot("Cluster");
    auto n1 = tv.addChild(r0, "Node-A");
    auto n2 = tv.addChild(n1, "Sensor-01");
    n2.text("Sensor-01-Calibrated");
    tv.fullExpand();
    LAB_CHECK(ctx, tv.count() == 3 && n2.text() == "Sensor-01-Calibrated", "TreeView 3-level hierarchy");
    n2.remove();
    LAB_CHECK(ctx, tv.count() == 2, "TreeNode::remove decremented count");

    // 2. ListView normal + column rename + OwnerData virtual switch
    auto lv = form->add<laz::ListView>().bounds(244, 12, 460, 200).viewStyle("vsReport").rowSelect(true).gridLines(true);
    LazHandle c0 = lv.addColumn("ColA", 140);
    LazHandle c1 = lv.addColumn("ColB", 180);
    lv.setColumnCaption(c0, "Timestamp").setColumnWidth(c0, 160);
    lv.setColumnCaption(c1, "Payload");
    LAB_CHECK(ctx, lv.columnCaption(c0) == "Timestamp" && lv.columnCaption(c1) == "Payload",
              "ListView column caption roundtrip");
    lv.addItem("00:01", {"OK"});
    lv.addItem("00:02", {"WARN"});
    LAB_CHECK(ctx, lv.count() == 2, "ListView normal items count == 2");
    lv.clear();

    int dataHits = 0;
    lv.ownerData(true);
    lv.onData([&](laz::ListItem it, int32_t idx) {
        ++dataHits;
        it.caption("Row-" + std::to_string(idx));
    });
    lv.itemCount(10000);

    // 3. StringGrid with onSelectCell interception + onDrawCell
    auto sg = form->add<laz::StringGrid>(4, 6).bounds(12, 224, 340, 220);
    sg.cell(0, 0, "Tag").cell(1, 0, "Value").cell(0, 1, "T1").cell(1, 1, "42.5");
    int drawHits = 0;
    sg.onDrawCell([&](laz::Canvas, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t) {
        ++drawHits;
    });
    sg.onSelectCell([](int32_t col, int32_t, bool &canSelect) {
        if (col == 3) canSelect = false;
    });

    // 4. ValueListEditor
    auto vle = form->add<laz::ValueListEditor>().bounds(364, 224, 340, 220);
    vle.setValue("Baud", "115200").setValue("Parity", "None");
    LAB_CHECK(ctx, vle.value("Baud") == "115200" && vle.value("Parity") == "None", "ValueListEditor roundtrip");

    form->show();
    lab::LabDriver::yield(8, 4);
    form->hide();

    LAB_CHECK(ctx, lv.count() == 10000, "virtual ListView count == 10000");
    ctx.noteMetric("lvDataHits=" + std::to_string(dataHits) + " gridDrawHits=" + std::to_string(drawHits));
}

LAB_TEST("widgets/extreme_resize_and_layout_audit", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("ResizeLabForm").caption("Adaptive Layout Audit")
        .setStr("Position", "poDesigned").bounds(40, 40, 960, 580);
    ctx.attachForm(form->raw());

    auto topBar = form->add<laz::Panel>().name("TopBar").caption("").align(LAZ_AL_TOP).height(40).bevelOuter("bvNone");
    topBar.add<laz::Button>("Start").name("BtnStart").bounds(8, 6, 90, 28);
    topBar.add<laz::Button>("Stop").name("BtnStop").bounds(106, 6, 90, 28);
    topBar.add<laz::ComboBox>().name("CbRate").bounds(206, 7, 130, 25).style("csDropDownList").addItem("100 Hz").addItem("1 kHz").itemIndex(0);
    topBar.add<laz::CheckBox>("Auto").name("ChkAuto").bounds(348, 9, 90, 22).checked(true);

    auto sb = form->add<laz::StatusBar>().name("Status");
    sb.addPanel("Ready", 180);
    sb.addPanel("Adaptive", 160);

    auto leftPane = form->add<laz::Panel>().name("LeftPane").align(LAZ_AL_LEFT).width(220).bevelOuter("bvNone");
    auto tv = leftPane.add<laz::TreeView>().name("Tree").align(LAZ_AL_CLIENT);
    tv.addRoot("Devices");
    tv.fullExpand();

    form->add<laz::Splitter>(LAZ_AL_LEFT).name("MainSplit").width(5);

    auto center = form->add<laz::Panel>().name("Center").align(LAZ_AL_CLIENT).bevelOuter("bvNone");
    auto pages = center.add<laz::PageControl>().name("Pages").align(LAZ_AL_CLIENT);
    auto tab0 = pages.addTab("Controls");
    auto tab1 = pages.addTab("Canvas");

    auto scb = tab0.add<laz::ScrollBox>().name("Scroller").align(LAZ_AL_CLIENT);
    laz::FormLayout fl(scb, 16, 16, 110, 220, 26, 12);
    fl.addRow<laz::Edit>("Endpoint:", "127.0.0.1");
    fl.addRow<laz::SpinEdit>("Interval:", 50).range(1, 5000);
    fl.addRow<laz::FloatSpinEdit>("Scale:", 1.25).range(0.1, 100.0).increment(0.25);
    fl.addRow<laz::DateTimePicker>("Date:").kind("dtkDate").unixTime(1735689600LL);
    fl.addRow<laz::TrackBar>("Trim:").range(0, 100).position(60);
    fl.addRow<laz::ProgressBar>("Load:").range(0, 100).position(75);
    scb.add<laz::widgets::ColorBox>().name("ColBox").bounds(16, fl.y() + 8, 220, 26).selected(0x004C9A);
    scb.add<laz::widgets::DividerBevel>().name("Div").caption("Extended").bounds(16, fl.y() + 44, 340, 24);

    auto paint = tab1.add<laz::PaintBox>().name("PlotBox").align(LAZ_AL_CLIENT);
    paint.onPaint([&]() {
        auto cv = paint.canvas();
        cv.brush(0x001E2026).rectangle(0, 0, 400, 300);
        cv.pen(0x00FF9A4C).moveTo(10, 150).lineTo(390, 50);
    });

    form->show();
    const std::pair<int32_t, int32_t> sizes[] = {
        {480, 340}, {1280, 800}, {1600, 900}, {960, 580}
    };
    for (auto [w, h] : sizes) {
        form->clientSize(w, h);
        lab::LabDriver::yield(4, 3);
    }

    auto rep = laz::inspect::checkLayout(*form);
    LAB_CHECK(ctx, rep.ok(), "layout audit failed after extreme resize sweep:\n" + rep.toText());

    if (!ctx.config().artifactsDir.empty()) {
        laz::inspect::capturePng(*form, ctx.artifactPath("widgets_layout.png"));
    }
    form->hide();
    ctx.noteMetric("nodes=" + std::to_string(rep.nodes.size()) + " issues=" + std::to_string(rep.issues.size()));
    ctx.clearForensics();
}

LAB_TEST("widgets/timer_and_clipboard", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("TimerClipForm").setStr("Position", "poDesigned").bounds(40, 40, 320, 140);

    int ticks = 0;
    auto timer = laz::Timer::create(form->raw(), 15, false);
    timer.onTimer([&]() {
        ++ticks;
        if (ticks == 2) timer.interval(10);
        if (ticks >= 4) timer.enabled(false);
    });
    timer.enabled(true);
    bool reached = lab::LabDriver::waitUntil([&]() { return ticks >= 4 && !timer.enabled(); }, 2000, 5);
    LAB_CHECK(ctx, reached, "Timer did not reach 4 ticks + self-disable (ticks=" + std::to_string(ticks) + ")");

    form->show();
    lab::LabDriver::yield(4, 2);
    // Clipboard roundtrip (UTF-8 multi-script); graceful XFAIL if headless Xvfb has no clipboard owner support
    const std::string clipVal = "lazcpp-lab \xE4\xB8\xAD\xE6\x96\x87 \xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82 12345";
    LAZ_INVOKE(laz_clipboard_set_text, clipVal.c_str());
    lab::LabDriver::yield(4, 3);
    std::string got = laz::detail::copyStr(LAZ_INVOKE(laz_clipboard_get_text));
    form->hide();
    if (got != clipVal) {
#ifndef _WIN32
        ctx.xfail("Clipboard unavailable or stripped in headless environment (got len=" + std::to_string(got.size()) + ")");
#else
        LAB_CHECK(ctx, got == clipVal,
                  "Windows clipboard UTF-8 mismatch (expected len=" + std::to_string(clipVal.size()) +
                  ", got len=" + std::to_string(got.size()) + ", got='" + got + "')");
#endif
    }
    ctx.noteMetric("timerTicks=" + std::to_string(ticks));
}
