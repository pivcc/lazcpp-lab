// Coverage-guided libFuzzer target for binary TPF0 DefineBinaryProperty deserialization paths.
// Wraps mutated bytes in valid TPF0 object streams targeting TImageList, TTreeView, TListView,
// TCheckListBox, TImage.Picture.Data, TForm.Icon.Data, TBitBtn.Glyph.Data, TSpeedButton.Glyph.Data,
// and TActionList/TImageList binary streams (which text .lfm fuzzing rarely reaches).

#include "lazcpp.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

struct FuzzBinState {
    std::unique_ptr<laz::Runtime> rt;
};

FuzzBinState &state() {
    static FuzzBinState s;
    return s;
}

void earlyTeardown() {
    // Registered via std::atexit() AFTER initialize() so Runtime tears down before Qt5/widgetset globals.
    state().rt.reset();
}

void ensureInit() {
    auto &s = state();
    if (!s.rt) {
        s.rt.reset(new laz::Runtime());
        laz::Application::instance().title("lazcpp_fuzz_lfm_bin").initialize();
        std::atexit(earlyTeardown);
    }
}

void appendStr(std::vector<uint8_t> &out, const char *s) {
    out.insert(out.end(), reinterpret_cast<const uint8_t *>(s),
               reinterpret_cast<const uint8_t *>(s) + std::strlen(s));
}

void appendShortStr(std::vector<uint8_t> &out, const char *s) {
    size_t n = std::min<size_t>(std::strlen(s), 255);
    out.push_back(static_cast<uint8_t>(n));
    out.insert(out.end(), reinterpret_cast<const uint8_t *>(s),
               reinterpret_cast<const uint8_t *>(s) + n);
}

void appendU32LE(std::vector<uint8_t> &out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

void appendBinaryProp(std::vector<uint8_t> &out, const char *propName,
                      const uint8_t *payload, size_t payloadLen) {
    // TPF0 vaBinary = 0x0A followed by 32-bit LE length and raw bytes
    appendShortStr(out, propName);
    out.push_back(0x0Au); // vaBinary
    appendU32LE(out, static_cast<uint32_t>(payloadLen));
    out.insert(out.end(), payload, payload + payloadLen);
}

struct TargetSpec {
    const char *cls;
    const char *prop;
    const char *picClass; // non-null wraps payload in TPicture.ReadData shortstring class header
};

// Covers the major LCL DefineBinaryProperty parsers reachable via TPF0 loading.
static const TargetSpec kTargets[] = {
    {"TImageList",    "Bitmap",       nullptr},
    {"TTreeView",     "Items.Data",   nullptr},
    {"TListView",     "Items.Data",   nullptr},
    {"TCheckListBox", "Items.Data",   nullptr},
    {"TCheckGroup",   "Items.Data",   nullptr},
    {"TForm",         "Icon.Data",    nullptr},
    {"TBitBtn",       "Glyph.Data",   nullptr},
    {"TSpeedButton",  "Glyph.Data",   nullptr},
    {"TImage",        "Picture.Data", "TPortableNetworkGraphic"},
    {"TImage",        "Picture.Data", "TBitmap"},
    {"TImage",        "Picture.Data", "TIcon"},
    {"TImage",        "Picture.Data", "TICNSIcon"},
    {"TImage",        "Picture.Data", "TCursorImage"},
    {"TImage",        "Picture.Data", "TTiffImage"},
    {"TImage",        "Picture.Data", "TGIFImage"},
    {"TImage",        "Picture.Data", "TPixmap"},
    {"TImage",        "Picture.Data", "TJpegImage"},
    {"TImage",        "Picture.Data", "TPortableAnyMapGraphic"},
    {"TImage",        "Picture.Data", nullptr},
};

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
    if (!data || size < 2 || size > 16384) {
        return 0;
    }
    try {
        ensureInit();
    } catch (...) {
        std::abort();
    }

    const uint8_t sel = data[0];
    const uint8_t *body = data + 1;
    const size_t bodyLen = size - 1;
    const TargetSpec &tgt = kTargets[sel % (sizeof(kTargets) / sizeof(kTargets[0]))];
    const bool isFormProp = (std::strcmp(tgt.cls, "TForm") == 0);
    const bool rawMode = (sel & 0x80u) != 0;

    std::vector<uint8_t> payload;
    payload.reserve(bodyLen + 64);
    if (!rawMode && tgt.picClass != nullptr) {
        // TPicture.ReadData reads ShortString class name followed by image bytes
        appendShortStr(payload, tgt.picClass);
    } else if (!rawMode && std::strcmp(tgt.cls, "TImageList") == 0) {
        // TCustomImageList.ReadData expects 'IL' magic when starting fresh
        payload.push_back('I');
        payload.push_back('L');
    }
    payload.insert(payload.end(), body, body + bodyLen);

    std::vector<uint8_t> tpf0;
    tpf0.reserve(payload.size() + 128);
    appendStr(tpf0, "TPF0");
    appendShortStr(tpf0, "TForm");
    appendShortStr(tpf0, "F");
    if (isFormProp) {
        appendBinaryProp(tpf0, tgt.prop, payload.data(), payload.size());
        tpf0.push_back(0x00u); // end props of F
        tpf0.push_back(0x00u); // end children of F
    } else {
        tpf0.push_back(0x00u); // end props of F
        // Child component with binary property
        appendShortStr(tpf0, tgt.cls);
        appendShortStr(tpf0, "C");
        appendBinaryProp(tpf0, tgt.prop, payload.data(), payload.size());
        tpf0.push_back(0x00u); // end props of C
        tpf0.push_back(0x00u); // end children of C
        tpf0.push_back(0x00u); // end children of F
    }

    const int64_t cbBefore = laz::Runtime::activeCallbackCount();
    LAZ_INVOKE0(laz_clear_error);
    auto form = laz::Form::createStandalone();
    if (!form) {
        return 0;
    }
    (void)LAZ_INVOKE(laz_load_lfm_memory, form->raw(), tpf0.data(),
                     static_cast<int32_t>(tpf0.size()));
    form.reset();
    if (laz::Runtime::activeCallbackCount() != cbBefore) {
        std::abort();
    }
    return 0;
}
