#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#  include <windows.h>
#endif

namespace {

// Helper to construct a spec-compliant FPC/Delphi binary TPF0 form resource stream
void appendShortStr(std::vector<uint8_t> &out, const std::string &s) {
    out.push_back(static_cast<uint8_t>(s.size() & 0xFFu));
    out.insert(out.end(), s.begin(), s.end());
}

void appendInt16Prop(std::vector<uint8_t> &out, const std::string &name, int16_t val) {
    appendShortStr(out, name);
    out.push_back(3); // vaInt16
    out.push_back(static_cast<uint8_t>(val & 0xFF));
    out.push_back(static_cast<uint8_t>((val >> 8) & 0xFF));
}

void appendStrProp(std::vector<uint8_t> &out, const std::string &name, const std::string &val) {
    appendShortStr(out, name);
    out.push_back(6); // vaString
    appendShortStr(out, val);
}

std::vector<uint8_t> buildValidTpf0Form() {
    std::vector<uint8_t> b;
    b.insert(b.end(), {'T', 'P', 'F', '0'});
    appendShortStr(b, "TForm");
    appendShortStr(b, "BinForm01");
    appendStrProp(b, "Caption", "TPF0 Binary Form");
    appendInt16Prop(b, "Width", 340);
    appendInt16Prop(b, "Height", 220);
    b.push_back(0); // end root props

    appendShortStr(b, "TButton");
    appendShortStr(b, "BtnBin");
    appendStrProp(b, "Caption", "BinaryOK");
    appendInt16Prop(b, "Left", 16);
    appendInt16Prop(b, "Top", 16);
    appendInt16Prop(b, "Width", 120);
    appendInt16Prop(b, "Height", 32);
    b.push_back(0); // end child props
    b.push_back(0); // end child children

    appendShortStr(b, "TLabel");
    appendShortStr(b, "LblBin");
    appendStrProp(b, "Caption", "Hello-TPF0");
    appendInt16Prop(b, "Left", 16);
    appendInt16Prop(b, "Top", 64);
    b.push_back(0); // end child props
    b.push_back(0); // end child children

    b.push_back(0); // end root children
    return b;
}

// Explicit LAZ_CALL (__stdcall on Win32 x86) destroy-watcher thunk for GCC/MinGW-w64 & MSVC portability
struct DestroyLogEntry {
    std::vector<std::string> *log;
    std::string tag;
};

struct DestroyWatchThunk {
    static void LAZ_CALL onDestroy(void *ud) {
        std::unique_ptr<DestroyLogEntry> entry(static_cast<DestroyLogEntry *>(ud));
        if (entry && entry->log) {
            entry->log->push_back(entry->tag);
        }
    }
};

} // namespace

