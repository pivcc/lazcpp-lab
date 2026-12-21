// Local extreme fuzz target: coverage-guided libFuzzer for FPC/LCL image codecs via laz_image_load_file.
// Targets PNG, JPEG, BMP, ICO, GIF, XPM, PNM, TGA, TIFF readers (plus spoofed extensions).

#include "lazcpp.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace {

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

void ensureInit() {
    auto &s = state();
    if (!s.rt) {
        s.rt.reset(new laz::Runtime());
        laz::Application::instance().title("lazcpp_fuzz_img").initialize();
        s.form = laz::Form::createStandalone();
        s.img = LAZ_INVOKE(laz_create_control, "TImage", s.form->raw(), s.form->raw());
        if (!s.img) {
            std::abort();
        }
        std::error_code ec;
        std::filesystem::path base = "/dev/shm";
        if (!std::filesystem::is_directory(base, ec)) {
            base = std::filesystem::temp_directory_path(ec);
        }
        s.tmpDir = base / ("laz_fuzz_img_" + std::to_string(reinterpret_cast<uintptr_t>(&s)));
        std::filesystem::create_directories(s.tmpDir, ec);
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
        ".png", ".jpg", ".bmp", ".ico", ".gif", ".xpm", ".pnm", ".tga", ".tif"
    };
    const uint8_t sel = data[0];
    const char *ext = kExts[sel % (sizeof(kExts) / sizeof(kExts[0]))];
    const bool spoof = (sel & 0x80u) != 0;

    std::filesystem::path fp = s.tmpDir / (std::string("f") + ext);
    {
        std::ofstream ofs(fp, std::ios::binary | std::ios::trunc);
        ofs.write(reinterpret_cast<const char *>(data + 1), static_cast<std::streamsize>(size - 1));
    }

    const int64_t cbBefore = laz::Runtime::activeCallbackCount();
    LAZ_INVOKE0(laz_clear_error);
    std::string p = fp.string();
    int32_t rc = LAZ_INVOKE(laz_image_load_file, s.img, p.c_str());

    if (rc == LAZ_OK) {
        // Touch dimensions & trigger picture handle access to catch lazy-decode bugs
        LazHandle pic = LAZ_INVOKE(laz_prop_get_obj, s.img, "Picture");
        if (pic) {
            int64_t w = 0, h = 0;
            (void)LAZ_INVOKE(laz_prop_get_int, pic, "Width", &w);
            (void)LAZ_INVOKE(laz_prop_get_int, pic, "Height", &h);
            // Sanity: loaded image must never report negative dimensions
            if (w < 0 || h < 0) {
                std::fprintf(stderr, "INVALID IMAGE DIM: ext=%s w=%lld h=%lld\n",
                             ext, static_cast<long long>(w), static_cast<long long>(h));
                std::abort();
            }
        }
    }

    // Occasionally reset TImage to catch destructor / decoder cleanup bugs
    if (spoof || (++s.counter % 256 == 0)) {
        LAZ_INVOKE(laz_free, s.img);
        s.img = LAZ_INVOKE(laz_create_control, "TImage", s.form->raw(), s.form->raw());
        if (!s.img) {
            std::abort();
        }
    }

    if (laz::Runtime::activeCallbackCount() != cbBefore) {
        std::abort();
    }
    return 0;
}
