#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"
#include "core/AbiCoverage.hpp"
#include "core/PixelDiff.hpp"

// Consume lightweight split headers added in lazcpp v1.2.0
#include "lazcpp/widgets/grids.hpp"
#include "lazcpp/widgets/shell.hpp"
#include "lazcpp/widgets/std_ext.hpp"
#include "lazcpp/widgets/storage.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

bool sdkHasClass(const std::string &className) {
    static const std::string rtti = laz::detail::copyStr(LAZ_INVOKE(laz_export_rtti_json));
    return rtti.find("\"" + className + "\"") != std::string::npos;
}

} // namespace

// FP1: SynEdit code editor + syntax highlighters (adaptive: full vs lcl-all SDK)
LAB_TEST("feature_packs/synedit_adaptive", ctx) {
    lab::TempDirGuard tmpDir("lazcpp_lab_syn_测试");

    auto form = laz::Form::createStandalone();
    form->name("FP1SynEdit").caption("FP1 SynEdit").bounds(60, 60, 560, 360);
    ctx.attachForm(form->raw());

    if (!sdkHasClass("TSynEdit")) {
        LazHandle h = LAZ_INVOKE(laz_create_control, "TSynEdit", form->raw(), form->raw());
        LAB_CHECK(ctx, h == nullptr && ctx.runtime().lastErrorCode() == LAZ_ERR_NOT_FOUND,
                  "expected LAZ_ERR_NOT_FOUND for TSynEdit in lcl-all SDK");
        ctx.clearForensics();
        ctx.xfail("requires -Preset full SDK (TSynEdit not registered; verified LAZ_ERR_NOT_FOUND)");
    }

    LazHandle synH = LAZ_INVOKE(laz_create_control, "TSynEdit", form->raw(), form->raw());
    LAB_CHECK(ctx, synH != nullptr, "TSynEdit creation failed");
    LAZ_INVOKE(laz_prop_set_str, synH, "Name", "CodeEd");
    LAZ_INVOKE(laz_prop_set_int, synH, "Align", LAZ_AL_CLIENT);

    LazHandle hlCpp = LAZ_INVOKE(laz_create, "TSynCppSyn", form->raw());
    LazHandle hlPy  = LAZ_INVOKE(laz_create, "TSynPythonSyn", form->raw());
    LazHandle hlPas = LAZ_INVOKE(laz_create, "TSynPasSyn", form->raw());
    LazHandle hlSql = LAZ_INVOKE(laz_create, "TSynSQLSyn", form->raw());
    LAB_CHECK(ctx, hlCpp && hlPy && hlPas && hlSql, "SynEdit highlighters creation failed");

    auto srcFile = tmpDir.child("代码_sample.cpp");
    auto outFile = tmpDir.child("保存_out.cpp");
    {
        std::ofstream sf(srcFile, std::ios::binary | std::ios::trunc);
        sf << "// 中文注释\n#include <iostream>\nint main() { return 0; }\n";
    }

    form->show();
    lab::LabDriver::yield(4, 4);

    for (LazHandle hl : {hlCpp, hlPy, hlPas, hlSql, hlCpp}) {
        LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_obj, synH, "Highlighter", hl) == LAZ_OK, "set SynEdit.Highlighter");
        lab::LabDriver::yield(1, 1);
    }

    std::string srcStr = lab::toUtf8(srcFile);
    std::string outStr = lab::toUtf8(outFile);
    LazVal argLoad = laz::detail::makeArgStr(srcStr.c_str());
    LazVal argLine = laz::detail::makeArgInt(3);
    LazVal argSave = laz::detail::makeArgStr(outStr.c_str());
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, synH, "LoadFromFile", &argLoad, 1, nullptr) == LAZ_OK, "SynEdit.LoadFromFile");
    LAB_COVER_METHOD("SynEdit.LoadFromFile");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, synH, "GotoLine", &argLine, 1, nullptr) == LAZ_OK, "SynEdit.GotoLine");
    LAB_COVER_METHOD("SynEdit.GotoLine");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, synH, "SaveToFile", &argSave, 1, nullptr) == LAZ_OK, "SynEdit.SaveToFile");
    LAB_COVER_METHOD("SynEdit.SaveToFile");
    LAB_CHECK(ctx, std::filesystem::exists(outFile) && std::filesystem::file_size(outFile) > 20,
              "SynEdit::saveToFile failed on CJK path");

    form->applyDarkTheme(true);
    lab::LabDriver::yield(3, 3);
    form->applyDarkTheme(false);
    lab::LabDriver::yield(3, 3);

    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, synH, "ClearAll", nullptr, 0, nullptr) == LAZ_OK, "SynEdit.ClearAll");
    LAB_COVER_METHOD("SynEdit.ClearAll");
    ctx.noteMetric("preset=full highlighters=4 fileIO=ok");
    form->hide();
    ctx.clearForensics();
}

