// Local extreme fuzz target: coverage-guided libFuzzer for FPC/LCL image codecs via laz_image_load_file.
// Targets PNG, JPEG, BMP, ICO, GIF, XPM, PNM, TGA, TIFF readers (plus spoofed extensions)
// and triggers lazy decoding / rendering paths via TImage repaint & draw property toggles.

#include "lazcpp.hpp"

#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace {

constexpr int64_t kMaxSafeRenderDim = 4096;

uint16_t readU16LE(const uint8_t *p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}
uint32_t readU32LE(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint32_t readU32BE(const uint8_t *p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

// Pre-check common container headers because TPicture.Width/Height are public
// (not published RTTI) and are not readable through laz_prop_get_int.
bool isSafeContainerDim(const uint8_t *buf, size_t len, const char *ext) {
    if (len >= 24 && std::memcmp(buf, "\x89PNG\r\n\x1a\n", 8) == 0 &&
        std::memcmp(buf + 12, "IHDR", 4) == 0) {
        return readU32BE(buf + 16) <= kMaxSafeRenderDim &&
               readU32BE(buf + 20) <= kMaxSafeRenderDim;
    }
    if (len >= 26 && buf[0] == 'B' && buf[1] == 'M') {
        int32_t w = static_cast<int32_t>(readU32LE(buf + 18));
        int32_t h = static_cast<int32_t>(readU32LE(buf + 22));
        if (w < 0 || h == INT32_MIN) return false;
        int32_t ah = (h < 0) ? -h : h;
        return w <= kMaxSafeRenderDim && ah <= kMaxSafeRenderDim;
    }
    if (len >= 10 && (std::memcmp(buf, "GIF87a", 6) == 0 || std::memcmp(buf, "GIF89a", 6) == 0)) {
        return readU16LE(buf + 6) <= kMaxSafeRenderDim &&
               readU16LE(buf + 8) <= kMaxSafeRenderDim;
    }
    if (len >= 12 && std::memcmp(buf, "qoif", 4) == 0) {
        return readU32BE(buf + 4) <= kMaxSafeRenderDim &&
               readU32BE(buf + 8) <= kMaxSafeRenderDim;
    }
    if (len >= 22 && std::memcmp(buf, "8BPS", 4) == 0) {
        return readU32BE(buf + 14) <= kMaxSafeRenderDim &&
               readU32BE(buf + 18) <= kMaxSafeRenderDim;
    }
    if (len >= 16 && buf[0] == 0x0A) { // PCX
        int32_t x0 = readU16LE(buf + 4), y0 = readU16LE(buf + 6);
        int32_t x1 = readU16LE(buf + 8), y1 = readU16LE(buf + 10);
        return (x1 - x0) <= kMaxSafeRenderDim && (y1 - y0) <= kMaxSafeRenderDim;
    }
    if (len >= 18 && ext && std::strcmp(ext, ".tga") == 0) { // TGA header when extension is .tga
        if (readU16LE(buf + 12) > kMaxSafeRenderDim || readU16LE(buf + 14) > kMaxSafeRenderDim) {
            return false;
        }
    }
    return true;
}

struct FuzzImgState {
    std::unique_ptr<laz::Runtime> rt;
    laz::Owned<laz::Form> form;
    LazHandle img = nullptr;
    std::filesystem::path tmpDir;
    uint64_t counter = 0;
};

FuzzImgState &state() {
    static FuzzImgState s;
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
    // Run LIFO before dlopen'd libQt5Gui/widgetset atexit destructors.
    auto &s = state();
    s.img = nullptr;
    s.form.reset();
    s.rt.reset();
    cleanupTmpDir();
}

LazHandle createImg(laz::Form &form) {
    LazHandle img = LAZ_INVOKE(laz_create_control, "TImage", form.raw(), form.raw());
    if (!img) std::abort();
    LAZ_INVOKE(laz_set_bounds, img, 0, 0, 128, 128);
    return img;
}

void ensureInit() {
    auto &s = state();
    if (!s.rt) {
        s.rt.reset(new laz::Runtime());
        laz::Application::instance().title("lazcpp_fuzz_img").initialize();
        s.form = laz::Form::createStandalone();
        s.form->setStr("Position", "poDesigned").bounds(0, 0, 128, 128);
        s.img = createImg(*s.form);
        s.form->show();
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
        s.tmpDir = base / ("laz_fuzz_img_" + std::to_string(pid) + "_" +
                           std::to_string(reinterpret_cast<uintptr_t>(&s)));
        std::filesystem::create_directories(s.tmpDir, ec);
        std::atexit(earlyTeardown);
    }
}

void exerciseRenderOracle(LazHandle img, uint8_t sel, bool safeDim) {
    // Exercise TImage display modes & real paint cycle to trigger lazy decode,
    // scaling, masking, and alpha compositing on the active widgetset canvas.
    // Note: TPicture.Width/Height are public (not published), so ResolvePropPathEx
    // cannot read them; safeDim uses container-header pre-checks above.
    if (!safeDim) return;

    LAZ_INVOKE(laz_prop_set_int, img, "Stretch", (sel & 0x01u) ? 1 : 0);
    LAZ_INVOKE(laz_prop_set_int, img, "Proportional", (sel & 0x02u) ? 1 : 0);
    LAZ_INVOKE(laz_prop_set_int, img, "Center", (sel & 0x04u) ? 1 : 0);
    LAZ_INVOKE(laz_prop_set_int, img, "Transparent", (sel & 0x08u) ? 1 : 0);
    LAZ_INVOKE(laz_repaint, img);
    if ((sel & 0x10u) != 0) {
        laz::Application::instance().processMessages();
    }
    // Touch Canvas.Pen after repaint (special-cased in ResolvePropPathEx) to exercise bitmap realization
    (void)LAZ_INVOKE(laz_prop_get_obj, img, "Canvas.Pen");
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
    if (!data || size < 2 || size > 32768) {
        return 0;
    }
    try {
        ensureInit();
    } catch (...) {
        std::abort();
    }

    auto &s = state();
    static const char *kExts[] = {
        ".png", ".jpg", ".bmp", ".ico", ".cur", ".icns", ".gif", ".xpm",
        ".pnm", ".ppm", ".pgm", ".pbm", ".tga", ".tif", ".pcx", ".psd",
        ".hdr", ".qoi", ".webp", ".xwd"
    };
    constexpr size_t kExtCount = sizeof(kExts) / sizeof(kExts[0]);
    const uint8_t sel = data[0];
    const bool spoof = (sel & 0x80u) != 0;
    const bool reload = (sel & 0x40u) != 0;
    const bool resetImg = (sel & 0x20u) != 0;
    // When spoof is set, pick a different extension to exercise mismatched extension/magic handling
    const size_t extIdx = sel % kExtCount;
    const char *ext = kExts[spoof ? ((extIdx + 1 + (sel >> 3) % (kExtCount - 1)) % kExtCount) : extIdx];

    std::filesystem::path fp = s.tmpDir / (std::string("f") + ext);
    {
        std::ofstream ofs(fp, std::ios::binary | std::ios::trunc);
        if (!ofs) return 0;
        ofs.write(reinterpret_cast<const char *>(data + 1), static_cast<std::streamsize>(size - 1));
        ofs.flush();
        if (!ofs) return 0;
    }

    const int64_t cbBefore = laz::Runtime::activeCallbackCount();
    LAZ_INVOKE0(laz_clear_error);
    std::string p = fp.string();
    int32_t rc = LAZ_INVOKE(laz_image_load_file, s.img, p.c_str());

    const bool safeDim = isSafeContainerDim(data + 1, size - 1, ext);
    if (rc == LAZ_OK) {
        exerciseRenderOracle(s.img, sel, safeDim);
        if (reload) {
            // Re-load onto the same TImage to exercise graphic replacement & buffer reuse
            if (LAZ_INVOKE(laz_image_load_file, s.img, p.c_str()) == LAZ_OK) {
                exerciseRenderOracle(s.img, static_cast<uint8_t>(sel ^ 0x0Fu), safeDim);
            }
        }
    }

    // Occasionally reset TImage to catch destructor / decoder cleanup bugs
    if (resetImg || (++s.counter % 256 == 0)) {
        LAZ_INVOKE(laz_free, s.img);
        s.img = createImg(*s.form);
    }

    if (laz::Runtime::activeCallbackCount() != cbBefore) {
        std::abort();
    }
    return 0;
}
