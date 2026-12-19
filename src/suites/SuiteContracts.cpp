#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"
#include "lazcpp_widgets.hpp"

#include <string>

namespace {

template <typename W>
void verifyWinControlContract(lab::TestContext &ctx, W &w, const std::string &tag) {
    w.name("Ctrl_" + tag).bounds(12, 12, 160, 32).visible(true).enabled(true).doubleBuffered(true);
    LAB_CHECK(ctx, w.valid(), tag + ": valid()");
    LAB_CHECK(ctx, w.inheritsFrom("TWinControl"), tag + ": inheritsFrom(TWinControl)");
    LAB_CHECK(ctx, w.name() == "Ctrl_" + tag, tag + ": name roundtrip");
    LAB_CHECK(ctx, w.visible(), tag + ": visible(true)");
    w.visible(false);
    LAB_CHECK(ctx, !w.visible(), tag + ": visible(false)");
    w.visible(true);
    w.enabled(false);
    LAB_CHECK(ctx, !w.enabled(), tag + ": enabled(false)");
    w.enabled(true);
    int32_t x = 0, y = 0, cw = 0, ch = 0;
    LAZ_INVOKE(laz_get_bounds, w.raw(), &x, &y, &cw, &ch);
    LAB_CHECK(ctx, cw > 0 && ch > 0, tag + ": positive bounds (" + std::to_string(cw) + "x" + std::to_string(ch) + ")");
    LAB_CHECK(ctx, w.hasProp("Visible") && w.hasProp("Enabled"), tag + ": hasProp(Visible/Enabled)");
}

std::string trimCrLf(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

} // namespace

LAB_TEST("contracts/wincontrol_matrix", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("ContractWinForm").setStr("Position", "poDesigned").bounds(40, 40, 640, 420);
    ctx.attachForm(form->raw());

    auto p   = form->add<laz::Panel>();
    auto gb  = form->add<laz::GroupBox>();
    auto pc  = form->add<laz::PageControl>();
    auto btn = form->add<laz::Button>("Btn");
    auto ed  = form->add<laz::Edit>("Ed");
    auto mm  = form->add<laz::Memo>("Mm");
    auto cb  = form->add<laz::ComboBox>();
    auto lb  = form->add<laz::ListBox>();
    auto chk = form->add<laz::CheckBox>("Chk");
    auto sp  = form->add<laz::SpinEdit>(5);
    auto fsp = form->add<laz::FloatSpinEdit>(1.5);
    auto tv  = form->add<laz::TreeView>();
    auto lv  = form->add<laz::ListView>();
    auto sg  = form->add<laz::StringGrid>(3, 3);
    auto tb  = form->add<laz::TrackBar>();
    auto pb  = form->add<laz::ProgressBar>();
    auto dtp = form->add<laz::DateTimePicker>();

    verifyWinControlContract(ctx, p,   "Panel");
    verifyWinControlContract(ctx, gb,  "GroupBox");
    verifyWinControlContract(ctx, pc,  "PageControl");
    verifyWinControlContract(ctx, btn, "Button");
    verifyWinControlContract(ctx, ed,  "Edit");
    verifyWinControlContract(ctx, mm,  "Memo");
    verifyWinControlContract(ctx, cb,  "ComboBox");
    verifyWinControlContract(ctx, lb,  "ListBox");
    verifyWinControlContract(ctx, chk, "CheckBox");
    verifyWinControlContract(ctx, sp,  "SpinEdit");
    verifyWinControlContract(ctx, fsp, "FloatSpinEdit");
    verifyWinControlContract(ctx, tv,  "TreeView");
    verifyWinControlContract(ctx, lv,  "ListView");
    verifyWinControlContract(ctx, sg,  "StringGrid");
    verifyWinControlContract(ctx, tb,  "TrackBar");
    verifyWinControlContract(ctx, pb,  "ProgressBar");
    verifyWinControlContract(ctx, dtp, "DateTimePicker");

    ctx.noteMetric("controls=17");
    ctx.clearForensics();
}

LAB_TEST("contracts/text_input_family", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("ContractTextForm").setStr("Position", "poDesigned").bounds(40, 40, 560, 380);
    ctx.attachForm(form->raw());

    const std::string utf8Sample = "Hello \xE4\xB8\xAD\xE6\x96\x87 \xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9 \xC3\x9C\x62\x65\x72";
    const std::string longText(4096, 'X');

    auto ed = form->add<laz::Edit>().bounds(12, 12, 260, 26);
    ed.text("").text(utf8Sample);
    LAB_CHECK(ctx, ed.text() == utf8Sample, "Edit UTF-8 roundtrip");
    ed.text(longText);
    LAB_CHECK(ctx, ed.text().size() == longText.size(), "Edit 4KB roundtrip");
    ed.readOnly(true);
    LAB_CHECK(ctx, ed.getBool("ReadOnly"), "Edit ReadOnly=true");

    auto mm = form->add<laz::Memo>().bounds(12, 48, 260, 90);
    mm.text(utf8Sample);
    LAB_CHECK(ctx, trimCrLf(mm.text()) == utf8Sample, "Memo UTF-8 roundtrip");
    mm.text(longText);
    LAB_CHECK(ctx, trimCrLf(mm.text()).size() == longText.size(), "Memo 4KB roundtrip");
    mm.readOnly(true);
    LAB_CHECK(ctx, mm.getBool("ReadOnly"), "Memo ReadOnly=true");

    auto cb = form->add<laz::ComboBox>().bounds(12, 150, 260, 26);
    cb.text(utf8Sample);
    LAB_CHECK(ctx, cb.text() == utf8Sample, "ComboBox UTF-8 text roundtrip");

    auto le = form->add<laz::widgets::LabeledEdit>().bounds(12, 200, 260, 26);
    le.text(utf8Sample);
    LAB_CHECK(ctx, le.text() == utf8Sample, "LabeledEdit UTF-8 roundtrip");

    auto fne = form->add<laz::widgets::FileNameEdit>().bounds(12, 240, 260, 26);
    fne.fileName("report_demo.csv");
    LAB_CHECK(ctx, fne.fileName() == "report_demo.csv", "FileNameEdit roundtrip");

    ctx.noteMetric("text_widgets=5");
    ctx.clearForensics();
}

LAB_TEST("contracts/list_selection_family", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("ContractListForm").setStr("Position", "poDesigned").bounds(40, 40, 560, 380);
    ctx.attachForm(form->raw());

    auto cb = form->add<laz::ComboBox>().bounds(12, 12, 180, 26).style("csDropDownList");
    LAB_CHECK(ctx, cb.itemIndex() == -1, "ComboBox empty itemIndex == -1");
    cb.addItem("One").addItem("Two").addItem("Three").itemIndex(2);
    LAB_CHECK(ctx, cb.items().count() == 3 && cb.itemIndex() == 2, "ComboBox select index 2");
    cb.items().clear();
    LAB_CHECK(ctx, cb.items().count() == 0, "ComboBox clear()");

    auto lb = form->add<laz::ListBox>().bounds(12, 48, 180, 90);
    LAB_CHECK(ctx, lb.itemIndex() == -1, "ListBox empty itemIndex == -1");
    lb.addItem("Alpha").addItem("Beta").itemIndex(1);
    LAB_CHECK(ctx, lb.items().count() == 2 && lb.itemIndex() == 1, "ListBox select index 1");
    lb.items().clear();
    LAB_CHECK(ctx, lb.items().count() == 0, "ListBox clear()");

    auto clb = form->add<laz::widgets::CheckListBox>().bounds(210, 12, 180, 126);
    clb.items().add("Flag0");
    clb.items().add("Flag1");
    clb.setItemChecked(0, true).setItemChecked(1, false);
    LAB_CHECK(ctx, clb.isItemChecked(0) && !clb.isItemChecked(1), "CheckListBox checked state");
    clb.checkAll(true);
    LAB_CHECK(ctx, clb.isItemChecked(0) && clb.isItemChecked(1), "CheckListBox checkAll");

    auto rg = form->add<laz::RadioGroup>("Mode").bounds(12, 150, 180, 110);
    rg.items().add("Auto");
    rg.items().add("Manual");
    rg.itemIndex(1);
    LAB_CHECK(ctx, rg.itemIndex() == 1, "RadioGroup itemIndex == 1");

    auto pc = form->add<laz::PageControl>().bounds(210, 150, 320, 180);
    pc.addTab("Tab0");
    pc.addTab("Tab1");
    pc.addTab("Tab2");
    pc.tabIndex(2);
    LAB_CHECK(ctx, pc.pageCount() == 3 && pc.tabIndex() == 2, "PageControl tabIndex == 2");

    ctx.noteMetric("list_widgets=5");
    ctx.clearForensics();
}
