#include "lazcpp.hpp"
#include "lazcpp/widgets/dialogs.hpp"
#include "lazcpp_inspect.hpp"

#include <iostream>
#include <string>
#include <string_view>

int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string_view(argv[i]) == "--dll") dllPath = argv[++i];
    }
    try {
        laz::Runtime rt(dllPath);
        laz::Application::instance().title("compat_cpp20").initialize();
        auto form = laz::Form::createStandalone();
        form->name("Cpp20Form").caption("C++20 OK").bounds(40, 40, 260, 140);
        auto cd = laz::widgets::ColorDialog::create(form->raw()).color(0x224466);
        if (cd.color() != 0x224466) return 1;
        auto rep = laz::inspect::checkLayout(*form);
        if (!rep.ok()) return 1;
        std::cout << "PASS: compat_cpp20_consumer (__cplusplus=" << __cplusplus << ")\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 2;
    }
}
