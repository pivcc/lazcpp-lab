// Local extreme fuzz target: coverage-guided libFuzzer for universal RTTI property engine & method dispatch.
// Exercises real exported RTTI property paths across complex LCL widgets (incl. TSynEdit/TChart/TLazLedGauge if present).

#include "lazcpp.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace {

struct WidgetRec {
    LazHandle h = nullptr;
    std::string cls;
};

struct FuzzRttiState {
    std::unique_ptr<laz::Runtime> rt;
    laz::Owned<laz::Form> form;
    std::vector<WidgetRec> widgets;
    std::vector<std::string> propPool;
    uint64_t iter = 0;
};

FuzzRttiState &state() {
    static FuzzRttiState s;
    return s;
}

void buildWidgets(FuzzRttiState &s) {
    s.widgets.clear();
    s.form = laz::Form::createStandalone();
    s.form->bounds(20, 20, 480, 320);

    static const char *kClasses[] = {
        "TButton", "TEdit", "TMemo", "TLabel", "TCheckBox", "TListBox", "TComboBox",
        "TPanel", "TScrollBox", "TSplitter", "TProgressBar", "TTrackBar", "TStringGrid",
        "TTreeView", "TListView", "TSpinEdit", "TFloatSpinEdit", "TPageControl",
        "TDateTimePicker", "TCalendar", "TMaskEdit", "TSynEdit", "TChart", "TLazLedGauge"
    };
    s.widgets.push_back({s.form->raw(), "TForm"});
    for (const char *cls : kClasses) {
        LazHandle h = LAZ_INVOKE(laz_create_control, cls, s.form->raw(), s.form->raw());
        if (h) {
            LAZ_INVOKE(laz_set_bounds, h, 8, 8, 180, 90);
            s.widgets.push_back({h, cls});
        }
    }
}

void ensureInit() {
    auto &s = state();
    if (!s.rt) {
        s.rt.reset(new laz::Runtime());
        laz::Application::instance().title("lazcpp_fuzz_rtti").initialize();
        s.propPool = {
            "Caption", "Text", "Name", "Hint", "Width", "Height", "Left", "Top",
            "ClientWidth", "ClientHeight", "Color", "Visible", "Enabled", "TabOrder",
            "TabStop", "Align", "BorderStyle", "ScrollBars", "WordWrap", "ReadOnly",
            "MaxLength", "PasswordChar", "CharCase", "BiDiMode", "Font.Size", "Font.Name",
            "Font.Color", "Constraints.MinWidth", "Constraints.MaxWidth",
            "Constraints.MinHeight", "Constraints.MaxHeight", "BorderSpacing.Around",
            "ColCount", "RowCount", "FixedCols", "FixedRows", "DefaultColWidth",
            "DefaultRowHeight", "Position", "Min", "Max", "Value", "Increment",
            "ViewStyle", "MultiSelect", "ItemIndex", "DropDownCount", "Sorted",
            "Cursor", "Tag", "AlphaBlend", "AlphaBlendValue", "WindowState",
            "KeyPreview", "ShowHint", "ParentFont", "ParentColor", "DoubleBuffered",
            "Anchors", "Font.Style", "BorderIcons", "Options", "Title", "SeriesCount",
            "NonExistentProp", "Font.NonExistent", "a.b.c.d.e", "", "Caption\0Hidden"
        };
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
    if (s.widgets.empty()) return 0;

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
        const char *prop = s.propPool[pIdx % s.propPool.size()].c_str();
        // Occasionally use raw fuzzed property path
        std::string rawProp;
        if ((op & 0x80u) != 0 && pos < size) {
            size_t n = std::min<size_t>(argByte % 32, size - pos);
            rawProp.assign(reinterpret_cast<const char *>(data + pos), n);
            pos += n;
            prop = rawProp.c_str();
        }

        switch (op & 0x0Fu) {
            case 0: { // set_int with extreme values
                static const int64_t kExtInts[] = {
                    0, 1, -1, 10, -100, 32767, -32768, 65535, 16384,
                    std::numeric_limits<int32_t>::max(), std::numeric_limits<int32_t>::min(),
                    std::numeric_limits<int64_t>::max(), std::numeric_limits<int64_t>::min()
                };
                int64_t val = (argByte < 13) ? kExtInts[argByte] : static_cast<int64_t>(static_cast<int8_t>(argByte));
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
                size_t avail = std::min<size_t>(argByte % 64, size - pos);
                std::string str = decodeStr(data + pos, avail, argByte);
                pos += avail;
                (void)LAZ_INVOKE(laz_prop_set_str, w.h, prop, str.c_str());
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
                    static const int32_t kCoords[] = {0, 1, -1, -32000, 100, 2000, 16384, -50};
                    int32_t l = kCoords[argByte & 7];
                    int32_t t = kCoords[(argByte >> 3) & 7];
                    int32_t wd = kCoords[(wIdx) & 7];
                    int32_t ht = kCoords[(pIdx) & 7];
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
                // Skip BeginUpdate without EndUpdate to avoid wedging widget state
                if (std::strcmp(m, "BeginUpdate") == 0) {
                    (void)LAZ_INVOKE(laz_call_method, w.h, "BeginUpdate", nullptr, 0, &ret);
                    (void)LAZ_INVOKE(laz_call_method, w.h, "EndUpdate", nullptr, 0, &ret);
                } else {
                    (void)LAZ_INVOKE(laz_call_method, w.h, m, (argByte & 1) ? &arg : nullptr, (argByte & 1) ? 1 : 0, &ret);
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
            default: {
                if (w.cls == "TPageControl") {
                    if (LAZ_INVOKE(laz_pc_page_count, w.h) < 5) {
                        (void)LAZ_INVOKE(laz_pc_add_tab, w.h, "Tab");
                    }
                    LAZ_INVOKE(laz_pc_set_active_index, w.h, static_cast<int8_t>(argByte));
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