// FP2: TAChart scientific charting + 4 series types (adaptive: full vs lcl-all SDK)
LAB_TEST("feature_packs/tachart_adaptive", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("FP2Chart").caption("FP2 TAChart").bounds(60, 60, 560, 360);
    ctx.attachForm(form->raw());

    if (!sdkHasClass("TChart")) {
        LazHandle h = LAZ_INVOKE(laz_create_control, "TChart", form->raw(), form->raw());
        LAB_CHECK(ctx, h == nullptr && ctx.runtime().lastErrorCode() == LAZ_ERR_NOT_FOUND,
                  "expected LAZ_ERR_NOT_FOUND for TChart in lcl-all SDK");
        ctx.clearForensics();
        ctx.xfail("requires -Preset full SDK (TChart not registered; verified LAZ_ERR_NOT_FOUND)");
    }

    LazHandle chartH = LAZ_INVOKE(laz_create_control, "TChart", form->raw(), form->raw());
    LAB_CHECK(ctx, chartH != nullptr, "TChart creation failed");
    LAZ_INVOKE(laz_prop_set_str, chartH, "Name", "SciChart");
    LAZ_INVOKE(laz_prop_set_int, chartH, "Align", LAZ_AL_CLIENT);

    LazHandle sLine = LAZ_INVOKE(laz_create, "TLineSeries", form->raw());
    LazHandle sBar  = LAZ_INVOKE(laz_create, "TBarSeries", form->raw());
    LazHandle sArea = LAZ_INVOKE(laz_create, "TAreaSeries", form->raw());
    LazHandle sPie  = LAZ_INVOKE(laz_create, "TPieSeries", form->raw());
    LAB_CHECK(ctx, sLine && sBar && sArea && sPie, "TAChart series creation failed");

    for (LazHandle s : {sLine, sBar, sArea, sPie}) {
        LazVal argObj = laz::detail::makeArgObj(s);
        LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, chartH, "AddSeries", &argObj, 1, nullptr) == LAZ_OK, "Chart.AddSeries");
    }
    LAB_COVER_METHOD("Chart.AddSeries");
    auto addPt = [&](LazHandle s, double x, double y, const std::string &lbl) {
        LazVal a[3] = {laz::detail::makeArgFloat(x), laz::detail::makeArgFloat(y), laz::detail::makeArgStr(lbl.c_str())};
        LazVal ret{};
        LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, s, "AddXY", a, 3, &ret) == LAZ_OK, "Series.AddXY");
        LAB_COVER_METHOD("ChartSeries.AddXY");
    };
    auto seriesCount = [&](LazHandle s) -> int64_t {
        LazVal ret{};
        LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, s, "Count", nullptr, 0, &ret) == LAZ_OK, "Series.Count");
        LAB_COVER_METHOD("ChartSeries.Count");
        return ret.v.i;
    };
    for (int i = 0; i < 20; ++i) {
        addPt(sLine, static_cast<double>(i), static_cast<double>(i * i) * 0.1, "P" + std::to_string(i));
        addPt(sBar,  static_cast<double>(i), static_cast<double>(i % 7) + 1.0, "");
        addPt(sArea, static_cast<double>(i), static_cast<double>(i) * 0.5, "");
    }
    LAB_CHECK(ctx, seriesCount(sLine) == 20 && seriesCount(sBar) == 20 && seriesCount(sArea) == 20, "TAChart series count mismatch");
    addPt(sPie, 1.0, 40.0, "A");
    addPt(sPie, 2.0, 60.0, "B");
    LAB_CHECK(ctx, seriesCount(sPie) == 2, "PieSeries count mismatch");

    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, chartH, "ZoomFull", nullptr, 0, nullptr) == LAZ_OK, "Chart.ZoomFull");
    LAB_COVER_METHOD("Chart.ZoomFull");
    form->show();
    lab::LabDriver::yield(6, 6);

    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, sLine, "Clear", nullptr, 0, nullptr) == LAZ_OK, "LineSeries.Clear");
    LAB_COVER_METHOD("ChartSeries.Clear");
    LAB_CHECK(ctx, seriesCount(sLine) == 0, "LineSeries::clear failed");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, chartH, "ClearSeries", nullptr, 0, nullptr) == LAZ_OK, "Chart.ClearSeries");
    LAB_COVER_METHOD("Chart.ClearSeries");
    ctx.noteMetric("preset=full series=4 pts=62");
    form->hide();
    ctx.clearForensics();
}

