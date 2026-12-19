#include "lazcpp.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* BC4: Compile-time ABI v1 struct size & offset lock (32-bit and 64-bit) */
_Static_assert(LAZ_ABI_VERSION == 1u, "LAZ_ABI_VERSION must stay 1");
_Static_assert(offsetof(LazAbiInfo, struct_size) == 0u, "LazAbiInfo.struct_size offset");
_Static_assert(offsetof(LazAbiInfo, abi_version) == 4u, "LazAbiInfo.abi_version offset");
_Static_assert(offsetof(LazAbiInfo, pointer_size) == 8u, "LazAbiInfo.pointer_size offset");
_Static_assert(offsetof(LazAbiInfo, flags) == 12u, "LazAbiInfo.flags offset");
_Static_assert(offsetof(LazAbiInfo, version_str) == 16u, "LazAbiInfo.version_str offset");
_Static_assert(sizeof(LazAbiInfo) == 16u + sizeof(void *), "LazAbiInfo packed size");

_Static_assert(offsetof(LazVal, kind) == 0u, "LazVal.kind offset");
_Static_assert(offsetof(LazVal, _pad) == 4u, "LazVal._pad offset");
_Static_assert(offsetof(LazVal, v) == 8u, "LazVal.v offset");
_Static_assert(sizeof(LazVal) == 16u, "LazVal packed size");

int main(void) {
#if defined(LAZCPP_LAB_C11_LINKED)
    const uint32_t ver = laz_abi_version();
    const LazAbiInfo *info = laz_get_abi_info();
    if (ver != LAZ_ABI_VERSION || info == NULL ||
        info->struct_size != sizeof(LazAbiInfo) ||
        info->pointer_size != sizeof(void *) ||
        info->version_str == NULL) {
        fprintf(stderr, "FAIL: C11 laz_get_abi_info mismatch\n");
        return 1;
    }
    laz_app_init();
    LazHandle frm = laz_create("TForm", NULL);
    if (frm == NULL) {
        fprintf(stderr, "FAIL: C11 laz_create(TForm) returned NULL\n");
        return 1;
    }
    if (laz_prop_set_str(frm, "Caption", "PureC11Form") != LAZ_OK) {
        fprintf(stderr, "FAIL: C11 laz_prop_set_str failed\n");
        laz_free(frm);
        return 1;
    }
    const char *cap = laz_prop_get_str(frm, "Caption");
    if (cap == NULL || strcmp(cap, "PureC11Form") != 0) {
        fprintf(stderr, "FAIL: C11 Caption roundtrip mismatch: '%s'\n", cap ? cap : "(null)");
        laz_free(frm);
        return 1;
    }
    laz_free(frm);
    printf("PASS: compat_c11_consumer (linked C11 runtime + ABI static_asserts, %s)\n", info->version_str);
#ifndef _WIN32
    laz_prop_set_str(NULL, "__laz_teardown", "1");
#endif
#else
    printf("PASS: compat_c11_consumer (pure C11 compile + ABI static_asserts)\n");
#endif
    return 0;
}