// S1: CJK/space/Emoji paths + TLS string buffer isolation + 1MB UTF-8, RTL, ZWJ, line endings & mnemonics
LAB_TEST("state_edges/unicode_paths_tls_and_giant_text", ctx) {
    lab::TempDirGuard tmpDir("lazcpp_lab_路径 测试_😀_s1");

    // 1. Load .lfm from CJK + spaces + Emoji path, and capture PNG into that same path
    auto lfmFile = tmpDir.child("窗体 配置.lfm");
    {
        std::ofstream lf(lfmFile, std::ios::binary | std::ios::trunc);
        lf << "object UnicodePathForm: TForm\n"
           << "  Left = 40\n"
           << "  Top = 40\n"
           << "  ClientWidth = 320\n"
           << "  ClientHeight = 160\n"
           << "  Caption = '路径测试Form'\n"
           << "  object LblU: TLabel\n"
           << "    Left = 16\n"
           << "    Top = 16\n"
           << "    Caption = 'A & B && C'\n"
           << "  end\n"
           << "end\n";
    }

    auto form = laz::Form::createStandalone();
    ctx.attachForm(form->raw());
    LAB_CHECK(ctx, LAZ_INVOKE(laz_load_lfm_file, form->raw(), lab::toUtf8(lfmFile).c_str()) == LAZ_OK,
              "loadLfmFile from CJK+space+Emoji path failed: " + ctx.runtime().lastErrorMessage());
    LAB_CHECK(ctx, form->caption() == "路径测试Form", "loaded caption mismatch: " + form->caption());
    auto lblU = form->find<laz::Label>("LblU");
    LAB_CHECK(ctx, static_cast<bool>(lblU) && lblU.caption() == "A & B && C",
              "mnemonic &/&& caption roundtrip mismatch");

    form->show();
    lab::LabDriver::yield(4, 4);
    auto pngOut = tmpDir.child("截图 结果.png");
    bool capOk = laz::inspect::capturePng(*form, lab::toUtf8(pngOut));
    if (capOk) {
        LAB_CHECK(ctx, std::filesystem::exists(pngOut) && std::filesystem::file_size(pngOut) > 100,
                  "capturePng to CJK+space+Emoji path produced empty/missing file");
    }

    // 2. TLS string buffer non-corruption across interleaved API calls
    auto ed = form->add<laz::Edit>("Alpha-第一").bounds(16, 48, 120, 24);
    auto memo = form->add<laz::Memo>().bounds(16, 80, 140, 60);
    memo.lines().add("MemoRow-零");
    auto grid = form->add<laz::StringGrid>(2, 2).bounds(170, 48, 130, 90);
    grid.cell(0, 0, "GridCell-甲");

    std::string s1 = ed.text();
    std::string s2 = memo.lines().at(0);
    std::string s3 = grid.cell(0, 0);
    LAB_CHECK(ctx, s1 == "Alpha-第一" && s2 == "MemoRow-零" && s3 == "GridCell-甲",
              "interleaved TLS string return values corrupted");

    // 3. Complex Unicode roundtrip: RTL Arabic + combining diacritic (e\u0301) + ZWJ family emoji + mixed newlines
    const std::string complexUtf8 =
        "RTL: \xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 "
        "Comb: e\xCC\x81 "
        "ZWJ: \xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7\xE2\x80\x8D\xF0\x9F\x91\xA6 "
        "Amp: &File && &Edit";
    ed.text(complexUtf8);
    LAB_CHECK(ctx, ed.text() == complexUtf8, "complex RTL/combining/ZWJ UTF-8 roundtrip mismatch");

    // Mixed line endings (\n, \r\n, \r)
    memo.lines().text("LineA\r\nLineB\nLineC\rLineD");
    LAB_CHECK(ctx, memo.lines().count() >= 4, "mixed line endings expected >=4 lines, got " +
              std::to_string(memo.lines().count()));

    // 4. 32 KB single unbroken line & 1 MB UTF-8 payload via StringList (TLS buffer growth stress)
    laz::StringList sl;
    std::string longLine(32768, 'Z');
    sl.add(longLine);
    LAB_CHECK(ctx, sl.at(0).size() == 32768 && sl.at(0) == longLine, "32KB unbroken line roundtrip");

    std::string oneMb;
    oneMb.reserve(1024 * 1024 + 64);
    const std::string chunk = "0123456789ABCDEF-中文块-";
    while (oneMb.size() < 1024 * 1024) oneMb += chunk;
    sl.clear();
    sl.text(oneMb);
    std::string back = sl.text();
    while (!back.empty() && (back.back() == '\n' || back.back() == '\r')) back.pop_back();
    LAB_CHECK(ctx, back == oneMb, "1MB UTF-8 TLS roundtrip mismatch (got size=" + std::to_string(back.size()) + ")");

    ctx.noteMetric("cjkPath=ok complexUtf8=ok giant1MB=" + std::to_string(oneMb.size()));
    form->hide();
    ctx.clearForensics();
}

