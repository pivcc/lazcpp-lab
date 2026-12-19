#include "lazcpp.hpp"
#include "core/AbiCoverage.hpp"

#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
    std::string mode = "no_run";
    const char *dllPath = nullptr;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--mode" && i + 1 < argc) mode = argv[++i];
        else if (a == "--dll" && i + 1 < argc) dllPath = argv[++i];
    }

    if (mode == "bad_dll_path") {
#if defined(LAZCPP_USE_IMPORT_LIB) || defined(LAZCPP_USE_EMBEDDED) || defined(LAZCPP_USE_STATIC)
        std::cout << "PASS: probe_exit_order[bad_dll_path] (skipped: static/import link mode)\n";
        return 0;
#else
        bool threw = false;
        try {
            laz::Runtime rt("nonexistent_dir_987654/missing_lazcpp_library.bin");
        } catch (const std::exception &) {
            threw = true;
        }
        if (!threw) {
            std::cerr << "FAIL: bad_dll_path did not throw std::exception\n";
            return 1;
        }
        std::cout << "PASS: probe_exit_order[bad_dll_path]\n";
        return 0;
#endif
    }

    if (mode == "unicode_dll_path") {
#if defined(LAZCPP_USE_IMPORT_LIB) || defined(LAZCPP_USE_EMBEDDED) || defined(LAZCPP_USE_STATIC)
        std::cout << "PASS: probe_exit_order[unicode_dll_path] (skipped: static/import link mode)\n";
        return 0;
#else
        if (!dllPath || !dllPath[0]) {
            std::cerr << "FAIL: unicode_dll_path requires --dll <path>\n";
            return 2;
        }
        std::error_code ec;
        fs::path src = fs::u8path(dllPath);
        fs::path tmpDir = fs::temp_directory_path(ec) / fs::u8path("lazcpp_lab_\xE6\xB5\x8B\xE8\xAF\x95 \xE8\xB7\xAF\xE5\xBE\x84");
        fs::create_directories(tmpDir, ec);
        fs::path dst = tmpDir / src.filename();
        fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            std::cerr << "FAIL: copy to unicode dir failed: " << ec.message() << "\n";
            return 2;
        }
        std::string u8dst = dst.u8string();
        bool loaded = false;
        std::string err;
        try {
            laz::Runtime rt(u8dst.c_str());
            loaded = (rt.abiVersion() == LAZ_ABI_VERSION);
        } catch (const std::exception &ex) {
            err = ex.what();
        }
        fs::remove_all(tmpDir, ec);
        if (!loaded) {
            std::cerr << "FAIL: dynamic load from Unicode/CJK path failed (see B-09 LoadLibraryA): " << err << "\n";
            return 1;
        }
        std::cout << "PASS: probe_exit_order[unicode_dll_path]\n";
        return 0;
#endif
    }

    try {
        laz::Runtime rt(dllPath);
        auto app = laz::Application::instance().title("probe_exit_order").initialize();

        if (mode == "no_run") {
            auto form = laz::Form::createStandalone();
            form->name("NoRunForm").caption("NoRun").bounds(40, 40, 260, 140);
            form->show();
            form->applyDarkTheme(true);
            app.processMessages();
            form->applyDarkTheme(false);
            app.processMessages();
            form->hide();
            form.reset();
            std::cout << "PASS: probe_exit_order[no_run]\n";
            return 0;
        }

        if (mode == "run_timer_term") {
            auto form = app.createForm();
            LAB_COVER_POS("laz_app_create_form");
            (void)LAZ_INVOKE(laz_app_main_form);
            LAB_COVER_POS("laz_app_main_form");
            form.name("RunTimerForm").caption("RunTimerTerm").bounds(40, 40, 280, 150);
            int ticks = 0;
            auto timer = laz::Timer::create(form.raw(), 40, false);
            timer.onTimer([&]() {
                ++ticks;
                timer.enabled(false);
                app.terminate();
                LAB_COVER_POS("laz_app_terminate");
            });
            timer.enabled(true);
            form.show();
            app.run();
            LAB_COVER_POS("laz_app_run");
            lab::cov::Registry::instance().flushToEnvDir("probe_exit_order_run");
            if (ticks != 1) {
                std::cerr << "FAIL: run_timer_term expected ticks=1, got " << ticks << "\n";
                return 1;
            }
            std::cout << "PASS: probe_exit_order[run_timer_term] | ticks=" << ticks << "\n";
            return 0;
        }

        if (mode == "close_on_show") {
            auto form = app.createForm();
            form.name("CloseOnShowForm").caption("CloseOnShow").bounds(40, 40, 280, 150);
            int showHits = 0;
            form.onShow([&]() {
                ++showHits;
                form.close();
                app.terminate();
            });
            form.show();
            app.run();
            if (showHits < 1) {
                std::cerr << "FAIL: close_on_show OnShow did not fire\n";
                return 1;
            }
            std::cout << "PASS: probe_exit_order[close_on_show] | showHits=" << showHits << "\n";
            return 0;
        }

        if (mode == "double_runtime") {
            bool threw = false;
            try {
                laz::Runtime rt2(dllPath);
            } catch (const std::exception &) {
                threw = true;
            }
            if (!threw) {
                std::cerr << "FAIL: second laz::Runtime in same process did not throw\n";
                return 1;
            }
            auto f = laz::Form::createStandalone();
            f->caption("StillHealthy");
            if (f->caption() != "StillHealthy") {
                std::cerr << "FAIL: primary runtime damaged after second Runtime rejection\n";
                return 1;
            }
            std::cout << "PASS: probe_exit_order[double_runtime]\n";
            return 0;
        }

        std::cerr << "Unknown --mode: " << mode << "\n";
        return 2;
    } catch (const std::exception &ex) {
        std::cerr << "FAIL: exception in mode=" << mode << ": " << ex.what() << "\n";
        return 2;
    }
}
