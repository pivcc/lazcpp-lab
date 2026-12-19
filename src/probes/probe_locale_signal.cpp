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
                  << "' snprintf='" << fmtAfter << "' sigpipe=ok\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "FAIL: exception: " << ex.what() << "\n";
        return 2;
    }
}
