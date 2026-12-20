#include "lazcpp.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>

namespace {

struct FuzzState {
    std::unique_ptr<laz::Runtime> rt;
};

FuzzState &state() {
    static FuzzState s;
    return s;
}

void ensureInit() {
    auto &s = state();
    if (!s.rt) {
        s.rt.reset(new laz::Runtime());
        laz::Application::instance().title("lazcpp_fuzz_lfm").initialize();
    }
}

} // namespace

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    try {
        ensureInit();
    } catch (...) {
        std::abort();
    }
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (!data || size == 0 || size > 16384) {
        return 0;
    }
    try {
        ensureInit();
    } catch (...) {
        std::abort();
    }

    const int64_t cbBefore = laz::Runtime::activeCallbackCount();
    LAZ_INVOKE0(laz_clear_error);
    auto form = laz::Form::createStandalone();
    if (!form) {
        return 0;
    }
    // Exercise both plain-text .lfm and binary TPF0 parsing paths via the frozen C ABI.
    // Must never crash, hang, leak callback boxes, or return out-of-range error codes.
    (void)LAZ_INVOKE(laz_load_lfm_memory, form->raw(), data, static_cast<int32_t>(size));
    form.reset();
    if (laz::Runtime::activeCallbackCount() != cbBefore) {
        std::abort();
    }
    return 0;
}