// FP3: ShellCtrls (ShellTreeView, ShellListView, FileListBox) & PropStorage (Ini/XML/JSON)
LAB_TEST("feature_packs/shell_and_prop_storage", ctx) {
    // Declare TempDirGuard BEFORE Owned<Form> so Shell/PropStorage controls release directory locks first!
    lab::TempDirGuard tmpDir("lazcpp_lab_fp3_目录");
    {
        std::error_code ec;
        std::filesystem::create_directories(tmpDir.child("子目录_sub"), ec);
        std::ofstream f1(tmpDir.child("数据_alpha.txt"), std::ios::trunc);
        f1 << "hello";
        std::ofstream f2(tmpDir.child("beta.csv"), std::ios::trunc);
        f2 << "a,b\n1,2\n";
    }

    auto form = laz::Form::createStandalone();
    form->name("FP3ShellForm").caption("FP3 Shell & Storage").bounds(60, 60, 640, 380);
    form->setStr("SessionProperties", "Caption;Width;Height");
    ctx.attachForm(form->raw());

    auto stv = laz::widgets::ShellTreeView::create(form->raw(), form->raw());
    stv.name("ShellTree").bounds(12, 12, 200, 260).root(tmpDir.utf8());

    auto slv = laz::widgets::ShellListView::create(form->raw(), form->raw());
    slv.name("ShellList").bounds(224, 12, 200, 260).root(tmpDir.utf8());

    auto flb = laz::widgets::FileListBox::create(form->raw(), form->raw());
    flb.name("FileList").bounds(436, 12, 180, 260).directory(tmpDir.utf8());

    auto iniPath  = tmpDir.child("prefs.ini");
    auto xmlPath  = tmpDir.child("prefs.xml");
    auto jsonPath = tmpDir.child("prefs.json");

    auto iniPS = laz::widgets::IniPropStorage::create(form->raw());
    iniPS.name("IniPS").iniFileName(lab::toUtf8(iniPath)).iniSection("Main").active(true);

    auto xmlPS = laz::widgets::XMLPropStorage::create(form->raw());
    xmlPS.name("XmlPS").fileName(lab::toUtf8(xmlPath)).rootNodePath("Config").active(true);

    auto jsonPS = laz::widgets::JSONPropStorage::create(form->raw());
    jsonPS.name("JsonPS").jsonFileName(lab::toUtf8(jsonPath)).formatted(true).active(true);

    form->show();
    lab::LabDriver::yield(6, 6);

    // Exercise TShellTreeView::selectedPath() (spec/methods.json GetPathFromSelected)
    std::string selPath = stv.selectedPath();
    LAB_CHECK(ctx, flb.directory().find("lazcpp_lab_fp3") != std::string::npos,
              "FileListBox directory mismatch: " + flb.directory());
    LAB_CHECK(ctx, iniPS.iniSection() == "Main" && xmlPS.rootNodePath() == "Config" && jsonPS.formatted(),
              "PropStorage property readback mismatch");

    // Closing & destroying the form triggers PropStorage Save hooks cleanly
    form->close();
    lab::LabDriver::yield(4, 4);
    form->hide();
    ctx.clearForensics();
    form.reset();

    ctx.noteMetric("shellCtrls=3 propStorages=3 selPathLen=" + std::to_string(selPath.size()));
}

