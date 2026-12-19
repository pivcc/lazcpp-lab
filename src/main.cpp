#include "core/LabHarness.hpp"
#include "core/AbiCoverage.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

static void printUsage() {
    std::cout
        << "Usage: lazcpp_lab [options]\n"
        << "  --filter <glob[,glob...]>   Run matching tests (e.g. 'reftest/*', 'contracts/*,abi/*')\n"
        << "  --suite <name>              Alias for --filter '<name>/*' (or 'all')\n"
        << "  --cycles <N>                Loop count for soak/theme cycles (default: 20)\n"
        << "  --artifacts <dir>           Output dir for Reftest PNGs & failure forensics\n"
        << "  --report-json <path>        Write JSON test report\n"
        << "  --junit <path>              Write JUnit XML report\n"
        << "  --dll <path>                Explicit lazcpp shared library path (dynamic mode)\n"
        << "  --list                      List all registered test cases\n";
}

int main(int argc, char **argv) {
    lab::LabConfig cfg;
    cfg.sourceDir = LAZCPP_LAB_SOURCE_DIR;
    const char *dllPath = nullptr;
    bool listOnly = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-h" || a == "--help") {
            printUsage();
            return 0;
        } else if (a == "--list") {
            listOnly = true;
        } else if ((a == "--filter" || a == "--suite") && i + 1 < argc) {
            cfg.filter = argv[++i];
        } else if (a == "--cycles" && i + 1 < argc) {
            cfg.cycles = std::max(1, std::atoi(argv[++i]));
        } else if ((a == "--artifacts" || a == "--inspect") && i + 1 < argc) {
            cfg.artifactsDir = argv[++i];
        } else if (a == "--report-json" && i + 1 < argc) {
            cfg.reportJsonPath = argv[++i];
        } else if (a == "--junit" && i + 1 < argc) {
            cfg.junitXmlPath = argv[++i];
        } else if (a == "--dll" && i + 1 < argc) {
            dllPath = argv[++i];
        } else {
            std::cerr << "Unknown option: " << a << "\n";
            printUsage();
            return 2;
        }
    }

    auto &reg = lab::testRegistry();
    if (listOnly) {
        for (const auto &t : reg) {
            if (lab::matchesFilterList(cfg.filter, t.name)) {
                std::cout << t.name << "\n";
            }
        }
        return 0;
    }

    try {
        laz::Runtime rt(dllPath);
        auto app = laz::Application::instance();
        app.title("lazcpp-lab").initialize();

        std::string verStr = rt.versionString();
        std::cout << "=== lazcpp-lab | Runtime: " << verStr
                  << " | ABI=" << rt.abiVersion()
                  << " | filter=" << cfg.filter
                  << " | cycles=" << cfg.cycles << " ===\n" << std::flush;

        std::vector<lab::CaseResult> results;
        int passed = 0, failed = 0, xfailed = 0;

        for (const auto &entry : reg) {
            if (!lab::matchesFilterList(cfg.filter, entry.name)) continue;

            lab::CaseResult r;
            r.name = entry.name;
            auto t0 = std::chrono::steady_clock::now();
            lab::TestContext ctx(entry.name, cfg, rt);

            int64_t cbBefore = laz::Runtime::activeCallbackCount();
            rt.clearError();
            laz::Runtime::setExceptionHandler(nullptr);

            try {
                entry.fn(ctx);
                ctx.clearForensics();
                rt.clearError();
                int64_t cbAfter = laz::Runtime::activeCallbackCount();
                if (cbAfter != cbBefore) {
                    ctx.fail("CallbackBox leak: before=" + std::to_string(cbBefore) +
                             " after=" + std::to_string(cbAfter));
                }
                r.status = lab::CaseStatus::Pass;
                ++passed;
            } catch (const lab::XFailSignal &xf) {
                r.status = lab::CaseStatus::XFail;
                r.message = xf.what();
                ++xfailed;
            } catch (const lab::FailSignal &fe) {
                r.status = lab::CaseStatus::Fail;
                r.message = fe.what();
                ++failed;
            } catch (const std::exception &ex) {
                r.status = lab::CaseStatus::Fail;
                r.message = std::string("unhandled std::exception: ") + ex.what();
                ++failed;
            } catch (...) {
                r.status = lab::CaseStatus::Fail;
                r.message = "unhandled unknown C++ exception";
                ++failed;
            }

            laz::Runtime::setExceptionHandler(nullptr);
            auto t1 = std::chrono::steady_clock::now();
            r.elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
            r.metrics = ctx.metrics();

            const char *tag = (r.status == lab::CaseStatus::Pass) ? "PASS " :
                              (r.status == lab::CaseStatus::Fail) ? "FAIL " : "XFAIL";
            std::cout << "[" << tag << "] " << r.name << " (" << r.elapsedMs << " ms)";
            if (!r.metrics.empty()) std::cout << " | " << r.metrics;
            if (!r.message.empty()) std::cout << " -> " << r.message;
            std::cout << "\n" << std::flush;

            results.push_back(std::move(r));
        }

        if (!cfg.reportJsonPath.empty()) {
            lab::writeJsonReport(cfg.reportJsonPath, verStr, results);
        }
        if (!cfg.junitXmlPath.empty()) {
            lab::writeJunitReport(cfg.junitXmlPath, results);
        }
        lab::cov::Registry::instance().flushToEnvDir("lazcpp_lab");

        std::cout << "=== Summary: " << passed << " passed, " << failed
                  << " failed, " << xfailed << " xfail (total " << results.size() << ") ===\n";
        return failed == 0 ? 0 : 1;
    } catch (const std::exception &ex) {
        std::cerr << "FATAL: " << ex.what() << "\n";
        return 2;
    }
}
