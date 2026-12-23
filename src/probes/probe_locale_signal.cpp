#include "lazcpp.hpp"

#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#ifndef _WIN32
#include <signal.h>
#endif

static bool checkCNumericFormat(std::string &gotOut) {
    char buf[32] = {};
    std::snprintf(buf, sizeof(buf), "%.2f", 3.14);
    gotOut = buf;
    char *endPtr = nullptr;
    double parsed = std::strtod("3.14", &endPtr);
    return (gotOut == "3.14") && endPtr != nullptr && (*endPtr == '\0') &&
           (std::fabs(parsed - 3.14) < 1e-9);
}

int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--dll") dllPath = argv[++i];
    }

#ifndef _WIN32
    // Verify FPC/LCL initialization does not clobber caller's SIGPIPE=SIG_IGN
    struct sigaction saIgn{};
    saIgn.sa_handler = SIG_IGN;
    sigemptyset(&saIgn.sa_mask);
    sigaction(SIGPIPE, &saIgn, nullptr);
#endif

    // Standard C/C++ processes begin in the "C" locale regardless of LC_ALL/LANG env vars.
    std::string fmtBefore;
    if (!checkCNumericFormat(fmtBefore)) {
        std::cerr << "FAIL: initial C numeric locale unexpected: got '" << fmtBefore << "'\n";
        return 1;
    }

    try {
        laz::Runtime rt(dllPath);
        auto app = laz::Application::instance().title("probe_locale_signal").initialize();

        auto form = laz::Form::createStandalone();
        form->name("LocaleProbeForm").caption("Locale Probe").bounds(40, 40, 260, 140);
        form->show();
        app.processMessages();
        form->hide();

        // Float RTTI & .lfm decimal-separator round-trip check under active locale env.
        // TFloatSpinEdit is in feature `ext` (absent in `minimal` preset); skip gracefully if missing.
        std::string floatCheck = "skipped(minimal)";
        LazHandle fseH = LAZ_INVOKE(laz_create_control, "TFloatSpinEdit", form->raw(), form->raw());
        if (fseH) {
            LAZ_INVOKE(laz_set_bounds, fseH, 10, 10, 120, 26);
            if (LAZ_INVOKE(laz_prop_set_float, fseH, "MinValue", 0.0) != LAZ_OK ||
                LAZ_INVOKE(laz_prop_set_float, fseH, "MaxValue", 100.0) != LAZ_OK ||
                LAZ_INVOKE(laz_prop_set_float, fseH, "Increment", 0.25) != LAZ_OK ||
                LAZ_INVOKE(laz_prop_set_float, fseH, "Value", 3.14) != LAZ_OK) {
                std::cerr << "FAIL: FloatSpinEdit RTTI float set failed: " << rt.lastErrorMessage() << "\n";
                return 1;
            }
            double rttiVal = 0.0;
            if (LAZ_INVOKE(laz_prop_get_float, fseH, "Value", &rttiVal) != LAZ_OK ||
                std::fabs(rttiVal - 3.14) > 1e-6) {
                std::cerr << "FAIL: FloatSpinEdit RTTI float round-trip drifted: got " << rttiVal << "\n";
                return 1;
            }
            auto lfmForm = laz::Form::createStandalone();
            const std::string lfm =
                "object LocaleLfm: TForm\n"
                "  Width = 200\n"
                "  Height = 100\n"
                "  object FseLfm: TFloatSpinEdit\n"
                "    Left = 8\n"
                "    Top = 8\n"
                "    Width = 100\n"
                "    Height = 24\n"
                "    MaxValue = 100\n"
                "    Value = 3.14\n"
                "  end\n"
                "end\n";
            if (!lfmForm->loadFromMemory(lfm.data(), static_cast<int32_t>(lfm.size()))) {
                std::cerr << "FAIL: .lfm float Value=3.14 load failed: " << rt.lastErrorMessage() << "\n";
                return 1;
            }
            LazHandle fseLfm = LAZ_INVOKE(laz_find_component, lfmForm->raw(), "FseLfm");
            double lfmVal = 0.0;
            if (!fseLfm || LAZ_INVOKE(laz_prop_get_float, fseLfm, "Value", &lfmVal) != LAZ_OK ||
                std::fabs(lfmVal - 3.14) > 1e-6) {
                std::cerr << "FAIL: .lfm float round-trip drifted: got " << lfmVal << "\n";
                return 1;
            }
            lfmForm.reset();
            floatCheck = "ok";
        } else {
            LAZ_INVOKE0(laz_clear_error);
        }

        std::string fmtAfter;
        bool numericOk = checkCNumericFormat(fmtAfter);
        const char *numLoc = std::setlocale(LC_NUMERIC, nullptr);
        std::string locStr = numLoc ? numLoc : "<null>";

        bool sigOk = true;
#ifndef _WIN32
        struct sigaction saCur{};
        if (sigaction(SIGPIPE, nullptr, &saCur) == 0) {
            sigOk = (saCur.sa_handler == SIG_IGN);
        }
#endif

        if (!numericOk) {
            std::cerr << "FAIL: LC_NUMERIC hijacked after lazcpp init! snprintf(3.14)='"
                      << fmtAfter << "' LC_NUMERIC='" << locStr << "'\n";
            return 1;
        }
        if (!sigOk) {
            std::cerr << "FAIL: SIGPIPE=SIG_IGN overwritten by FPC/LCL initialization!\n";
            return 1;
        }

        std::cout << "PASS: probe_locale_signal | LC_NUMERIC='" << locStr
                  << "' snprintf='" << fmtAfter << "' floatRoundTrip=" << floatCheck << " sigpipe=ok\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "FAIL: exception: " << ex.what() << "\n";
        return 2;
    }
}