// S2: Extreme window geometry, state transitions, conflicting Constraints, Font.Size AutoSize & disabled/hidden controls
LAB_TEST("state_edges/extreme_geometry_and_window_states", ctx) {
    // Declare callback-captured buffer BEFORE Owned<Form>
    std::vector<uint8_t> rgba(16u * 16u * 4u, 200);

    auto form = laz::Form::createStandalone();
    form->name("S2GeoForm")
        .caption("S2 Extreme Geometry")
        .setStr("Position", "poDesigned")
        .bounds(60, 60, 420, 280);
    ctx.attachForm(form->raw());

    auto lbl = form->add<laz::Label>("Dynamic Font Label").name("LblS2").autoSize(true).bounds(16, 16, 120, 22);
    auto btnDis = form->add<laz::Button>("Disabled").name("BtnDis").bounds(16, 70, 110, 28).enabled(false);
    auto btnHid = form->add<laz::Button>("Hidden").name("BtnHid").bounds(140, 70, 110, 28).visible(false);
    auto pb = form->add<laz::PaintBox>().name("PbS2").bounds(16, 112, 160, 100);

    pb.onPaint([&]() {
        pb.canvas().blitRgba(0, 0, 16, 16, rgba.data(), 16 * 4);
    });

    form->show();
    lab::LabDriver::yield(4, 4);

    // 1. Tiny 0x0, 1x1, offscreen negative coords, minimized, maximized, normal
    int32_t cw = 0, ch = 0;
    form->bounds(60, 60, 0, 0);
    lab::LabDriver::yield(2, 2);
    form->bounds(60, 60, 1, 1);
    lab::LabDriver::yield(2, 2);
    LAZ_INVOKE(laz_get_client_size, form->raw(), &cw, &ch);
    (void)laz::inspect::checkLayout(*form);

    form->bounds(-200, -100, 240, 160);
    lab::LabDriver::yield(2, 2);
    pb.repaint();

    for (const char *ws : {"wsMinimized", "wsNormal", "wsMaximized", "wsNormal"}) {
        form->setStr("WindowState", ws);
        lab::LabDriver::yield(3, 3);
        LAZ_INVOKE(laz_get_client_size, form->raw(), &cw, &ch);
        (void)laz::inspect::checkLayout(*form);
    }

    // 2. Capture while minimized must not crash
    form->setStr("WindowState", "wsMinimized");
    lab::LabDriver::yield(2, 2);
    (void)laz::inspect::capturePng(*form, ctx.artifactPath("s2_minimized.png"));
    form->setStr("WindowState", "wsNormal");
    form->bounds(60, 60, 420, 280);
    lab::LabDriver::yield(4, 4);

    // 3. Conflicting Constraints (MinWidth > MaxWidth) & resize clamp must not crash
    form->setInt("Constraints.MinWidth", 300);
    form->setInt("Constraints.MaxWidth", 200);
    form->width(100);
    lab::LabDriver::yield(2, 2);
    form->setInt("Constraints.MinWidth", 0);
    form->setInt("Constraints.MaxWidth", 0);
    form->bounds(60, 60, 420, 280);

    // 4. FormStyle = fsStayOnTop toggle
    form->setStr("FormStyle", "fsStayOnTop");
    lab::LabDriver::yield(2, 2);
    form->setStr("FormStyle", "fsNormal");

    // 5. Dynamic Font.Size (8 -> 20 -> 9) AutoSize reflow
    lbl.setInt("Font.Size", 8);
    lab::LabDriver::yield(2, 2);
    int32_t hSmall = lbl.height();
    lbl.setInt("Font.Size", 20);
    lab::LabDriver::yield(2, 2);
    int32_t hLarge = lbl.height();
    lbl.setInt("Font.Size", 9);
    lab::LabDriver::yield(2, 2);
    LAB_CHECK(ctx, hLarge > hSmall, "AutoSize label did not grow from 8pt to 20pt: " +
              std::to_string(hSmall) + " -> " + std::to_string(hLarge));

    // 6. Disabled/Hidden controls must not take focus
    btnDis.focus();
    btnHid.focus();
    lab::LabDriver::yield(2, 2);
    LAB_CHECK(ctx, !btnDis.focused() && !btnHid.focused(), "disabled/hidden buttons must not accept focus");

    ctx.noteMetric("states=ok fontH=" + std::to_string(hSmall) + "->" + std::to_string(hLarge));
    form->hide();
    ctx.clearForensics();
}

