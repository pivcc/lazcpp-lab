// Phase 5 Suite 14: Exhaustive RTTI Driver (EX1 Per-Class Leak Spotter + EX2 3,390+ Property Safe-Domain Sweep)
// Runs as an isolated subprocess binary (`lab_exhaustive_rtti`) invoked by run-lab.py or standalone.

#include "core/LabHarness.hpp"
#include "core/LabDriver.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct RttiProp {
    std::string name;
    std::string kind; // bool | int | float | str | enum | set | obj | event
    std::string typeName;
    bool readOnly = false;
    std::vector<std::string> enums;
};

struct RttiClass {
    std::string name;
    std::string parent;
    bool isControl = false;
    bool isWinControl = false;
    std::vector<RttiProp> props;
};

// Minimal zero-dependency parser for laz_export_rtti_json()
struct JsonCursor {
    const std::string &s;
    size_t pos = 0;

    void skipWs() {
        while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\n' || s[pos] == '\r')) ++pos;
    }
    bool consume(char c) {
        skipWs();
        if (pos < s.size() && s[pos] == c) { ++pos; return true; }
        return false;
    }
    bool parseString(std::string &out) {
        skipWs();
        if (pos >= s.size() || s[pos] != '"') return false;
        ++pos;
        out.clear();
        while (pos < s.size()) {
            char c = s[pos++];
            if (c == '"') return true;
            if (c == '\\' && pos < s.size()) {
                char e = s[pos++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    default: out.push_back(e); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }
    bool parseBool(bool &out) {
        skipWs();
        if (s.compare(pos, 4, "true") == 0) { pos += 4; out = true; return true; }
        if (s.compare(pos, 5, "false") == 0) { pos += 5; out = false; return true; }
        return false;
    }
    void skipValue() {
        skipWs();
        if (pos >= s.size()) return;
        char c = s[pos];
        if (c == '"') {
            std::string tmp;
            parseString(tmp);
        } else if (c == '{') {
            ++pos;
            while (pos < s.size() && !consume('}')) {
                size_t before = pos;
                std::string k;
                if (!parseString(k)) break;
                consume(':');
                skipValue();
                consume(',');
                if (pos == before) break;
            }
        } else if (c == '[') {
            ++pos;
            while (pos < s.size() && !consume(']')) {
                size_t before = pos;
                skipValue();
                consume(',');
                if (pos == before) break;
            }
        } else {
            while (pos < s.size() && s[pos] != ',' && s[pos] != '}' && s[pos] != ']' &&
                   s[pos] != ' ' && s[pos] != '\t' && s[pos] != '\n' && s[pos] != '\r') {
                ++pos;
            }
        }
    }
};

std::vector<RttiClass> parseRttiJson(const std::string &json) {
    std::vector<RttiClass> classes;
    JsonCursor cur{json, 0};
    if (!cur.consume('{')) return classes;
    while (cur.pos < json.size() && !cur.consume('}')) {
        std::string key;
        if (!cur.parseString(key)) break;
        cur.consume(':');
        if (key == "classes" && cur.consume('[')) {
            while (cur.pos < json.size() && !cur.consume(']')) {
                if (!cur.consume('{')) break;
                RttiClass rc;
                while (cur.pos < json.size() && !cur.consume('}')) {
                    std::string ck;
                    if (!cur.parseString(ck)) break;
                    cur.consume(':');
                    if (ck == "name") cur.parseString(rc.name);
                    else if (ck == "parent") cur.parseString(rc.parent);
                    else if (ck == "is_control") cur.parseBool(rc.isControl);
                    else if (ck == "is_wincontrol") cur.parseBool(rc.isWinControl);
                    else if (ck == "props" && cur.consume('[')) {
                        while (cur.pos < json.size() && !cur.consume(']')) {
                            if (!cur.consume('{')) break;
                            RttiProp rp;
                            while (cur.pos < json.size() && !cur.consume('}')) {
                                std::string pk;
                                if (!cur.parseString(pk)) break;
                                cur.consume(':');
                                if (pk == "name") cur.parseString(rp.name);
                                else if (pk == "kind") cur.parseString(rp.kind);
                                else if (pk == "type") cur.parseString(rp.typeName);
                                else if (pk == "ro") cur.parseBool(rp.readOnly);
                                else if (pk == "enums" && cur.consume('[')) {
                                    while (cur.pos < json.size() && !cur.consume(']')) {
                                        std::string ev;
                                        if (!cur.parseString(ev)) break;
                                        rp.enums.push_back(std::move(ev));
                                        cur.consume(',');
                                    }
                                } else {
                                    cur.skipValue();
                                }
                                cur.consume(',');
                            }
                            if (!rp.name.empty()) rc.props.push_back(std::move(rp));
                            cur.consume(',');
                        }
                    } else {
                        cur.skipValue();
                    }
                    cur.consume(',');
                }
                if (!rc.name.empty()) classes.push_back(std::move(rc));
                cur.consume(',');
            }
        } else {
            cur.skipValue();
        }
        cur.consume(',');
    }
    return classes;
}

// Mount any registered LCL class onto a clean host Form with required parent container if specialized
struct MountedInstance {
    laz::Owned<laz::Form> hostForm;
    LazHandle obj = nullptr;
    bool skipped = false;
};

MountedInstance createMountedClass(const RttiClass &rc, const lab::TempDirGuard &tmpDir) {
    MountedInstance m;
    // TPairSplitterSide is auto-created and owned internally by TPairSplitter
    if (rc.name == "TPairSplitterSide") {
        m.skipped = true;
        return m;
    }

    if (rc.name == "TForm") {
        m.hostForm = laz::Form::createStandalone();
        m.hostForm->setStr("Position", "poDesigned").bounds(40, 40, 320, 220);
        m.obj = m.hostForm->raw();
        return m;
    }

    m.hostForm = laz::Form::createStandalone();
    m.hostForm->setStr("Position", "poDesigned").bounds(40, 40, 380, 260);
    LazHandle owner = m.hostForm->raw();

    if (rc.name == "TTabSheet") {
        auto pc = m.hostForm->add<laz::PageControl>().bounds(8, 8, 240, 160);
        m.obj = LAZ_INVOKE(laz_pc_add_tab, pc.raw(), "Tab");
    } else if (rc.name == "TPage") {
        LazHandle nb = LAZ_INVOKE(laz_create_control, "TNotebook", owner, owner);
        if (nb) {
            LAZ_INVOKE(laz_set_bounds, nb, 8, 8, 240, 160);
            m.obj = LAZ_INVOKE(laz_create_control, "TPage", owner, nb);
        }
    } else if (rc.name == "TToolButton") {
        auto tb = m.hostForm->add<laz::ToolBar>().align(LAZ_AL_TOP).height(30);
        m.obj = LAZ_INVOKE(laz_toolbar_add_button, tb.raw(), "Btn", 0);
    } else if (rc.name == "TMenuItem") {
        auto mm = laz::MainMenu::create(owner);
        m.obj = LAZ_INVOKE(laz_menu_add_item, mm.raw(), "Item");
        m.hostForm->setObj("Menu", mm.raw());
    } else if (rc.name == "TAction") {
        LazHandle al = LAZ_INVOKE(laz_create, "TActionList", owner);
        m.obj = LAZ_INVOKE(laz_create, "TAction", al ? al : owner);
    } else if (rc.isControl) {
        m.obj = LAZ_INVOKE(laz_create_control, rc.name.c_str(), owner, owner);
        if (m.obj) {
            LAZ_INVOKE(laz_set_bounds, m.obj, 12, 12, 180, 90);
        }
    } else {
        m.obj = LAZ_INVOKE(laz_create, rc.name.c_str(), owner);
    }

    if (m.obj) {
        // Prevent shell controls from scanning OS drives / network shares & prop storage from polluting cwd
        if (rc.name == "TShellTreeView" || rc.name == "TShellListView") {
            LAZ_INVOKE(laz_prop_set_str, m.obj, "Root", tmpDir.utf8().c_str());
        } else if (rc.name == "TFileListBox") {
            LAZ_INVOKE(laz_prop_set_str, m.obj, "Directory", tmpDir.utf8().c_str());
        } else if (rc.name == "TIniPropStorage") {
            LAZ_INVOKE(laz_prop_set_str, m.obj, "IniFileName", lab::toUtf8(tmpDir.child("ex.ini")).c_str());
        } else if (rc.name == "TXMLPropStorage") {
            LAZ_INVOKE(laz_prop_set_str, m.obj, "FileName", lab::toUtf8(tmpDir.child("ex.xml")).c_str());
        } else if (rc.name == "TJSONPropStorage") {
            LAZ_INVOKE(laz_prop_set_str, m.obj, "JSONFileName", lab::toUtf8(tmpDir.child("ex.json")).c_str());
        } else if (rc.name == "TTimer" || rc.name == "TIdleTimer") {
            LAZ_INVOKE(laz_prop_set_int, m.obj, "Enabled", 0);
        } else if (rc.name == "TTrayIcon") {
            LAZ_INVOKE(laz_prop_set_int, m.obj, "Visible", 0);
        }
    }
    return m;
}

// Structural side-effect properties skipped in EX2 automated value sweep (tested by dedicated suites)
bool isSkippedProp(const std::string &cls, const std::string &prop) {
    static const std::set<std::string> kSkip = {
        "Name", "Parent", "Owner", "Visible", "ModalResult", "WindowState",
        "PopupMenu", "Action", "ActionLink", "Icon", "Glyph", "Picture",
        "Images", "SmallImages", "LargeImages", "StateImages", "DisabledImages",
        "HotImages", "TitleImageList", "ActivePage", "PageIndex", "TabIndex",
        "Root", "Directory", "FileName", "IniFileName", "JSONFileName",
        "InitialDir", "DefaultExt", "Filter", "SessionProperties", "StoredValues",
        "Menu", "Font", "ParentFont", "Cursor", "DragCursor", "HelpContext",
        "ActiveControl", "DefaultMonitor", "Position", "FormStyle", "BorderStyle",
        "ShowInTaskBar", "ScrollBars", "Align", "Anchors", "AutoSize",
        "DockSite", "DragKind", "DragMode", "UseDockManager",
        "Handle", "OwnerData", "Active", "Enabled", "ViewStyle",
        "Checked", "State", "ItemIndex", "ColCount", "RowCount", "FixedCols", "FixedRows"
    };
    if (kSkip.count(prop) > 0) return true;
    if (cls == "TPrinterSetupDialog" || cls == "TPrintDialog" || cls == "TPageSetupDialog") return true;
    return false;
}

bool isGeometryProp(const std::string &prop) {
    return prop == "Left" || prop == "Top" || prop == "Width" || prop == "Height" ||
           prop == "ClientWidth" || prop == "ClientHeight" ||
           prop == "ButtonWidth" || prop == "ButtonHeight" || prop == "TabWidth" || prop == "TabHeight";
}

} // namespace

int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    int rounds = 5;
    std::string mode = "all"; // all | ex1 | ex2
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--dll" && i + 1 < argc) dllPath = argv[++i];
        else if (a == "--rounds" && i + 1 < argc) rounds = std::max(2, std::atoi(argv[++i]));
        else if (a == "--mode" && i + 1 < argc) mode = argv[++i];
    }

