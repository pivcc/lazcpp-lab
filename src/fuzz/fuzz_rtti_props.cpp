// Local extreme fuzz target: coverage-guided libFuzzer for universal RTTI property engine & method dispatch.
// Dynamically discovers all registered LCL classes and published properties via laz_export_rtti_json(),
// with cross-widget property writes, method dispatch, and periodic destroy/re-create chaos.

#include "lazcpp.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace {

struct RttiPropInfo {
    std::string name;
    std::string kind;
    std::vector<std::string> enums;
};

struct RttiClassInfo {
    std::string name;
    bool isControl = false;
    std::vector<RttiPropInfo> props;
};

struct WidgetRec {
    LazHandle h = nullptr;
    std::string cls;
    std::vector<RttiPropInfo> props;
};

std::string asciiLower(const std::string &in) {
    std::string out = in;
    for (char &ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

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

std::vector<RttiClassInfo> parseRttiJson(const char *raw) {
    std::vector<RttiClassInfo> classes;
    if (!raw || !*raw) return classes;
    std::string json(raw);
    JsonCursor cur{json, 0};
    if (!cur.consume('{')) return classes;
    while (cur.pos < json.size() && !cur.consume('}')) {
        size_t before = cur.pos;
        std::string key;
        if (!cur.parseString(key)) break;
        cur.consume(':');
        if (key == "classes" && cur.consume('[')) {
            while (cur.pos < json.size() && !cur.consume(']')) {
                size_t cb = cur.pos;
                if (!cur.consume('{')) break;
                RttiClassInfo rc;
                while (cur.pos < json.size() && !cur.consume('}')) {
                    size_t fb = cur.pos;
                    std::string ck;
                    if (!cur.parseString(ck)) break;
                    cur.consume(':');
                    if (ck == "name") cur.parseString(rc.name);
                    else if (ck == "is_control") {
                        if (!cur.parseBool(rc.isControl)) cur.skipValue();
                    }
                    else if (ck == "props" && cur.consume('[')) {
                        while (cur.pos < json.size() && !cur.consume(']')) {
                            size_t pb = cur.pos;
                            if (!cur.consume('{')) break;
                            RttiPropInfo rp;
                            while (cur.pos < json.size() && !cur.consume('}')) {
                                size_t pfb = cur.pos;
                                std::string pk;
                                if (!cur.parseString(pk)) break;
                                cur.consume(':');
                                if (pk == "name") cur.parseString(rp.name);
                                else if (pk == "kind") cur.parseString(rp.kind);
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
                                if (cur.pos == pfb) break;
                            }
                            if (!rp.name.empty() && rp.kind != "event") rc.props.push_back(std::move(rp));
                            cur.consume(',');
                            if (cur.pos == pb) break;
                        }
                    } else {
                        cur.skipValue();
                    }
                    cur.consume(',');
                    if (cur.pos == fb) break;
                }
                if (!rc.name.empty()) classes.push_back(std::move(rc));
                cur.consume(',');
                if (cur.pos == cb) break;
            }
        } else {
            cur.skipValue();
        }
        cur.consume(',');
        if (cur.pos == before) break;
    }
    return classes;
}

bool isUnsafeClass(const std::string &cls) {
    // Skip classes owned internally by another control or that trigger blocking OS print dialogs
    return cls == "TPairSplitterSide" ||
           cls == "TPrinterSetupDialog" ||
           cls == "TPrintDialog" ||
           cls == "TPageSetupDialog";
}

bool isUnsafeProp(const std::string &prop) {
    // Case-insensitive skip list for properties that block modally, mutate ownership graphs, or scan OS filesystems
    static const std::set<std::string> kSkipAnySeg = {
        "modalresult", "root", "directory", "filename",
        "inifilename", "jsonfilename", "initialdir", "activecontrol",
        "defaultmonitor", "sessionproperties", "storedvalues",
        "handle", "ownerdata"
    };
    static const std::set<std::string> kSkipRootOnly = {
        "name", "parent", "owner", "menu", "popupmenu", "action", "actionlink"
    };
    const std::string low = asciiLower(prop);
    size_t start = 0;
    size_t segIdx = 0;
    while (start <= low.size()) {
        const size_t dot = low.find('.', start);
        const std::string seg = (dot == std::string::npos) ? low.substr(start) : low.substr(start, dot - start);
        if (kSkipAnySeg.count(seg) > 0) return true;
        if (segIdx == 0 && kSkipRootOnly.count(seg) > 0) return true;
        if (dot == std::string::npos) break;
        start = dot + 1;
        ++segIdx;
    }
    return false;
}

struct FuzzRttiState {
    std::unique_ptr<laz::Runtime> rt;
    laz::Owned<laz::Form> form;
    std::vector<RttiClassInfo> classCatalog;
    std::vector<WidgetRec> widgets;
    std::vector<std::string> propPool;
    std::filesystem::path tmpDir;
    uint64_t iter = 0;
};

FuzzRttiState &state() {
    static FuzzRttiState s;
    return s;
}

void cleanupTmpDir() {
    std::error_code ec;
    auto &dir = state().tmpDir;
    if (!dir.empty()) {
        std::filesystem::remove_all(dir, ec);
        dir.clear();
    }
}

void earlyTeardown() {
    // Registered via std::atexit() AFTER laz::Application::initialize() so glibc
    // runs this LIFO before dlopen'd libQt5Gui/widgetset atexit destructors.
    auto &s = state();
    s.widgets.clear();
    s.form.reset();
    s.rt.reset();
    cleanupTmpDir();
}

void sanitizeWidget(const RttiClassInfo &ci, LazHandle h, const std::filesystem::path &tmpDir) {
    std::string dir = tmpDir.string();
    if (ci.name == "TShellTreeView" || ci.name == "TShellListView") {
        LAZ_INVOKE(laz_prop_set_str, h, "Root", dir.c_str());
    } else if (ci.name == "TFileListBox") {
        LAZ_INVOKE(laz_prop_set_str, h, "Directory", dir.c_str());
    } else if (ci.name == "TIniPropStorage") {
        std::string f = (tmpDir / "rtti.ini").string();
        LAZ_INVOKE(laz_prop_set_str, h, "IniFileName", f.c_str());
    } else if (ci.name == "TXMLPropStorage") {
        std::string f = (tmpDir / "rtti.xml").string();
        LAZ_INVOKE(laz_prop_set_str, h, "FileName", f.c_str());
    } else if (ci.name == "TJSONPropStorage") {
        std::string f = (tmpDir / "rtti.json").string();
        LAZ_INVOKE(laz_prop_set_str, h, "JSONFileName", f.c_str());
    } else if (ci.name == "TTimer" || ci.name == "TIdleTimer") {
        LAZ_INVOKE(laz_prop_set_int, h, "Enabled", 0);
    } else if (ci.name == "TTrayIcon") {
        LAZ_INVOKE(laz_prop_set_int, h, "Visible", 0);
    }
}

void buildWidgets(FuzzRttiState &s) {
    s.widgets.clear();
    s.form = laz::Form::createStandalone();
    s.form->bounds(20, 20, 480, 320);
    LazHandle owner = s.form->raw();

    // Always keep TForm at index 0 for corpus stability
    std::vector<RttiPropInfo> formProps;
    for (const auto &ci : s.classCatalog) {
        if (ci.name == "TForm") {
            formProps = ci.props;
            break;
        }
    }
    s.widgets.push_back({owner, "TForm", std::move(formProps)});

    LazHandle pcHost = nullptr;
    LazHandle nbHost = nullptr;
    LazHandle tbHost = nullptr;
    LazHandle mmHost = nullptr;
    LazHandle alHost = nullptr;

    for (const auto &ci : s.classCatalog) {
        if (ci.name == "TForm" || isUnsafeClass(ci.name)) continue;
        LazHandle h = nullptr;
        if (ci.name == "TTabSheet") {
            if (!pcHost) {
                pcHost = LAZ_INVOKE(laz_create_control, "TPageControl", owner, owner);
                if (pcHost) LAZ_INVOKE(laz_set_bounds, pcHost, 8, 8, 180, 90);
            }
            if (pcHost) h = LAZ_INVOKE(laz_pc_add_tab, pcHost, "Tab");
        } else if (ci.name == "TPage") {
            if (!nbHost) {
                nbHost = LAZ_INVOKE(laz_create_control, "TNotebook", owner, owner);
                if (nbHost) LAZ_INVOKE(laz_set_bounds, nbHost, 8, 8, 180, 90);
            }
            if (nbHost) h = LAZ_INVOKE(laz_create_control, "TPage", owner, nbHost);
        } else if (ci.name == "TToolButton") {
            if (!tbHost) tbHost = LAZ_INVOKE(laz_create_control, "TToolBar", owner, owner);
            if (tbHost) h = LAZ_INVOKE(laz_toolbar_add_button, tbHost, "Btn", 0);
        } else if (ci.name == "TMenuItem") {
            if (!mmHost) mmHost = LAZ_INVOKE(laz_create, "TMainMenu", owner);
            if (mmHost) h = LAZ_INVOKE(laz_menu_add_item, mmHost, "Item");
        } else if (ci.name == "TAction") {
            if (!alHost) alHost = LAZ_INVOKE(laz_create, "TActionList", owner);
            h = LAZ_INVOKE(laz_create, "TAction", alHost ? alHost : owner);
        } else if (ci.isControl) {
            h = LAZ_INVOKE(laz_create_control, ci.name.c_str(), owner, owner);
            if (h) LAZ_INVOKE(laz_set_bounds, h, 8, 8, 180, 90);
        } else {
            h = LAZ_INVOKE(laz_create, ci.name.c_str(), owner);
        }

        if (h) {
            sanitizeWidget(ci, h, s.tmpDir);
            s.widgets.push_back({h, ci.name, ci.props});
        }
    }
}

void ensureInit() {
    auto &s = state();
    if (!s.rt) {
        s.rt.reset(new laz::Runtime());
        laz::Application::instance().title("lazcpp_fuzz_rtti").initialize();

        std::error_code ec;
        std::filesystem::path base = "/dev/shm";
        if (!std::filesystem::is_directory(base, ec)) {
            base = std::filesystem::temp_directory_path(ec);
        }
#ifdef _WIN32
        const unsigned long pid = static_cast<unsigned long>(_getpid());
#else
        const unsigned long pid = static_cast<unsigned long>(getpid());
#endif
        s.tmpDir = base / ("laz_fuzz_rtti_" + std::to_string(pid) + "_" +
                           std::to_string(reinterpret_cast<uintptr_t>(&s)));
        std::filesystem::create_directories(s.tmpDir, ec);
        std::atexit(earlyTeardown);

        // Dynamically load full registered class/property catalog from laz_export_rtti_json()
        const char *rttiJson = LAZ_INVOKE0(laz_export_rtti_json);
        s.classCatalog = parseRttiJson(rttiJson);

        // Build global deduplicated property pool (nested sub-props + all exported props + edge probes)
        std::set<std::string> seen;
        auto addProp = [&](const std::string &p) {
            if (seen.insert(p).second) s.propPool.push_back(p);
        };
        static const char *kSeedProps[] = {
            "Caption", "Text", "Hint", "Width", "Height", "Left", "Top",
            "ClientWidth", "ClientHeight", "Color", "Visible", "Enabled", "TabOrder",
            "TabStop", "Align", "BorderStyle", "ScrollBars", "WordWrap", "ReadOnly",
            "MaxLength", "PasswordChar", "CharCase", "BiDiMode", "Font.Size", "Font.Name",
            "Font.Color", "Font.Style", "Constraints.MinWidth", "Constraints.MaxWidth",
            "Constraints.MinHeight", "Constraints.MaxHeight", "BorderSpacing.Around",
            "ColCount", "RowCount", "FixedCols", "FixedRows", "Position", "Min", "Max",
            "Value", "Increment", "ViewStyle", "MultiSelect", "ItemIndex", "Sorted",
            "Cursor", "Tag", "AlphaBlend", "AlphaBlendValue", "WindowState",
            "KeyPreview", "ShowHint", "ParentFont", "ParentColor", "DoubleBuffered",
            "Anchors", "BorderIcons", "Options", "Title", "SeriesCount"
        };
        for (const char *p : kSeedProps) addProp(p);

        for (const auto &ci : s.classCatalog) {
            if (isUnsafeClass(ci.name)) continue;
            for (const auto &rp : ci.props) {
                if (!isUnsafeProp(rp.name)) addProp(rp.name);
            }
        }
        // Negative / malformed property path probes
        addProp("NonExistentProp");
        addProp("Font.NonExistent");
        addProp("a.b.c.d.e");
        addProp("");

        // Fallback if runtime exported no classes
        if (s.classCatalog.empty()) {
            static const char *kFallback[] = {
                "TButton", "TEdit", "TMemo", "TLabel", "TCheckBox", "TListBox", "TComboBox",
                "TPanel", "TScrollBox", "TSplitter", "TProgressBar", "TTrackBar", "TStringGrid",
                "TTreeView", "TListView", "TSpinEdit", "TFloatSpinEdit", "TPageControl",
                "TDateTimePicker", "TCalendar", "TMaskEdit", "TSynEdit", "TChart", "TLazLedGauge"
            };
            for (const char *cls : kFallback) {
                RttiClassInfo ci;
                ci.name = cls;
                ci.isControl = true;
                s.classCatalog.push_back(std::move(ci));
            }
        }

        buildWidgets(s);
    }
}

std::string decodeStr(const uint8_t *data, size_t len, uint8_t mode) {
    switch (mode % 8) {
        case 0: return std::string(reinterpret_cast<const char *>(data), len);
        case 1: return "";
        case 2: return "\xFF\xFE\x80\xC0\xAFinvalid"; // invalid UTF-8
        case 3: return "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7"; // ZWJ emoji
        case 4: return "\xE2\x80\xAE" "RTL_" "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9"; // bidi Arabic
        case 5: return std::string(4096, 'A');
        case 6: return "alNoSuchEnum";
        default: {
            std::string out(reinterpret_cast<const char *>(data), len);
            if (!out.empty()) out[out.size() / 2] = '\0';
            return out;
        }
    }
}

} // namespace

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    try {
        ensureInit();
    } catch (...) {
        std::abort();
    }
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (!data || size < 4 || size > 4096) {
        return 0;
    }
    try {
        ensureInit();
    } catch (...) {
        std::abort();
    }

    auto &s = state();
    if (s.widgets.empty() || s.propPool.empty()) return 0;

    const int64_t cbBefore = laz::Runtime::activeCallbackCount();
    LAZ_INVOKE0(laz_clear_error);

    size_t pos = 0;
    int ops = 0;
    while (pos + 4 <= size && ops < 12) {
        uint8_t wIdx = data[pos++];
        uint8_t pIdx = data[pos++];
        uint8_t op = data[pos++];
        uint8_t argByte = data[pos++];

        auto &w = s.widgets[wIdx % s.widgets.size()];
        const char *prop = nullptr;
        const RttiPropInfo *ownedProp = nullptr;
        std::string rawProp;

        if ((op & 0x80u) != 0 && pos < size) {
            // Raw fuzzed property path
            size_t n = std::min<size_t>(argByte % 32, size - pos);
            rawProp.assign(reinterpret_cast<const char *>(data + pos), n);
            pos += n;
            prop = rawProp.c_str();
        } else if ((op & 0x40u) != 0 && !w.props.empty()) {
            // Widget-owned property (high hit rate across all 3,390+ exported properties)
            const auto &rp = w.props[pIdx % w.props.size()];
            if (!isUnsafeProp(rp.name)) {
                ownedProp = &rp;
                prop = rp.name.c_str();
            } else {
                prop = s.propPool[pIdx % s.propPool.size()].c_str();
            }
        } else {
            // Cross-widget property pool probe (catches type/class dispatch assumptions)
            prop = s.propPool[pIdx % s.propPool.size()].c_str();
        }

        // Enforce case-insensitive safety guards across all modes (including raw fuzzed paths)
        const std::string propLow = asciiLower(prop);
        if (isUnsafeProp(prop)) {
            ++ops;
            continue;
        }
        if ((w.cls == "TTimer" || w.cls == "TIdleTimer") && propLow == "enabled") {
            ++ops;
            continue;
        }
        if (w.cls == "TTrayIcon" && propLow == "visible") {
            ++ops;
            continue;
        }

        switch (op & 0x0Fu) {
            case 0: { // set_int with extreme values
                static const int64_t kExtInts[] = {
                    0, 1, -1, 10, -100, 32767, -32768, 65535, 16384,
                    std::numeric_limits<int32_t>::max(), std::numeric_limits<int32_t>::min(),
                    std::numeric_limits<int64_t>::max(), std::numeric_limits<int64_t>::min()
                };
                int64_t val = (argByte < 13) ? kExtInts[argByte] : static_cast<int64_t>(static_cast<int8_t>(argByte));
                // Clamp geometry writes inside LCL's 16-bit Smallint TLMMove range
                // to avoid deliberate ELayoutException (Position range overflow).
                if (propLow == "left" || propLow == "top" || propLow == "width" || propLow == "height" ||
                    propLow == "clientwidth" || propLow == "clientheight" ||
                    propLow.find("boundsrect") != std::string::npos) {
                    val = std::clamp<int64_t>(val, -8000, 8000);
                }
                (void)LAZ_INVOKE(laz_prop_set_int, w.h, prop, val);
                break;
            }
            case 1: {
                int64_t out = 0;
                (void)LAZ_INVOKE(laz_prop_get_int, w.h, prop, &out);
                break;
            }
            case 2: { // set_float including NaN / Inf / -Inf / subnormal
                static const double kExtFlt[] = {
                    0.0, -0.0, 1.5, -1.5, 1e300, -1e300,
                    std::numeric_limits<double>::quiet_NaN(),
                    std::numeric_limits<double>::infinity(),
                    -std::numeric_limits<double>::infinity(),
                    std::numeric_limits<double>::denorm_min()
                };
                double val = kExtFlt[argByte % 10];
                (void)LAZ_INVOKE(laz_prop_set_float, w.h, prop, val);
                break;
            }
            case 3: {
                double out = 0.0;
                (void)LAZ_INVOKE(laz_prop_get_float, w.h, prop, &out);
                break;
            }
            case 4: {
                if (ownedProp && !ownedProp->enums.empty() && (argByte & 1) == 0) {
                    const std::string &ev = ownedProp->enums[(argByte >> 1) % ownedProp->enums.size()];
                    (void)LAZ_INVOKE(laz_prop_set_str, w.h, prop, ev.c_str());
                } else {
                    const uint8_t strMode = (ownedProp && !ownedProp->enums.empty())
                                                ? static_cast<uint8_t>(argByte >> 1)
                                                : argByte;
                    size_t avail = std::min<size_t>(argByte % 64, size - pos);
                    std::string str = decodeStr(data + pos, avail, strMode);
                    pos += avail;
                    (void)LAZ_INVOKE(laz_prop_set_str, w.h, prop, str.c_str());
                }
                break;
            }
            case 5: {
                (void)LAZ_INVOKE(laz_prop_get_str, w.h, prop);
                break;
            }
            case 6: {
                (void)LAZ_INVOKE(laz_prop_get_obj, w.h, prop);
                break;
            }
            case 7: {
                (void)LAZ_INVOKE(laz_prop_exists, w.h, prop);
                break;
            }
            case 8: { // Extreme bounds (skip huge sizes on TForm to avoid OOM in X11 backing store)
                if (w.cls != "TForm") {
                    // Stay within LCL's 16-bit Smallint TLMMove range (avoid ELayoutException).
                    static const int32_t kCoords[] = {0, 1, -1, -4000, 100, 2000, 4000, -50};
                    int32_t l = kCoords[argByte & 7];
                    int32_t t = kCoords[(argByte >> 3) & 7];
                    int32_t wd = kCoords[wIdx & 7];
                    int32_t ht = kCoords[pIdx & 7];
                    LAZ_INVOKE(laz_set_bounds, w.h, l, t, wd, ht);
                }
                break;
            }
            case 9: {
                LazVal ret{};
                LazVal arg{};
                arg.kind = LAZ_ARG_INT;
                arg.v.i = static_cast<int8_t>(argByte);
                static const char *kMethods[] = {
                    "Clear", "SelectAll", "Undo", "CopyToClipboard", "ResetPeak",
                    "Invalidate", "Refresh", "BeginUpdate", "EndUpdate", "NoSuchMethod"
                };
                const char *m = kMethods[argByte % 10];
                if (std::strcmp(m, "BeginUpdate") == 0) {
                    (void)LAZ_INVOKE(laz_call_method, w.h, "BeginUpdate", nullptr, 0, &ret);
                    (void)LAZ_INVOKE(laz_call_method, w.h, "EndUpdate", nullptr, 0, &ret);
                } else {
                    const bool passArg = ((argByte >> 4) & 1) != 0;
                    (void)LAZ_INVOKE(laz_call_method, w.h, m, passArg ? &arg : nullptr, passArg ? 1 : 0, &ret);
                }
                break;
            }
            case 10: {
                if (w.cls == "TStringGrid") {
                    int32_t c = static_cast<int8_t>(argByte);
                    int32_t r = static_cast<int8_t>(pIdx);
                    LAZ_INVOKE(laz_grid_set_cell, w.h, c, r, "fuzz");
                    (void)LAZ_INVOKE(laz_grid_get_cell, w.h, c, r);
                } else if (w.cls == "TTreeView") {
                    if (LAZ_INVOKE(laz_tree_count, w.h) > 32) {
                        LAZ_INVOKE(laz_tree_clear, w.h);
                    } else {
                        (void)LAZ_INVOKE(laz_tree_add_root, w.h, "n\xF0\x9F\x98\x80");
                    }
                } else if (w.cls == "TListView") {
                    if (LAZ_INVOKE(laz_lv_count, w.h) > 32) {
                        LAZ_INVOKE(laz_lv_clear, w.h);
                    } else {
                        LazHandle it = LAZ_INVOKE(laz_lv_add_item, w.h, "lv");
                        if (it) LAZ_INVOKE(laz_lv_item_add_sub, it, "sub");
                    }
                }
                break;
            }
            case 11: {
                if (w.cls == "TListBox" || w.cls == "TMemo" || w.cls == "TComboBox") {
                    LazHandle strs = LAZ_INVOKE(laz_prop_get_obj, w.h, w.cls == "TMemo" ? "Lines" : "Items");
                    if (strs) {
                        if (LAZ_INVOKE(laz_strings_count, strs) > 32) {
                            LAZ_INVOKE(laz_strings_clear, strs);
                        } else {
                            (void)LAZ_INVOKE(laz_strings_add, strs, "s");
                        }
                    }
                }
                break;
            }
            case 12: {
                if (w.cls == "TPageControl") {
                    if (LAZ_INVOKE(laz_pc_page_count, w.h) < 5) {
                        (void)LAZ_INVOKE(laz_pc_add_tab, w.h, "Tab");
                    }
                    LAZ_INVOKE(laz_pc_set_active_index, w.h, static_cast<int8_t>(argByte));
                }
                break;
            }
            case 13: { // Safe cross-widget object property write test
                if (propLow == "font") {
                    auto &src = s.widgets[argByte % s.widgets.size()];
                    LazHandle objVal = LAZ_INVOKE(laz_prop_get_obj, src.h, "Font");
                    if (objVal) {
                        (void)LAZ_INVOKE(laz_prop_set_obj, w.h, prop, objVal);
                    }
                }
                break;
            }
            default: {
                // Safe destroy/recreate chaos on a single ephemeral control
                if (wIdx % 2 == 0) {
                    const auto &ci = s.classCatalog[argByte % s.classCatalog.size()];
                    if (ci.isControl && ci.name != "TForm" && !isUnsafeClass(ci.name) &&
                        ci.name != "TTabSheet" && ci.name != "TPage" && ci.name != "TToolButton") {
                        LazHandle tmp = LAZ_INVOKE(laz_create_control, ci.name.c_str(), s.form->raw(), s.form->raw());
                        if (tmp) {
                            sanitizeWidget(ci, tmp, s.tmpDir);
                            LAZ_INVOKE(laz_set_bounds, tmp, 0, 0, 64, 32);
                            LAZ_INVOKE(laz_free, tmp);
                        }
                    }
                }
                break;
            }
        }
        ++ops;
    }

    // Periodically rebuild the widget pool so deferred-destroy / destructor paths are exercised
    if (++s.iter % 500 == 0) {
        s.widgets.clear();
        s.form.reset();
        laz::Application::instance().processMessages();
        buildWidgets(s);
    }

    if (laz::Runtime::activeCallbackCount() != cbBefore) {
        std::abort();
    }
    return 0;
}