// S3: Widget state-machine extremes & cascading re-entrancy guards
LAB_TEST("state_edges/widget_state_machine_extremes", ctx) {
    // Declare callback-captured state BEFORE Owned<Form>
    bool clearedInOnChange = false;
    LazHandle targetNodeH = nullptr;
    int cascadeDepth = 0;

    auto form = laz::Form::createStandalone();
    form->name("S3StateForm").caption("S3 State Machine").bounds(60, 60, 640, 420);
    ctx.attachForm(form->raw());

    // 1. ListView OwnerData 100,000 -> 0 -> back to non-virtual normal mode
    auto lv = form->add<laz::ListView>().bounds(12, 12, 200, 120).viewStyle("vsReport");
    lv.addColumn("Idx", 160);
    lv.setBool("OwnerData", true);
    lv.onData([](laz::ListItem item, int32_t idx) {
        item.caption("Virt-" + std::to_string(idx));
    });
    LazVal cnt100k = laz::detail::makeArgInt(100000);
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, lv.raw(), "SetItemCount", &cnt100k, 1, nullptr) == LAZ_OK,
              "OwnerData SetItemCount(100000)");
    LAB_CHECK(ctx, lv.count() == 100000, "OwnerData count expected 100000");
    LazVal cnt0 = laz::detail::makeArgInt(0);
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, lv.raw(), "SetItemCount", &cnt0, 1, nullptr) == LAZ_OK,
              "OwnerData SetItemCount(0)");
    lv.setBool("OwnerData", false);
    lv.addItem("NormalAfterVirtual");
    LAB_CHECK(ctx, lv.count() == 1, "ListView normal item after leaving OwnerData");

    // 2. StringGrid RowCount=0 / ColCount=0 / FixedRows >= RowCount
    auto grid = form->add<laz::StringGrid>(3, 3).bounds(224, 12, 180, 120);
    grid.setInt("FixedRows", 1).setInt("FixedCols", 1);
    grid.setInt("RowCount", 1);
    grid.setInt("RowCount", 0);
    grid.setInt("ColCount", 0);
    grid.setInt("RowCount", 4).setInt("ColCount", 3);
    grid.cell(1, 1, "Recovered");
    LAB_CHECK(ctx, grid.cell(1, 1) == "Recovered", "StringGrid recovered after 0x0");

    // 3. SpinEdit / FloatSpinEdit / TrackBar out-of-range, Min > Max, NaN / Inf
    auto sp = form->add<laz::SpinEdit>(50).bounds(12, 150, 90, 26).range(0, 100);
    sp.value(99999);
    sp.value(-99999);
    sp.range(100, 10);
    sp.range(0, 100).value(42);
    LAB_CHECK(ctx, sp.value() == 42, "SpinEdit recovery value expected 42, got " + std::to_string(sp.value()));

    auto fsp = form->add<laz::FloatSpinEdit>(1.5).bounds(114, 150, 100, 26);
    fsp.setFloat("Value", std::numeric_limits<double>::quiet_NaN());
    fsp.setFloat("Value", std::numeric_limits<double>::infinity());
    fsp.setFloat("Value", -std::numeric_limits<double>::infinity());
    fsp.setFloat("Value", 3.25);
    LAB_CHECK(ctx, fsp.getFloat("Value") > 3.0 && fsp.getFloat("Value") < 3.5, "FloatSpinEdit recovery value");

    auto tb = form->add<laz::TrackBar>().bounds(226, 150, 160, 30);
    tb.setInt("Min", 0).setInt("Max", 100).setInt("Position", 999);
    tb.setInt("Min", 50).setInt("Max", 10);

    // 4. Empty PageControl (0 tabs) ActivePageIndex reads/writes
    auto pcEmpty = form->add<laz::PageControl>().bounds(12, 195, 180, 100);
    LAB_CHECK(ctx, pcEmpty.pageCount() == 0, "empty PageControl pageCount=0");
    pcEmpty.activePageIndex(-1);
    pcEmpty.activePageIndex(5);
    LAB_CHECK(ctx, pcEmpty.activePageIndex() == -1, "empty PageControl activePageIndex stays -1");

    // 5. Duplicate Name EComponentError isolation
    auto b1 = form->add<laz::Button>("Dup1").bounds(210, 195, 80, 28);
    auto b2 = form->add<laz::Button>("Dup2").bounds(300, 195, 80, 28);
    b1.name("UniqueNameS3");
    int32_t dupRc = LAZ_INVOKE(laz_prop_set_str, b2.raw(), "Name", "UniqueNameS3");
    LAB_CHECK(ctx, dupRc != LAZ_OK, "duplicate component Name must return error instead of crashing");

    // 6. TreeView Clear() inside OnChange & self-mutating Edit::onChange (on shown form)
    auto tv = form->add<laz::TreeView>().bounds(416, 12, 200, 120);
    auto n1 = tv.addRoot("N1");
    auto n2 = tv.addRoot("N2");
    targetNodeH = n2.raw();
    tv.onChange([&](LazHandle, laz::TreeNode node) {
        if (!clearedInOnChange && node.raw() == targetNodeH) {
            clearedInOnChange = true;
            tv.clear();
        }
    });

    auto edCascade = form->add<laz::Edit>("").bounds(210, 236, 180, 26);
    edCascade.onChange([&]() {
        ++cascadeDepth;
        if (cascadeDepth < 3) {
            edCascade.text(edCascade.text() + "!");
        }
    });

    form->show();
    lab::LabDriver::yield(4, 4);

    LAZ_INVOKE(laz_tree_set_selected, tv.raw(), n1.raw());
    lab::LabDriver::yield(2, 2);
    LAZ_INVOKE(laz_tree_set_selected, tv.raw(), n2.raw());
    lab::LabDriver::waitUntil([&]() { return clearedInOnChange && tv.count() == 0; }, 1000, 5);
    LAB_CHECK(ctx, clearedInOnChange && tv.count() == 0,
              "TreeView::clear inside OnChange should fire and leave count=0");

    edCascade.text("go");
    lab::LabDriver::yield(4, 4);
    LAB_CHECK(ctx, cascadeDepth >= 1 && cascadeDepth <= 10 && edCascade.text().rfind("go", 0) == 0,
              "self-mutating OnChange cascade behaved unexpectedly: depth=" + std::to_string(cascadeDepth));

    ctx.noteMetric("lvVirt=100k->0->1 grid0x0=ok tvClearOnChange=ok dupNameErr=ok");
    form->hide();
    ctx.clearForensics();
}

