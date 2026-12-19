#include "lazcpp.hpp"
#include "lazcpp/widgets/dialogs.hpp"
#include "lazcpp_embedded.hpp"
#include "lazcpp_inspect.hpp"
#include "lazcpp_widgets.hpp"

#include <iostream>
#include <string>

#if defined(LAZCPP_LAB_CPP11_STUB_EMBED)
// Satisfy extern payload references from lazcpp_embedded.hpp when linking import/dynamic modes
// (prevents unresolved externals in unoptimized/Debug builds without the embedded archive).
extern "C" {
const unsigned char lazcpp_embed_payload_start[1] = {0};
const unsigned char lazcpp_embed_payload_end[1] = {0};
}
#endif

// Compiled under strict ISO C++11 (-std=c++11 -Wall -Wextra -pedantic-errors -Werror) on GCC/Clang,
// and /std:c++14 /permissive- /Zc:__cplusplus /W4 /WX on MSVC (lowest /std switch supported by cl.exe).
int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--dll") dllPath = argv[++i];
    }
    try {
        laz::Runtime rt(dllPath);
        laz::Application::instance().title("compat_cpp11").initialize();
        laz::Owned<laz::Form> form = laz::Form::createStandalone();
        form->name("Cpp11Form").caption("C++11 OK").bounds(40, 40, 260, 140);
        laz::widgets::ColorDialog cd = laz::widgets::ColorDialog::create(form->raw()).color(0x113355);
        if (cd.color() != 0x113355) return 1;
        laz::inspect::LayoutReport rep = laz::inspect::checkLayout(*form);
        if (!rep.ok()) return 1;
        std::cout << "PASS: compat_cpp11_consumer (__cplusplus=" << __cplusplus << ")\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 2;
    }
}
