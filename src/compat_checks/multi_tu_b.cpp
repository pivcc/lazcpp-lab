#include "lazcpp.hpp"
#include "lazcpp_inspect.hpp"
#include "lazcpp/widgets/dialogs.hpp"
#include "lazcpp/widgets/grids.hpp"

#include <iostream>

int runMultiTuHelper(LazHandle ownerForm) {
    laz::Form host(ownerForm);
    auto grid = laz::widgets::StringGrid::create(host.raw(), host.raw());
    grid.bounds(10, 10, 260, 140).colCount(2).rowCount(2);
    auto comps = laz::inspect::listComponents(host);
    if (comps.empty()) {
        std::cerr << "FAIL: TU B expected non-empty component list\n";
        return 1;
    }
    return 0;
}