// FP4: Declarative methods.json catalog verification across all non-full classes (28 methods)
LAB_TEST("feature_packs/methods_json_catalog_all", ctx) {
    lab::TempDirGuard shellRoot("lazcpp_lab_fp4_shell_root");

    auto form = laz::Form::createStandalone();
    form->name("FP4MethodsForm").caption("FP4 Methods").bounds(60, 60, 680, 440);
    ctx.attachForm(form->raw());

    // 1. TCustomEdit (5 methods: selectAll, clearSelection, copyToClipboard, pasteFromClipboard, undo)
    auto ed = form->add<laz::Edit>("HelloMethods").bounds(12, 12, 180, 26);
    form->show();
    lab::LabDriver::yield(4, 4);

    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, ed.raw(), "SelectAll", nullptr, 0, nullptr) == LAZ_OK, "Edit.SelectAll");
    LAB_COVER_METHOD("Edit.SelectAll");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, ed.raw(), "CopyToClipboard", nullptr, 0, nullptr) == LAZ_OK, "Edit.CopyToClipboard");
    LAB_COVER_METHOD("Edit.CopyToClipboard");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, ed.raw(), "ClearSelection", nullptr, 0, nullptr) == LAZ_OK, "Edit.ClearSelection");
    LAB_COVER_METHOD("Edit.ClearSelection");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, ed.raw(), "Undo", nullptr, 0, nullptr) == LAZ_OK, "Edit.Undo");
    LAB_COVER_METHOD("Edit.Undo");
    laz::Clipboard::setText("PastedXYZ");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, ed.raw(), "SelectAll", nullptr, 0, nullptr) == LAZ_OK, "Edit.SelectAll 2");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, ed.raw(), "PasteFromClipboard", nullptr, 0, nullptr) == LAZ_OK, "Edit.PasteFromClipboard");
    LAB_COVER_METHOD("Edit.PasteFromClipboard");

    // 2. TMemo (appendLine)
    auto memo = form->add<laz::Memo>().bounds(204, 12, 180, 80);
    LazVal lineArg = laz::detail::makeArgStr("Appended-Line-1");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, memo.raw(), "AppendLine", &lineArg, 1, nullptr) == LAZ_OK, "Memo.AppendLine");
    LAB_COVER_METHOD("Memo.AppendLine");
    LAB_CHECK(ctx, memo.lines().count() >= 1, "Memo.AppendLine added line");

    // 3. TStringGrid (7 methods: autoSizeColumns, autoSizeColumn, sortColRow, insertRowWithValues, deleteRow, saveToCsvFile, loadFromCsvFile)
    auto grid = laz::widgets::StringGrid::create(form->raw(), form->raw());
    grid.bounds(12, 104, 320, 160).setInt("ColCount", 2).setInt("RowCount", 4).setInt("FixedRows", 1).setInt("FixedCols", 0);
    LAZ_INVOKE(laz_grid_set_cell, grid.raw(), 0, 0, "Name");
    LAZ_INVOKE(laz_grid_set_cell, grid.raw(), 1, 0, "Score");
    LAZ_INVOKE(laz_grid_set_cell, grid.raw(), 0, 1, "Zeta");
    LAZ_INVOKE(laz_grid_set_cell, grid.raw(), 1, 1, "10");
    LAZ_INVOKE(laz_grid_set_cell, grid.raw(), 0, 2, "Alpha");
    LAZ_INVOKE(laz_grid_set_cell, grid.raw(), 1, 2, "30");
    LAZ_INVOKE(laz_grid_set_cell, grid.raw(), 0, 3, "Mid");
    LAZ_INVOKE(laz_grid_set_cell, grid.raw(), 1, 3, "20");

    grid.autoSizeColumns(); LAB_COVER_METHOD("StringGrid.AutoSizeColumns");
    grid.autoSizeColumn(0); LAB_COVER_METHOD("StringGrid.AutoSizeColumn");
    grid.sortColRow(true, 0); LAB_COVER_METHOD("StringGrid.SortColRow");
    LAB_CHECK(ctx, laz::detail::copyStr(LAZ_INVOKE(laz_grid_get_cell, grid.raw(), 0, 1)) == "Alpha",
              "StringGrid.sortColRow expected row 1 = Alpha");

    int64_t rowsBefore = grid.getInt("RowCount");
    grid.insertRowWithValues(2); LAB_COVER_METHOD("StringGrid.InsertRow");
    LAB_CHECK(ctx, grid.getInt("RowCount") == rowsBefore + 1, "StringGrid.insertRowWithValues");
    grid.deleteRow(2); LAB_COVER_METHOD("StringGrid.DeleteRow");
    LAB_CHECK(ctx, grid.getInt("RowCount") == rowsBefore, "StringGrid.deleteRow");

    std::string csvPath = ctx.artifactPath("fp4_grid.csv");
    grid.saveToCsvFile(csvPath); LAB_COVER_METHOD("StringGrid.SaveToCSVFile");
    LAB_CHECK(ctx, std::filesystem::exists(csvPath) && std::filesystem::file_size(csvPath) > 10, "StringGrid.saveToCsvFile");
    LAZ_INVOKE(laz_grid_clear, grid.raw());
    grid.loadFromCsvFile(csvPath); LAB_COVER_METHOD("StringGrid.LoadFromCSVFile");
    LAB_CHECK(ctx, laz::detail::copyStr(LAZ_INVOKE(laz_grid_get_cell, grid.raw(), 0, 1)) == "Alpha",
              "StringGrid.loadFromCsvFile roundtrip mismatch");

    // 4. TCheckListBox (3 methods: setItemChecked, isItemChecked, checkAll)
    auto clb = laz::widgets::CheckListBox::create(form->raw(), form->raw());
    clb.bounds(344, 104, 150, 100);
    laz::Strings(clb.getObj("Items")).add("A");
    laz::Strings(clb.getObj("Items")).add("B");
    clb.setItemChecked(0, true); LAB_COVER_METHOD("CheckListBox.SetItemChecked");
    LAB_CHECK(ctx, clb.isItemChecked(0) && !clb.isItemChecked(1), "CheckListBox set/isItemChecked");
    LAB_COVER_METHOD("CheckListBox.IsItemChecked");
    clb.checkAll(true); LAB_COVER_METHOD("CheckListBox.CheckAll");
    LAB_CHECK(ctx, clb.isItemChecked(0) && clb.isItemChecked(1), "CheckListBox checkAll(true)");
    clb.checkAll(false);
    LAB_CHECK(ctx, !clb.isItemChecked(0) && !clb.isItemChecked(1), "CheckListBox checkAll(false)");

    // 5. TCheckGroup (2 methods: setItemChecked, isItemChecked)
    auto cg = laz::widgets::CheckGroup::create(form->raw(), form->raw());
    cg.bounds(504, 104, 150, 100);
    laz::Strings(cg.getObj("Items")).add("Opt1");
    laz::Strings(cg.getObj("Items")).add("Opt2");
    cg.setItemChecked(1, true); LAB_COVER_METHOD("CheckGroup.SetItemChecked");
    LAB_CHECK(ctx, !cg.isItemChecked(0) && cg.isItemChecked(1), "CheckGroup set/isItemChecked");
    LAB_COVER_METHOD("CheckGroup.IsItemChecked");

    // 6. TProgressBar (2 methods: stepIt, stepBy)
    auto pb = laz::widgets::ProgressBar::create(form->raw(), form->raw());
    pb.bounds(12, 276, 320, 22).setInt("Min", 0).setInt("Max", 100).step(10).position(10);
    pb.stepIt(); LAB_COVER_METHOD("ProgressBar.StepIt");
    LAB_CHECK(ctx, pb.position() == 20, "ProgressBar.stepIt expected 20, got " + std::to_string(pb.position()));
    pb.stepBy(15); LAB_COVER_METHOD("ProgressBar.StepBy");
    LAB_CHECK(ctx, pb.position() == 35, "ProgressBar.stepBy expected 35, got " + std::to_string(pb.position()));

    // 7. TTreeView (4 methods: fullExpand, fullCollapse, beginUpdate, endUpdate)
    auto tv = laz::widgets::TreeView::create(form->raw(), form->raw());
    tv.bounds(344, 216, 150, 120);
    tv.beginUpdate(); LAB_COVER_METHOD("TreeView.BeginUpdate");
    LazHandle r = LAZ_INVOKE(laz_tree_add_root, tv.raw(), "Root");
    LAZ_INVOKE(laz_tree_add_child, tv.raw(), r, "Leaf");
    tv.endUpdate(); LAB_COVER_METHOD("TreeView.EndUpdate");
    tv.fullExpand().fullCollapse().fullExpand();
    LAB_COVER_METHOD("TreeView.FullExpand");
    LAB_COVER_METHOD("TreeView.FullCollapse");

    // 8. TListView (3 methods: beginUpdate, endUpdate, setItemCount)
    auto lv = laz::widgets::ListView::create(form->raw(), form->raw());
    lv.bounds(504, 216, 150, 120).ownerData(true);
    lv.beginUpdate().setItemCount(25).endUpdate();
    LAB_COVER_METHOD("ListView.BeginUpdate");
    LAB_COVER_METHOD("ListView.SetItemCount");
    LAB_COVER_METHOD("ListView.EndUpdate");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_lv_count, lv.raw()) == 25, "ListView.setItemCount(25)");

    // 9. TShellTreeView (1 method: selectedPath) — rooted at empty temp dir to avoid OS drive scans
    auto stv = laz::widgets::ShellTreeView::create(form->raw(), form->raw());
    stv.bounds(12, 310, 200, 90).root(shellRoot.utf8());
    (void)stv.selectedPath();
    LAB_COVER_METHOD("ShellTreeView.GetPathFromSelected");

    ctx.noteMetric("catalogMethodsVerified=28/28");
    form->hide();
    ctx.clearForensics();
}