// S4: Specialized C API coverage (RTTI JSON, nested dot-paths, 5 LazArgKind, 64-bit DTP, watchDestroy, DropFiles, TrayIcon, PopupMenu)
LAB_TEST("state_edges/specialized_c_apis", ctx) {
    // 1. laz_export_rtti_json validity & key classes
    std::string rtti = laz::detail::copyStr(LAZ_INVOKE(laz_export_rtti_json));
    while (!rtti.empty() && (rtti.back() == '\n' || rtti.back() == '\r' || rtti.back() == ' ')) {
        rtti.pop_back();
    }
    LAB_CHECK(ctx, rtti.size() > 10000 && rtti.front() == '{' && rtti.back() == '}',
              "laz_export_rtti_json malformed (len=" + std::to_string(rtti.size()) + ")");
    for (const char *cls : {"\"TForm\"", "\"TButton\"", "\"TStringGrid\"", "\"TDateTimePicker\"", "\"TShellTreeView\""}) {
        LAB_CHECK(ctx, rtti.find(cls) != std::string::npos, std::string("RTTI JSON missing class ") + cls);
    }

    // Declare destroyLog BEFORE Owned<Form> so unwind cannot UAF
    std::vector<std::string> destroyLog;

    auto form = laz::Form::createStandalone();
    form->name("S4ApiForm").caption("S4 APIs").bounds(60, 60, 500, 320);
    ctx.attachForm(form->raw());

    // 2. Nested dot-path properties + null intermediate object safety
    auto lbl = form->add<laz::Label>("Nested").bounds(16, 16, 140, 24);
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_str, lbl.raw(), "Font.Name", "Sans") == LAZ_OK, "Font.Name set");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, lbl.raw(), "Font.Size", 13) == LAZ_OK, "Font.Size set");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, lbl.raw(), "Font.Color", 0x004080) == LAZ_OK, "Font.Color set");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, lbl.raw(), "BorderSpacing.Left", 7) == LAZ_OK, "BorderSpacing.Left set");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, lbl.raw(), "Constraints.MinWidth", 60) == LAZ_OK, "Constraints.MinWidth set");
    LAB_CHECK(ctx, lbl.getInt("Font.Size") == 13 && lbl.getInt("BorderSpacing.Left") == 7 &&
                   lbl.getInt("Constraints.MinWidth") == 60, "nested dot-path readback");
    int64_t dummy = 0;
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_get_int, lbl.raw(), "PopupMenu.AutoPopup", &dummy) != LAZ_OK,
              "null intermediate dot-path must fail cleanly");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_prop_set_int, lbl.raw(), "NoSuchObj.SubProp", 1) != LAZ_OK,
              "unknown intermediate dot-path must fail cleanly");

    // 3. laz_call_method with all 5 LazArgKind variants + error cases
    LazHandle clbH = LAZ_INVOKE(laz_create_control, "TCheckListBox", form->raw(), form->raw());
    LAB_CHECK(ctx, clbH != nullptr, "create TCheckListBox");
    LAZ_INVOKE(laz_set_bounds, clbH, 16, 54, 160, 90);
    laz::Strings clbItems(LAZ_INVOKE(laz_prop_get_obj, clbH, "Items"));
    clbItems.add("Item0");
    clbItems.add("Item1");
    LazVal setChkArgs[2] = {
        laz::detail::makeArgInt(1),
        laz::detail::makeArgBool(true)
    };
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, clbH, "SetItemChecked", setChkArgs, 2, nullptr) == LAZ_OK,
              "laz_call_method int+bool");
    LazVal retBool{};
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, clbH, "IsItemChecked", setChkArgs, 1, &retBool) == LAZ_OK &&
                   retBool.kind == LAZ_ARG_BOOL && retBool.v.i == 1, "laz_call_method bool return");

    auto memo = form->add<laz::Memo>().bounds(190, 54, 140, 90);
    LazVal strArg = laz::detail::makeArgStr("AppendedViaCallMethod");
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, memo.raw(), "AppendLine", &strArg, 1, nullptr) == LAZ_OK,
              "laz_call_method str arg");
    LazVal floatAndObj[2] = {
        laz::detail::makeArgFloat(3.14),
        laz::detail::makeArgObj(form->raw())
    };
    LAB_CHECK(ctx, LAZ_INVOKE(laz_call_method, memo.raw(), "NoSuchMethodXYZ", floatAndObj, 2, nullptr) != LAZ_OK,
              "unknown method must return error");

    // 4. DateTimePicker 64-bit timestamps (midday UTC so leap-day off-by-one is always caught!)
    auto dtp = form->add<laz::DateTimePicker>().bounds(16, 158, 180, 26);
    const int64_t tsPre1970  = -303912000LL;  // 1960-05-15 12:00:00 UTC
    const int64_t tsLeap2024 = 1709208000LL;  // 2024-02-29 12:00:00 UTC
    const int64_t tsPost2038 = 4102401600LL;  // 2099-12-31 12:00:00 UTC
    for (int64_t ts : {tsPre1970, tsLeap2024, tsPost2038}) {
        LAZ_INVOKE(laz_dtp_set_unix, dtp.raw(), ts);
        int64_t got = LAZ_INVOKE(laz_dtp_get_unix, dtp.raw());
        // Tight <= 3600s tolerance (guards against leap-day/off-by-one errors while allowing DST edge)
        LAB_CHECK(ctx, std::llabs(got - ts) <= 3600LL,
                  "DateTimePicker 64-bit timestamp mismatch: set=" + std::to_string(ts) +
                  " got=" + std::to_string(got));
    }

    // 5. laz_watch_destroy multiple concurrent observers (stdcall-safe + leak-safe unique_ptr)
    auto container = form->add<laz::Panel>().bounds(210, 158, 160, 80);
    auto child = container.add<laz::Button>("Watched").bounds(8, 8, 80, 26);
    auto registerWatch = [&](LazHandle h, const char *tag) -> bool {
        auto entry = std::make_unique<DestroyLogEntry>(DestroyLogEntry{&destroyLog, tag});
        int32_t rc = LAZ_INVOKE(laz_watch_destroy, h, &DestroyWatchThunk::onDestroy, entry.get());
        if (rc == LAZ_OK) {
            entry.release();
            return true;
        }
        return false;
    };
    LAB_CHECK(ctx, registerWatch(child.raw(), "child-1"), "watch_destroy child-1");
    LAB_CHECK(ctx, registerWatch(child.raw(), "child-2"), "watch_destroy child-2");
    LAB_CHECK(ctx, registerWatch(container.raw(), "parent"), "watch_destroy parent");
    LAZ_INVOKE(laz_free, container.raw());
    LAB_CHECK(ctx, destroyLog.size() == 3,
              "expected 3 destroy observer notifications, got " + std::to_string(destroyLog.size()));

    // 6. laz_on_drop_files registration + TTrayIcon + laz_get_hwnd + non-blocking empty PopupMenu
    form->onDropFiles([](const std::vector<std::string> &) {});
    LazHandle trayH = LAZ_INVOKE(laz_create, "TTrayIcon", form->raw());
    LAB_CHECK(ctx, trayH != nullptr, "TTrayIcon creation failed");
    LAZ_INVOKE(laz_prop_set_str, trayH, "BalloonTitle", "LabTest");
    LAZ_INVOKE(laz_prop_set_str, trayH, "BalloonHint", "Non-blocking balloon check");
    LAZ_INVOKE(laz_tray_show_balloon, trayH);

    form->show();
    lab::LabDriver::yield(4, 4);
    LAB_CHECK(ctx, form->hwnd() != 0, "laz_get_hwnd must return non-zero for shown Form");

    // Empty PopupMenu + null handle safety after show
    LazHandle pmH = LAZ_INVOKE(laz_create, "TPopupMenu", form->raw());
    LAB_CHECK(ctx, pmH != nullptr, "create TPopupMenu");
    LAZ_INVOKE(laz_menu_popup, nullptr, 10, 10);
    LAZ_INVOKE(laz_menu_popup, pmH, 10, 10);
    lab::LabDriver::yield(2, 2);

    ctx.noteMetric("rttiBytes=" + std::to_string(rtti.size()) + " dtp64=ok watchers=3");
    form->hide();
    ctx.clearForensics();
}

