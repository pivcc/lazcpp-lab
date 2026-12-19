#include "lazcpp.hpp"

#include <cfenv>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>

#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || (defined(__i386__) && defined(__SSE__))
#define LAB_HAS_MXCSR 1
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <xmmintrin.h>
#endif
#endif

static uint32_t readMxcsrMaskBits() {
#ifdef LAB_HAS_MXCSR
    // Bits 7..12 are IM, DM, ZM, OM, UM, PM exception masks (0x1F80 = all masked)
    return static_cast<uint32_t>(_mm_getcsr()) & 0x1F80u;
#else
    return 0x1F80u;
#endif
}

static bool verifyIeee754Quiet() {
    volatile double zero = 0.0;
    volatile double one = 1.0;
    volatile double neg = -1.0;
    volatile double infVal = one / zero;
    volatile double nan1 = zero / zero;
    volatile double nan2 = std::sqrt(static_cast<double>(neg));
    return std::isinf(static_cast<double>(infVal)) &&
           std::isnan(static_cast<double>(nan1)) &&
           std::isnan(static_cast<double>(nan2));
}

int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--dll") dllPath = argv[++i];
    }

    const int roundBefore = std::fegetround();
    const uint32_t mxcsrBefore = readMxcsrMaskBits();
    if (!verifyIeee754Quiet()) {
        std::cerr << "FAIL: IEEE-754 quiet Inf/NaN broken BEFORE lazcpp load\n";
        return 1;
    }

    try {
        laz::Runtime rt(dllPath);
        auto app = laz::Application::instance().title("probe_fpu_mxcsr").initialize();

        const uint32_t mxcsrAfterInit = readMxcsrMaskBits();
        const int roundAfterInit = std::fegetround();

        auto form = laz::Form::createStandalone();
        form->name("FpuProbeForm").caption("FPU Probe").bounds(40, 40, 320, 180);
        auto pb = form->add<laz::PaintBox>().bounds(10, 10, 120, 80);
        pb.onPaint([&]() {
            auto cv = pb.canvas();
            cv.brush(laz::colorRgb(30, 120, 200)).rectangle(0, 0, 100, 60);
        });
        form->show();
        form->applyDarkTheme(true);
        app.processMessages();
        form->applyDarkTheme(false);
        app.processMessages();
        form->hide();

        const uint32_t mxcsrAfterUi = readMxcsrMaskBits();
        const int roundAfterUi = std::fegetround();

        if (!verifyIeee754Quiet()) {
            std::cerr << "FAIL: IEEE-754 quiet Inf/NaN broken AFTER lazcpp UI\n";
            return 1;
        }
        if (mxcsrAfterInit != 0x1F80u || mxcsrAfterUi != 0x1F80u) {
            std::cerr << "FAIL: MXCSR exception mask unmasked by FPC/LCL! before=0x"
                      << std::hex << mxcsrBefore << " afterInit=0x" << mxcsrAfterInit
                      << " afterUi=0x" << mxcsrAfterUi << std::dec << "\n";
            return 1;
        }
        if (roundAfterInit != roundBefore || roundAfterUi != roundBefore) {
            std::cerr << "FAIL: FPU rounding mode changed: before=" << roundBefore
                      << " afterInit=" << roundAfterInit << " afterUi=" << roundAfterUi << "\n";
            return 1;
        }

        std::cout << "PASS: probe_fpu_mxcsr | mxcsrMask=0x" << std::hex << mxcsrAfterUi
                  << std::dec << " round=" << roundAfterUi << " ieee754=ok\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "FAIL: exception: " << ex.what() << "\n";
        return 2;
    }
}