// FP5: HBox, VBox, FormLayout, StringList & FontProxy / BorderSpacingProxy / ChildSizingProxy
LAB_TEST("feature_packs/layout_builders_and_proxies", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("FP5LayoutForm")
        .caption("FP5 Layout Helpers")
        .setStr("Position", "poDesigned")
        .bounds(60, 60, 560, 340)
        .clientSize(560, 340);
    ctx.attachForm(form->raw());

    // 1. VBox + HBox row builder
    laz::VBox vb(16, 16, 240, 10);
    auto lblTitle = form->add<laz::Label>("Box Builder").name("LblTitle").autoSize(false);
    vb.place(lblTitle, 24);
    auto row = vb.row(30, 8);
    auto b1 = form->add<laz::Button>("One").name("B1");
    auto b2 = form->add<laz::Button>("Two").name("B2");
    row.place(b1, 100);
    row.skip(8);
    row.place(b2, 100);
    vb.skip(10);
    auto edNote = form->add<laz::Edit>("Note").name("EdNote");
    vb.place(edNote, 26);

    // 2. FormLayout helper
    laz::FormLayout fl(*form, 280, 16, 80, 170, 26, 10, 8);
    auto edHost = fl.addRow<laz::Edit>("Host:", "localhost");
    auto edPort = fl.addRow<laz::Edit>("Port:", "8080");
    fl.skip(8);
    auto edUser = fl.addRow<laz::Edit>("User:", "admin");
    LAB_CHECK(ctx, edHost.text() == "localhost" && edPort.text() == "8080" && edUser.text() == "admin",
              "FormLayout rows value check");
    LAB_CHECK(ctx, fl.totalWidth() == 258, "FormLayout::totalWidth expected 258");

    // 3. FontProxy / BorderSpacingProxy / ChildSizingProxy chained calls
    laz::FontProxy fp(lblTitle.getObj("Font"));
    fp.name("Sans").size(12).color(0x102030).bold(true);
    LAB_CHECK(ctx, fp.size() == 12 && fp.color() == 0x102030u, "FontProxy readback");

    auto csPanel = form->add<laz::Panel>().name("CsPanel").bounds(16, 160, 520, 150);
    laz::BorderSpacingProxy bsp(csPanel.getObj("BorderSpacing"));
    bsp.around(4).left(6).top(6).right(6).bottom(6).innerBorder(2);
    LAB_CHECK(ctx, bsp.around() == 4, "BorderSpacingProxy readback");

    laz::ChildSizingProxy csp(csPanel.getObj("ChildSizing"));
    csp.controlsPerLine(2)
       .horizontalSpacing(8)
       .verticalSpacing(8)
       .leftRightSpacing(8)
       .topBottomSpacing(8)
       .layout("cclLeftToRightThenTopToBottom")
       .enlargeHorizontal("crsHomogenousChildResize")
       .enlargeVertical("crsHomogenousChildResize");
    csPanel.add<laz::Button>("Cell-1").name("C1");
    csPanel.add<laz::Button>("Cell-2").name("C2");
    csPanel.add<laz::Button>("Cell-3").name("C3");
    csPanel.add<laz::Button>("Cell-4").name("C4");

    // 4. Standalone StringList operations
    laz::StringList sl;
    sl.add("k1");
    sl.add("k2");
    sl.insert(1, "k1.5");
    sl.set(2, "k2-edit");
    LAB_CHECK(ctx, sl.count() == 3 && sl.indexOf("k1.5") == 1 && sl.at(2) == "k2-edit", "StringList ops");
    sl.removeAt(0);
    LAB_CHECK(ctx, sl.toVector().size() == 2, "StringList::toVector");

    form->show();
    lab::LabDriver::yield(6, 6);

    auto rep = laz::inspect::checkLayout(*form);
    LAB_CHECK(ctx, rep.ok(), "layout builders produced layout issues:\n" + rep.toText());

    ctx.noteMetric("builders=3 proxies=3 nodes=" + std::to_string(rep.nodes.size()) + " issues=0");
    form->hide();
    ctx.clearForensics();
}