// S5: All 4 LFM resource formats: binary TPF0 (valid & corrupt), inherited, inline + TFrame, standard object
LAB_TEST("state_edges/lfm_all_4_resource_formats", ctx) {
    // 1. Binary TPF0 valid stream
    {
        auto bin = buildValidTpf0Form();
        auto f = laz::Form::createStandalone();
        int32_t rc = LAZ_INVOKE(laz_load_lfm_memory, f->raw(), bin.data(), static_cast<int32_t>(bin.size()));
        LAB_CHECK(ctx, rc == LAZ_OK, "valid TPF0 load failed: " + ctx.runtime().lastErrorMessage());
        LAB_CHECK(ctx, f->caption() == "TPF0 Binary Form", "TPF0 caption mismatch: " + f->caption());
        auto btn = f->find<laz::Button>("BtnBin");
        auto lbl = f->find<laz::Label>("LblBin");
        LAB_CHECK(ctx, static_cast<bool>(btn) && btn.caption() == "BinaryOK", "TPF0 child button mismatch");
        LAB_CHECK(ctx, static_cast<bool>(lbl) && lbl.caption() == "Hello-TPF0", "TPF0 child label mismatch");
    }

    // 2. Truncated / corrupted TPF0 binary stream must fail gracefully without crash
    {
        auto bin = buildValidTpf0Form();
        for (size_t cut : {size_t(4), size_t(12), bin.size() / 2}) {
            auto f = laz::Form::createStandalone();
            int32_t rc = LAZ_INVOKE(laz_load_lfm_memory, f->raw(), bin.data(), static_cast<int32_t>(cut));
            LAB_CHECK(ctx, rc != LAZ_OK, "truncated TPF0 (" + std::to_string(cut) + "B) should return error");
        }
        uint8_t badBin[] = {'T', 'P', 'F', '0', 0xFF, 0xFF, 0x7F, 0x01, 0x02};
        auto f = laz::Form::createStandalone();
        int32_t rc = LAZ_INVOKE(laz_load_lfm_memory, f->raw(), badBin, static_cast<int32_t>(sizeof(badBin)));
        LAB_CHECK(ctx, rc != LAZ_OK, "corrupt TPF0 must return error");
    }

    // 3. Text 'inherited' header
    {
        const std::string inh =
            "inherited InheritedForm01: TForm\n"
            "  Caption = 'Inherited Caption'\n"
            "  Width = 300\n"
            "  Height = 180\n"
            "  object BtnInh: TButton\n"
            "    Left = 12\n"
            "    Top = 12\n"
            "    Caption = 'FromInherited'\n"
            "  end\n"
            "end\n";
        auto f = laz::Form::createStandalone();
        LAB_CHECK(ctx, LAZ_INVOKE(laz_load_lfm_memory, f->raw(), inh.data(), static_cast<int32_t>(inh.size())) == LAZ_OK,
                  "inherited LFM load failed: " + ctx.runtime().lastErrorMessage());
        auto btn = f->find<laz::Button>("BtnInh");
        LAB_CHECK(ctx, f->caption() == "Inherited Caption" && static_cast<bool>(btn) && btn.caption() == "FromInherited",
                  "inherited LFM tree/props mismatch");
    }

    // 4. Text 'inline' header + embedded TFrame inside Form + standalone root 'inline' TFrame
    {
        const std::string inl =
            "object HostForm01: TForm\n"
            "  Caption = 'Inline Host'\n"
            "  Width = 360\n"
            "  Height = 200\n"
            "  inline SubFrame01: TFrame\n"
            "    Left = 8\n"
            "    Top = 8\n"
            "    Width = 200\n"
            "    Height = 100\n"
            "    object EdInFrame: TEdit\n"
            "      Left = 8\n"
            "      Top = 8\n"
            "      Text = 'InsideFrame'\n"
            "    end\n"
            "  end\n"
            "end\n";
        auto f = laz::Form::createStandalone();
        LAB_CHECK(ctx, LAZ_INVOKE(laz_load_lfm_memory, f->raw(), inl.data(), static_cast<int32_t>(inl.size())) == LAZ_OK,
                  "inline TFrame LFM load failed: " + ctx.runtime().lastErrorMessage());
        LazHandle frameH = LAZ_INVOKE(laz_find_component, f->raw(), "SubFrame01");
        LAB_CHECK(ctx, frameH != nullptr, "SubFrame01 not found");
        LazHandle edH = LAZ_INVOKE(laz_find_component, frameH, "EdInFrame");
        if (!edH) edH = LAZ_INVOKE(laz_find_component, f->raw(), "EdInFrame");
        LAB_CHECK(ctx, edH != nullptr && laz::Edit(edH).text() == "InsideFrame", "EdInFrame inside inline TFrame mismatch");

        const std::string rootInl =
            "inline StandaloneFrame: TFrame\n"
            "  Width = 180\n"
            "  Height = 90\n"
            "  object LblF: TLabel\n"
            "    Caption = 'RootInline'\n"
            "  end\n"
            "end\n";
        LazHandle standFrame = LAZ_INVOKE(laz_create, "TFrame", f->raw());
        LAB_CHECK(ctx, standFrame != nullptr, "TFrame create failed");
        int32_t rc = LAZ_INVOKE(laz_load_lfm_memory, standFrame, rootInl.data(), static_cast<int32_t>(rootInl.size()));
        LAB_CHECK(ctx, rc == LAZ_OK, "root inline TFrame load failed: " + ctx.runtime().lastErrorMessage());
        LazHandle lblF = LAZ_INVOKE(laz_find_component, standFrame, "LblF");
        LAB_CHECK(ctx, lblF != nullptr && laz::Label(lblF).caption() == "RootInline",
                  "root inline TFrame child LblF caption mismatch");
    }

    ctx.noteMetric("formats=4(TPF0,inherited,inline+TFrame,object) corruptTpf0=4/4");
}