    try {
        laz::Runtime rt(dllPath);
        auto app = laz::Application::instance();
        app.title("lab_exhaustive_rtti").initialize();

        std::string rttiJson = laz::detail::copyStr(LAZ_INVOKE(laz_export_rtti_json));
        auto classes = parseRttiJson(rttiJson);
        if (classes.size() < 80) {
            std::cerr << "FAIL: parsed too few RTTI classes: " << classes.size() << "\n";
            return 1;
        }

        lab::TempDirGuard tmpDir("lazcpp_lab_ex_rtti");
        int failures = 0;

        // =====================================================================
        // EX1: 104+ Per-Class Create -> Show -> Light/Dark/Light -> Destroy Leak Spotter
        // =====================================================================
        if (mode == "all" || mode == "ex1") {
            std::vector<std::string> culprits;
            int testedClasses = 0;

            for (const auto &rc : classes) {
                // Warmup 1 round to absorb first-time class/font/theme caches
                {
                    auto warm = createMountedClass(rc, tmpDir);
                    if (warm.skipped) continue;
                    if (!warm.obj) {
                        culprits.push_back(rc.name + "(create_failed)");
                        continue;
                    }
                    warm.hostForm->show();
                    lab::LabDriver::yield(1, 0);
                    warm.hostForm->applyDarkTheme(true);
                    warm.hostForm->applyDarkTheme(false);
                    warm.hostForm->hide();
                }
                lab::LabDriver::yield(2, 1);

                auto before = lab::sampleResources();
                bool createFailed = false;
                for (int r = 0; r < rounds; ++r) {
                    auto inst = createMountedClass(rc, tmpDir);
                    if (!inst.obj || !inst.hostForm) {
                        culprits.push_back(rc.name + "(create_failed_round_" + std::to_string(r) + ")");
                        createFailed = true;
                        break;
                    }
                    inst.hostForm->show();
                    lab::LabDriver::yield(1, 0);
                    inst.hostForm->applyDarkTheme(true);
                    inst.hostForm->applyDarkTheme(false);
                    inst.hostForm->hide();
                }
                if (createFailed) continue;
                lab::LabDriver::yield(2, 1);
                auto after = lab::sampleResources();
                ++testedClasses;

                int64_t cbDelta = after.callbacks - before.callbacks;
                if (cbDelta != 0) {
                    culprits.push_back(rc.name + "(cbDelta=" + std::to_string(cbDelta) + ")");
                }
#ifdef _WIN32
                int64_t gdiDelta = after.gdi - before.gdi;
                int64_t userDelta = after.user - before.user;
                // Flag any monotonic leak >= rounds (i.e. >= 1 handle/round)
                if (gdiDelta >= rounds) {
                    culprits.push_back(rc.name + "(GDI+" + std::to_string(gdiDelta) + "/" + std::to_string(rounds) + "r)");
                }
                if (userDelta >= rounds) {
                    culprits.push_back(rc.name + "(USER+" + std::to_string(userDelta) + "/" + std::to_string(rounds) + "r)");
                }
#else
                if (before.fd >= 0 && after.fd >= 0 && (after.fd - before.fd) >= rounds) {
                    culprits.push_back(rc.name + "(FD+" + std::to_string(after.fd - before.fd) + "/" + std::to_string(rounds) + "r)");
                }
#endif
            }

            if (culprits.empty()) {
                std::cout << "[PASS ] exhaustive_rtti/EX1_per_class_leak_spotter | classes=" << testedClasses
                          << " rounds=" << rounds << " leaks=0\n" << std::flush;
            } else {
                std::ostringstream oss;
                for (size_t i = 0; i < culprits.size(); ++i) {
                    if (i) oss << ", ";
                    oss << culprits[i];
                }
                std::cout << "[FAIL ] exhaustive_rtti/EX1_per_class_leak_spotter | classes=" << testedClasses
                          << " rounds=" << rounds << " culprits=[" << oss.str() << "]\n" << std::flush;
                ++failures;
            }
        }

        // =====================================================================
        // EX2: 3,390+ Published Properties Safe-Domain Read-Write-Readback Sweep
        // =====================================================================
        if (mode == "all" || mode == "ex2") {
            int64_t propsRead = 0;
            int64_t propsWritten = 0;
            int64_t classesSwept = 0;
            std::vector<std::string> ex2CreateFailures;

            for (const auto &rc : classes) {
                auto inst = createMountedClass(rc, tmpDir);
                if (inst.skipped) continue;
                if (!inst.obj) {
                    ex2CreateFailures.push_back(rc.name);
                    continue;
                }
                ++classesSwept;

                for (const auto &rp : rc.props) {
                    if (rp.kind == "event" || rp.kind == "obj") continue;
                    // Always verify read does not crash
                    if (rp.kind == "int" || rp.kind == "bool") {
                        int64_t orig = 0;
                        if (LAZ_INVOKE(laz_prop_get_int, inst.obj, rp.name.c_str(), &orig) == LAZ_OK) {
                            ++propsRead;
                            if (!rp.readOnly && !isSkippedProp(rc.name, rp.name)) {
                                bool anyWriteOk = false;
                                if (rp.kind == "bool") {
                                    if (LAZ_INVOKE(laz_prop_set_int, inst.obj, rp.name.c_str(), orig ? 0 : 1) == LAZ_OK) anyWriteOk = true;
                                    int64_t rb = 0;
                                    (void)LAZ_INVOKE(laz_prop_get_int, inst.obj, rp.name.c_str(), &rb);
                                    if (LAZ_INVOKE(laz_prop_set_int, inst.obj, rp.name.c_str(), orig) == LAZ_OK) anyWriteOk = true;
                                } else if (isGeometryProp(rp.name)) {
                                    for (int64_t v : {-100, 0, 1, 200, 2000}) {
                                        if (LAZ_INVOKE(laz_prop_set_int, inst.obj, rp.name.c_str(), v) == LAZ_OK) anyWriteOk = true;
                                    }
                                    int64_t rb = 0;
                                    (void)LAZ_INVOKE(laz_prop_get_int, inst.obj, rp.name.c_str(), &rb);
                                    if (LAZ_INVOKE(laz_prop_set_int, inst.obj, rp.name.c_str(), orig) == LAZ_OK) anyWriteOk = true;
                                } else {
                                    for (int64_t v : {0, 1, 16}) {
                                        if (LAZ_INVOKE(laz_prop_set_int, inst.obj, rp.name.c_str(), v) == LAZ_OK) anyWriteOk = true;
                                    }
                                    int64_t rb = 0;
                                    (void)LAZ_INVOKE(laz_prop_get_int, inst.obj, rp.name.c_str(), &rb);
                                    if (LAZ_INVOKE(laz_prop_set_int, inst.obj, rp.name.c_str(), orig) == LAZ_OK) anyWriteOk = true;
                                }
                                if (anyWriteOk) ++propsWritten;
                            }
                        }
                    } else if (rp.kind == "float") {
                        double orig = 0.0;
                        if (LAZ_INVOKE(laz_prop_get_float, inst.obj, rp.name.c_str(), &orig) == LAZ_OK) {
                            ++propsRead;
                            if (!rp.readOnly && !isSkippedProp(rc.name, rp.name)) {
                                bool anyWriteOk = false;
                                for (double v : {0.0, 1.5, 42.25}) {
                                    if (LAZ_INVOKE(laz_prop_set_float, inst.obj, rp.name.c_str(), v) == LAZ_OK) anyWriteOk = true;
                                }
                                double rb = 0.0;
                                (void)LAZ_INVOKE(laz_prop_get_float, inst.obj, rp.name.c_str(), &rb);
                                if (LAZ_INVOKE(laz_prop_set_float, inst.obj, rp.name.c_str(), orig) == LAZ_OK) anyWriteOk = true;
                                if (anyWriteOk) ++propsWritten;
                            }
                        }
                    } else if (rp.kind == "enum") {
                        std::string orig = laz::detail::copyStr(LAZ_INVOKE(laz_prop_get_str, inst.obj, rp.name.c_str()));
                        ++propsRead;
                        if (!rp.readOnly && !isSkippedProp(rc.name, rp.name) && !rp.enums.empty()) {
                            bool anyWriteOk = false;
                            if (LAZ_INVOKE(laz_prop_set_str, inst.obj, rp.name.c_str(), rp.enums.front().c_str()) == LAZ_OK) anyWriteOk = true;
                            if (LAZ_INVOKE(laz_prop_set_str, inst.obj, rp.name.c_str(), rp.enums.back().c_str()) == LAZ_OK) anyWriteOk = true;
                            (void)LAZ_INVOKE(laz_prop_get_str, inst.obj, rp.name.c_str());
                            if (!orig.empty() && LAZ_INVOKE(laz_prop_set_str, inst.obj, rp.name.c_str(), orig.c_str()) == LAZ_OK) anyWriteOk = true;
                            if (anyWriteOk) ++propsWritten;
                        }
                    } else if (rp.kind == "str") {
                        std::string orig = laz::detail::copyStr(LAZ_INVOKE(laz_prop_get_str, inst.obj, rp.name.c_str()));
                        ++propsRead;
                        if (!rp.readOnly && !isSkippedProp(rc.name, rp.name)) {
                            bool anyWriteOk = false;
                            if (LAZ_INVOKE(laz_prop_set_str, inst.obj, rp.name.c_str(), "") == LAZ_OK) anyWriteOk = true;
                            if (LAZ_INVOKE(laz_prop_set_str, inst.obj, rp.name.c_str(), "EX2_ASCII") == LAZ_OK) anyWriteOk = true;
                            if (LAZ_INVOKE(laz_prop_set_str, inst.obj, rp.name.c_str(), "中文😀") == LAZ_OK) anyWriteOk = true;
                            (void)LAZ_INVOKE(laz_prop_get_str, inst.obj, rp.name.c_str());
                            if (LAZ_INVOKE(laz_prop_set_str, inst.obj, rp.name.c_str(), orig.c_str()) == LAZ_OK) anyWriteOk = true;
                            if (anyWriteOk) ++propsWritten;
                        }
                    } else if (rp.kind == "set") {
                        (void)LAZ_INVOKE(laz_prop_get_str, inst.obj, rp.name.c_str());
                        ++propsRead;
                    }
                }
                // Font.Size safe domain on controls
                if (rc.isControl) {
                    int64_t origSz = 0;
                    if (LAZ_INVOKE(laz_prop_get_int, inst.obj, "Font.Size", &origSz) == LAZ_OK) {
                        for (int64_t sz : {0, 1, 9, 24, 72}) {
                            LAZ_INVOKE(laz_prop_set_int, inst.obj, "Font.Size", sz);
                        }
                        LAZ_INVOKE(laz_prop_set_int, inst.obj, "Font.Size", origSz);
                    }
                }
                rt.clearError();
            }

            if (ex2CreateFailures.empty() && propsRead >= 2000 && propsWritten >= 800) {
                std::cout << "[PASS ] exhaustive_rtti/EX2_all_props_safe_domain_sweep | classes=" << classesSwept
                          << " read=" << propsRead << " written=" << propsWritten << "\n" << std::flush;
            } else {
                std::cout << "[FAIL ] exhaustive_rtti/EX2_all_props_safe_domain_sweep | createFail="
                          << ex2CreateFailures.size() << " read=" << propsRead
                          << " written=" << propsWritten << "\n" << std::flush;
                ++failures;
            }
        }

        int64_t cbFinal = laz::Runtime::activeCallbackCount();
        if (cbFinal != 0) {
            std::cerr << "FAIL: activeCallbackCount=" << cbFinal << " after exhaustive_rtti\n";
            ++failures;
        }
        return failures == 0 ? 0 : 1;
    } catch (const std::exception &ex) {
        std::cerr << "FATAL: " << ex.what() << "\n";
        return 2;
    }
}