// FP6: lazcpp_inspect.hpp positive + intentional negative self-test (overlap / overflow / zero_size)
LAB_TEST("feature_packs/inspect_positive_and_negative_selftest", ctx) {
    // Part A: Intentional broken layout MUST detect overlap, overflow, and zero_size
    {
        auto badForm = laz::Form::createStandalone();
        badForm->name("FP6BadForm")
               .caption("Intentional Defects")
               .borderStyle("bsNone")
               .setStr("Position", "poDesigned")
               .bounds(40, 40, 320, 220)
               .clientSize(320, 220);

        badForm->add<laz::Button>("OvA").name("BtnOvA").bounds(10, 10, 90, 36);
        badForm->add<laz::Button>("OvB").name("BtnOvB").bounds(40, 20, 90, 36);
        badForm->add<laz::Button>("Ovf").name("BtnOvf").bounds(260, 80, 100, 30);
        // Use a non-windowed TGraphicControl (TLabel, AutoSize=false) for zero_size because
        // GTK2/GTK3 clamps windowed TWinControl (TPanel) 0x0 to 1x1 due to X11 XCreateWindow limits.
        badForm->add<laz::Label>("").name("LblZero").autoSize(false).bounds(10, 120, 0, 0);

        // Hidden form capturePng must safely return false
        LAB_CHECK(ctx, !laz::inspect::capturePng(*badForm, ctx.artifactPath("fp6_hidden_should_fail.png")),
                  "capturePng on hidden form must return false");

        badForm->show();
        lab::LabDriver::yield(4, 4);

        auto rep = laz::inspect::checkLayout(*badForm);
        bool sawOverlap = false, sawOverflow = false, sawZero = false;
        for (const auto &iss : rep.issues) {
            if (iss.kind == "overlap") sawOverlap = true;
            if (iss.kind == "overflow") sawOverflow = true;
            if (iss.kind == "zero_size") sawZero = true;
        }
        LAB_CHECK(ctx, !rep.ok() && sawOverlap && sawOverflow && sawZero,
                  "laz::inspect::checkLayout missed intentional defect(s) (overlap=" +
                  std::to_string(sawOverlap) + " overflow=" + std::to_string(sawOverflow) +
                  " zero=" + std::to_string(sawZero) + "):\n" + rep.toText());
        badForm->hide();
    }

    // Part B: False-positive suppression (hidden controls, inactive TabSheet, ScrollBox overflow, Splitter, TLazEventSlot filter)
    {
        auto goodForm = laz::Form::createStandalone();
        goodForm->name("FP6GoodForm")
                .caption("Zero False Positives")
                .borderStyle("bsNone")
                .setStr("Position", "poDesigned")
                .bounds(40, 40, 560, 320)
                .clientSize(560, 320);
        ctx.attachForm(goodForm->raw());

        // Left pane with hidden controls & ScrollBox + real TSplitter + right PageControl
        auto leftPane = goodForm->add<laz::Panel>().name("LeftGood").align(LAZ_AL_LEFT).width(210).bevelOuter("bvNone");
        auto btnMain = leftPane.add<laz::Button>("Visible").name("BtnVis").bounds(12, 12, 100, 28);
        btnMain.onClick([]() {}); // creates internal TLazEventSlot
        leftPane.add<laz::Button>("HiddenOverlap").name("BtnHidOv").bounds(12, 12, 100, 28).visible(false);
        leftPane.add<laz::Panel>().name("PnlHidZero").bounds(12, 12, 0, 0).visible(false);

        auto sb = leftPane.add<laz::ScrollBox>().name("SbGood").bounds(12, 52, 180, 120);
        sb.add<laz::Button>("WideScrollChild").name("BtnWide").bounds(8, 8, 400, 28);

        goodForm->add<laz::Splitter>(LAZ_AL_LEFT).name("SplitGood").width(5);

        auto pc = goodForm->add<laz::PageControl>().name("PcGood").align(LAZ_AL_CLIENT);
        auto t0 = pc.addTab("ActiveTab");
        auto t1 = pc.addTab("InactiveTab");
        t0.add<laz::Button>("CleanA").name("CleanA").bounds(12, 12, 100, 28);
        t0.add<laz::Button>("CleanB").name("CleanB").bounds(12, 50, 100, 28);
        // Inactive tab deliberately overlaps -> skipped because tab 1 is not active
        t1.add<laz::Button>("InactA").bounds(10, 10, 80, 30);
        t1.add<laz::Button>("InactB").bounds(20, 15, 80, 30);
        pc.activePageIndex(0);

        goodForm->show();
        lab::LabDriver::yield(4, 4);

        auto rep = laz::inspect::checkLayout(*goodForm);
        LAB_CHECK(ctx, rep.ok(), "false positive layout issues:\n" + rep.toText());

        auto comps = laz::inspect::listComponents(*goodForm);
        LAB_CHECK(ctx, !comps.empty(), "listComponents must return user components");
        for (const auto &c : comps) {
            LAB_CHECK(ctx, c.className != "TLazEventSlot",
                      "listComponents leaked internal TLazEventSlot!");
        }
        goodForm->hide();
        ctx.clearForensics();
    }

    ctx.noteMetric("negDetected=3/3(overlap,overflow,zero_size) falsePos=0 eventSlotFiltered=ok");
}

