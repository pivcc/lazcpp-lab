#include "lazcpp.hpp"
#include "lazcpp_inspect.hpp"

#include <filesystem>
#include <iostream>
#include <string>

int main(int argc, char **argv) {
    std::string outPng;
    bool inspectOptional = false;
    const char *dllPath = nullptr;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--inspect" && i + 1 < argc) outPng = argv[++i];
        else if (a == "--inspect-optional" && i + 1 < argc) { outPng = argv[++i]; inspectOptional = true; }
        else if (a == "--dll" && i + 1 < argc) dllPath = argv[++i];
    }
    try {
        laz::Runtime rt(dllPath);
        auto app = laz::Application::instance();
        app.title("lab_bundle_smoke").initialize();

        auto form = laz::Form::createStandalone();
        form->name("BundleSmokeForm")
            .caption("lazcpp-lab Bundle Smoke")
            .setStr("Position", "poDesigned")
            .bounds(40, 40, 420, 200)
            .clientSize(420, 200);

        (void)form->add<laz::Label>("Runtime: " + rt.versionString() +
                                    " | DPI=" + std::to_string(form->pixelsPerInch()))
            .name("LblInfo")
            .autoSize(false)
            .bounds(16, 16, 388, 24);
        auto btn = form->add<laz::Button>("OK").name("BtnOk").bounds(16, 56, 100, 28);
        int hits = 0;
        btn.onClick([&]() { ++hits; });
        btn.click();

        form->show();
        app.processMessages();
        auto rep = laz::inspect::checkLayout(*form);
        if (!rep.ok()) {
            std::cerr << "FAIL layout: " << rep.toText() << "\n";
            return 1;
        }
        if (!outPng.empty()) {
            std::filesystem::path p(outPng);
            std::error_code ec;
            if (!p.parent_path().empty()) std::filesystem::create_directories(p.parent_path(), ec);
            if (!laz::inspect::capturePng(*form, outPng)) {
                if (inspectOptional) {
                    std::cout << "WARN: capturePng unavailable on headless host; layout check passed.\n";
                } else {
                    std::cerr << "FAIL capturePng -> " << outPng << "\n";
                    return 1;
                }
            }
        }
        form->hide();
        if (hits != 1) {
            std::cerr << "FAIL button click hits=" << hits << "\n";
            return 1;
        }
        std::cout << "PASS: lab_bundle_smoke (" << rt.versionString()
                  << ", DPI=" << form->pixelsPerInch() << ")\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 2;
    }
}
