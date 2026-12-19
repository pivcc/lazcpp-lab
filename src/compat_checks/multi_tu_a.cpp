#include "lazcpp.hpp"
#include "lazcpp_inspect.hpp"
#include "lazcpp/widgets/dialogs.hpp"
#include "lazcpp/widgets/grids.hpp"

#include <iostream>
#include <string>

// Defined in multi_tu_b.cpp — verifies zero ODR / duplicate-symbol link errors across TUs
int runMultiTuHelper(LazHandle ownerForm);

int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--dll") dllPath = argv[++i];
    }
    try {
        laz::Runtime rt(dllPath);
        laz::Application::instance().title("compat_multi_tu").initialize();
        auto form = laz::Form::createStandalone();
        form->name("OdrForm").caption("ODR Check").bounds(40, 40, 320, 200);

        auto dlg = laz::widgets::ColorDialog::create(form->raw()).color(0x112233);
        if (dlg.color() != 0x112233) {
            std::cerr << "FAIL: ColorDialog::color mismatch in TU A\n";
            return 1;
        }
        int helperRc = runMultiTuHelper(form->raw());
        if (helperRc != 0) return helperRc;

        auto rep = laz::inspect::checkLayout(*form);
        if (!rep.ok()) {
            std::cerr << "FAIL: checkLayout issues in TU A\n";
            return 1;
        }
        std::cout << "PASS: compat_multi_tu (ODR clean across 2 TUs)\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 2;
    }
}