// FP7: Built-in 3rd-party plugin TLazLedGauge dedicated behavior, methods, event & pixel check
LAB_TEST("feature_packs/laz_led_gauge_plugin", ctx) {
    if (!sdkHasClass("TLazLedGauge")) {
        ctx.xfail("TLazLedGauge plugin not registered in this SDK (e.g. -Preset minimal / -NoThirdParty)");
    }

    int thresholdHits = 0;
    lab::TempDirGuard tmpDir("lazcpp_lab_fp7_gauge");

    auto form = laz::Form::createStandalone();
    form->name("FP7GaugeForm")
         .caption("FP7 TLazLedGauge")
         .borderStyle("bsNone")
         .setStr("Position", "poDesigned")
         .bounds(40, 40, 320, 120)
         .clientSize(320, 120);
    ctx.attachForm(form->raw());

    auto gauge = laz::widgets::LazLedGauge::create(form->raw(), form->raw());
    gauge.name("LedGauge")
         .bounds(20, 30, 260, 44)
         .minValue(0)
         .maxValue(100)
         .warnThreshold(80)
         .showPercent(false)
         .style("lsSegmented")
         .position(0)
         .onThresholdReached([&]() { ++thresholdHits; });

    LAB_CHECK(ctx, gauge.peakValue() == 0, "initial PeakValue expected 0");
    LAB_COVER_METHOD("LazLedGauge.PeakValue");

    form->show();
    lab::LabDriver::yield(6, 5);

    // Move to 50% (below WarnThreshold=80): emerald green left half, dark unlit right half
    gauge.position(50);
    lab::LabDriver::yield(6, 5);
    form->repaint();
    lab::LabDriver::yield(2, 2);
    LAB_CHECK(ctx, gauge.peakValue() == 50, "PeakValue expected 50, got " + std::to_string(gauge.peakValue()));
    LAB_CHECK(ctx, thresholdHits == 0, "OnThresholdReached must not fire below threshold");

    std::string p50 = lab::toUtf8(tmpDir.child("gauge_50.png"));
    std::string p90 = lab::toUtf8(tmpDir.child("gauge_90.png"));
    bool cap50Ok = laz::inspect::capturePng(*form, p50);
    if (cap50Ok) {
        lab::pixel::RgbaImage img50;
        std::string err;
        LAB_CHECK(ctx, lab::pixel::decodePngFile(p50, img50, err), "decode gauge_50.png: " + err);
        double sx = 1.0, sy = 1.0;
        if (lab::pixel::computeCaptureScale(img50, 320, 120, sx, sy)) {
            auto litGreen = lab::pixel::sampleScaledRegionRgb(img50, sx, sy, 36, 40, 80, 24);
            auto unlitDark = lab::pixel::sampleScaledRegionRgb(img50, sx, sy, 185, 40, 80, 24);
            // FBarColor = $0081B910 (BGR -> R=16, G=185, B=129); unlit = $003C342E (BGR -> R=46, G=52, B=60)
            LAB_CHECK(ctx, litGreen.g > litGreen.r + 30.0 && litGreen.g > unlitDark.g + 25.0,
                      "expected lit emerald green left half vs dark right half (left G=" +
                      std::to_string(litGreen.g) + " R=" + std::to_string(litGreen.r) +
                      ", right G=" + std::to_string(unlitDark.g) + ")");
        } else {
            cap50Ok = false;
        }
    }

    // Cross threshold to 90%: alert red in warn region + OnThresholdReached fires exactly once
    gauge.position(90);
    lab::LabDriver::yield(6, 5);
    form->repaint();
    lab::LabDriver::yield(2, 2);
    LAB_CHECK(ctx, gauge.peakValue() == 90, "PeakValue expected 90, got " + std::to_string(gauge.peakValue()));
    LAB_CHECK(ctx, thresholdHits == 1, "OnThresholdReached expected 1 hit, got " + std::to_string(thresholdHits));

    bool cap90Ok = laz::inspect::capturePng(*form, p90);
    if (cap90Ok) {
        lab::pixel::RgbaImage img90;
        std::string err;
        LAB_CHECK(ctx, lab::pixel::decodePngFile(p90, img90, err), "decode gauge_90.png: " + err);
        double sx = 1.0, sy = 1.0;
        if (lab::pixel::computeCaptureScale(img90, 320, 120, sx, sy)) {
            // InnerW=256, SegCount=20, Gap=2, SegW=10 -> SegX(I)=22+I*12; at 90% warn lit I=15..17 ([202,236])
            auto warnRed = lab::pixel::sampleScaledRegionRgb(img90, sx, sy, 227, 40, 8, 24);
            // FWarnColor = $00263CDC (BGR -> R=220, G=60, B=38)
            LAB_CHECK(ctx, warnRed.r > warnRed.g + 60.0,
                      "expected alert red warn segment at 90% (R=" + std::to_string(warnRed.r) +
                      " G=" + std::to_string(warnRed.g) + ")");
        } else {
            cap90Ok = false;
        }
    }

    // Drop to 30%: peak must hold at 90, threshold must NOT re-fire
    gauge.position(30);
    lab::LabDriver::yield(3, 3);
    LAB_CHECK(ctx, gauge.peakValue() == 90, "PeakValue must hold at 90 after drop to 30");
    LAB_CHECK(ctx, thresholdHits == 1, "OnThresholdReached must not re-fire when falling");

    // ResetPeak brings peak back down to current Position (30)
    gauge.resetPeak();
    LAB_COVER_METHOD("LazLedGauge.ResetPeak");
    LAB_CHECK(ctx, gauge.peakValue() == 30, "PeakValue after ResetPeak expected 30, got " + std::to_string(gauge.peakValue()));

    // Style & ShowPercent & Dark/Light theme transitions must stay clean
    for (const char *st : {"lsFlat", "lsRounded", "lsSegmented"}) {
        gauge.style(st).showPercent(true);
        lab::LabDriver::yield(2, 2);
    }
    form->applyDarkTheme(true);
    lab::LabDriver::yield(3, 3);
    form->applyDarkTheme(false);
    lab::LabDriver::yield(3, 3);

    auto rep = laz::inspect::checkLayout(*form);
    LAB_CHECK(ctx, rep.ok(), "FP7 layout check failed:\n" + rep.toText());

    gauge.clearEvent("OnThresholdReached");
    ctx.noteMetric("peak=0->50->90->hold90->reset30 thresholdHits=1 cap50=" +
                   std::string(cap50Ok ? "ok" : "skip") + " cap90=" + std::string(cap90Ok ? "ok" : "skip"));
    form->hide();
    ctx.clearForensics();
}
