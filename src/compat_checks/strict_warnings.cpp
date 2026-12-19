#include "lazcpp.hpp"
#include "lazcpp_inspect.hpp"
#include "lazcpp_widgets.hpp"

#include <iostream>
#include <string>

// Compiled under /W4 /WX (MSVC) or -Wall -Wextra -Wpedantic -Werror (GCC/Clang)
int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--dll") dllPath = argv[++i];
    }
    try {
        laz::Runtime rt(dllPath);
        laz::Application::instance().title("compat_strict_warnings").initialize();
        auto form = laz::Form::createStandalone();
        form->name("StrictForm").caption("Strict").bounds(40, 40, 240, 140);
        auto btn = form->add<laz::Button>("OK").bounds(12, 12, 80, 28);
        int clicked = 0;
        btn.onClick([&]() { ++clicked; });
        btn.click();
        if (clicked != 1) return 1;
        auto rep = laz::inspect::checkLayout(*form);
        if (!rep.ok()) return 1;
        std::cout << "PASS: compat_strict_warnings (zero compiler warnings)\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 2;
    }
}