// S6: OS environment quirks (Windows Unicode/IME protocol + WM_THEMECHANGED / WM_SYSCOLORCHANGE)
LAB_TEST("state_edges/os_unicode_ime_and_theme_broadcasts", ctx) {
    auto form = laz::Form::createStandalone();
    form->name("S6EnvForm").caption("S6 OS Quirk Check").bounds(60, 60, 420, 220);
    ctx.attachForm(form->raw());

    auto ed = form->add<laz::Edit>("").name("EdIme").bounds(16, 16, 360, 28);
    auto memo = form->add<laz::Memo>().name("MemoIme").bounds(16, 56, 360, 120);
    form->show();
    lab::LabDriver::yield(6, 6);

#ifdef _WIN32
    HWND fHwnd = reinterpret_cast<HWND>(form->hwnd());
    HWND eHwnd = reinterpret_cast<HWND>(ed.hwnd());
    HWND mHwnd = reinterpret_cast<HWND>(memo.hwnd());
    LAB_CHECK(ctx, fHwnd != nullptr && eHwnd != nullptr && mHwnd != nullptr, "S6 HWNDs must be non-null");

    // 1. Direct Unicode & IME protocol messages (WM_CHAR UTF-16 including surrogate pair + WM_IME_* lifecycle)
    ed.focus();
    lab::LabDriver::yield(2, 2);
    SendMessageW(eHwnd, WM_IME_STARTCOMPOSITION, 0, 0);
    SendMessageW(eHwnd, WM_IME_COMPOSITION, 0, 0);
    SendMessageW(eHwnd, WM_IME_ENDCOMPOSITION, 0, 0);
    SendMessageW(eHwnd, WM_CHAR, 0x6D4B, 1); // '测'
    SendMessageW(eHwnd, WM_CHAR, 0x8BD5, 1); // '试'
    SendMessageW(eHwnd, WM_CHAR, 0xD83D, 1); // 😀 high surrogate
    SendMessageW(eHwnd, WM_CHAR, 0xDE00, 1); // 😀 low surrogate
    SendMessageW(mHwnd, WM_CHAR, 0x4E2D, 1); // '中' into Memo too
    lab::LabDriver::yield(4, 4);
    std::string got = ed.text();
    LAB_CHECK(ctx, got.find("\xE6\xB5\x8B\xE8\xAF\x95") != std::string::npos &&
                   got.find("\xF0\x9F\x98\x80") != std::string::npos,
              "Win32 WM_CHAR CJK+Emoji input not received by Edit: got='" + got + "'");
    LAB_CHECK(ctx, memo.lines().text().find("\xE4\xB8\xAD") != std::string::npos,
              "Win32 WM_CHAR CJK input not received by Memo");

    // 2. Host OS theme/display/session broadcast resilience in both Light & Dark modes
    auto resBefore = lab::sampleResources();
    for (int dark = 0; dark < 2; ++dark) {
        form->applyDarkTheme(dark == 1);
        lab::LabDriver::yield(2, 2);
        SendMessageW(fHwnd, WM_THEMECHANGED, 0, 0);
        SendMessageW(fHwnd, WM_SYSCOLORCHANGE, 0, 0);
        SendMessageW(fHwnd, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"ImmersiveColorSet"));
        SendMessageW(fHwnd, WM_DISPLAYCHANGE, 32, MAKELPARAM(1920, 1080));
        SendMessageW(fHwnd, 0x02B1 /* WM_WTSSESSION_CHANGE */, 0x8 /* WTS_SESSION_UNLOCK */, 1);
        lab::LabDriver::yield(3, 3);
    }
    form->applyDarkTheme(false);
    lab::LabDriver::yield(4, 4);
    auto resAfter = lab::sampleResources();
    LAB_CHECK(ctx, resAfter.gdi - resBefore.gdi <= 12,
              "GDI leak after Windows theme/session broadcasts: " + std::to_string(resBefore.gdi) +
              " -> " + std::to_string(resAfter.gdi));
    ctx.noteMetric("winImeProto=ok(CJK+Emoji) broadcasts=10x gdiDelta=" + std::to_string(resAfter.gdi - resBefore.gdi));
#else
    // POSIX: verify Edit/Memo accept CJK + Emoji text and theme toggle cleanly even without an IME daemon
    ed.focus();
    ed.text("测试😀IME降级安全");
    memo.lines().add("无输入法守护进程安全");
    form->applyDarkTheme(true);
    lab::LabDriver::yield(4, 4);
    form->applyDarkTheme(false);
    lab::LabDriver::yield(4, 4);
    LAB_CHECK(ctx, ed.text() == "测试😀IME降级安全", "POSIX CJK/Emoji text roundtrip");
    ctx.noteMetric("posixImeFallback=ok");
#endif

    form->hide();
    ctx.clearForensics();
}
