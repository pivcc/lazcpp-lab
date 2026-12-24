cmake_minimum_required(VERSION 3.15)
project(lazcpp_lab VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Link mode: import (default), embedded, dynamic, or static
set(LAZCPP_LINK_MODE "import" CACHE STRING "lazcpp link mode: import, embedded, dynamic, or static")
set_property(CACHE LAZCPP_LINK_MODE PROPERTY STRINGS import embedded dynamic static)
option(LAZCPP_LAB_STATIC_CRT "Use MSVC /MT (or /MTd) static CRT for static/embedded builds" OFF)

option(LAZCPP_LAB_MACOS_BUNDLE "Build lab_bundle_smoke as a macOS .app bundle" OFF)
option(LAZCPP_LAB_SANITIZE "Enable ASan + UBSan (BC6) on C++ test targets" OFF)
option(LAZCPP_LAB_TSAN "Enable ThreadSanitizer (TSan) on Linux C++ test targets" OFF)
option(LAZCPP_LAB_ENABLE_LIBFUZZER "Build coverage-guided libFuzzer target for .lfm/TPF0 parsing (Clang only)" OFF)

if(LAZCPP_LAB_SANITIZE AND LAZCPP_LAB_TSAN)
    message(FATAL_ERROR "LAZCPP_LAB_SANITIZE and LAZCPP_LAB_TSAN are mutually exclusive")
endif()
if(LAZCPP_LAB_ENABLE_LIBFUZZER AND (LAZCPP_LAB_SANITIZE OR LAZCPP_LAB_TSAN))
    message(FATAL_ERROR "LAZCPP_LAB_ENABLE_LIBFUZZER already enables ASan; do not combine with LAZCPP_LAB_SANITIZE or LAZCPP_LAB_TSAN")
endif()

if(LAZCPP_LAB_SANITIZE)
    if(MINGW)
        message(FATAL_ERROR "LAZCPP_LAB_SANITIZE=ON is not supported on MinGW-w64 (no libasan/libubsan)")
    elseif(MSVC)
        if(LAZCPP_LINK_MODE STREQUAL "embedded" OR (LAZCPP_LINK_MODE STREQUAL "static" AND LAZCPP_LAB_STATIC_CRT))
            message(WARNING "LAZCPP_LAB_SANITIZE=ON with MSVC static CRT (/MT) mode requires matching ASan static CRT")
        endif()
        # MSVC /fsanitize=address is incompatible with /RTC1 in Debug configurations (D8016)
        foreach(_flag_var IN ITEMS CMAKE_C_FLAGS_DEBUG CMAKE_CXX_FLAGS_DEBUG)
            if(DEFINED ${_flag_var})
                string(REGEX REPLACE "/RTC(1|s|u|su)" "" ${_flag_var} "${${_flag_var}}")
            endif()
        endforeach()
        add_compile_options(/fsanitize=address /Zi)
    else()
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=address,undefined)
    endif()
elseif(LAZCPP_LAB_TSAN)
    if(WIN32 OR MINGW)
        message(FATAL_ERROR "LAZCPP_LAB_TSAN=ON is only supported on POSIX (Linux/macOS)")
    endif()
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=thread)
endif()

# Convenience: auto-discover sibling ../lazcpp/build/sdk if CMAKE_PREFIX_PATH was not supplied
if(NOT CMAKE_PREFIX_PATH AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../lazcpp/build/sdk/lazcppConfig.cmake")
    list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../lazcpp/build/sdk")
endif()

find_package(lazcpp CONFIG REQUIRED)

set(_LAB_APP_FLAGS "")
if(LAZCPP_LINK_MODE STREQUAL "embedded")
    set(_LAB_LAZCPP_TARGET lazcpp::sdk_embedded)
    if(MSVC)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
elseif(LAZCPP_LINK_MODE STREQUAL "static")
    set(_LAB_LAZCPP_TARGET lazcpp::sdk_static)
    set(_LAB_APP_FLAGS NO_DLL_COPY)
    if(MSVC AND LAZCPP_LAB_STATIC_CRT)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
elseif(LAZCPP_LINK_MODE STREQUAL "dynamic")
    set(_LAB_LAZCPP_TARGET lazcpp::sdk)
    set(_LAB_APP_FLAGS NO_DLL_COPY)
elseif(LAZCPP_LINK_MODE STREQUAL "import")
    set(_LAB_LAZCPP_TARGET lazcpp::sdk_import)
else()
    message(FATAL_ERROR "Unknown LAZCPP_LINK_MODE='${LAZCPP_LINK_MODE}' (expected import, embedded, dynamic, or static)")
endif()

# Optional X11 + XTest on Linux for native OS input simulation in SuiteInteraction
set(_LAB_EXTRA_LIBS "")
set(_LAB_EXTRA_INC "")
set(_LAB_EXTRA_DEFS "")
if(UNIX AND NOT APPLE)
    find_package(X11 QUIET)
    if(X11_FOUND AND X11_XTest_FOUND)
        if(TARGET X11::X11 AND TARGET X11::Xtst)
            list(APPEND _LAB_EXTRA_LIBS X11::X11 X11::Xtst)
        else()
            list(APPEND _LAB_EXTRA_LIBS ${X11_LIBRARIES} ${X11_XTest_LIB})
            list(APPEND _LAB_EXTRA_INC ${X11_INCLUDE_DIR})
        endif()
        list(APPEND _LAB_EXTRA_DEFS LAZCPP_LAB_HAS_XTEST=1)
    endif()
endif()

add_executable(lazcpp_lab
    src/main.cpp
    src/suites/SuiteContracts.cpp
    src/suites/SuiteLifecycle.cpp
    src/suites/SuiteMultiform.cpp
    src/suites/SuiteWidgets.cpp
    src/suites/SuiteInteraction.cpp
    src/suites/SuiteReftest.cpp
    src/suites/SuiteLfmEdge.cpp
    src/suites/SuiteAbiFuzz.cpp
    src/suites/SuiteGraphics.cpp
    src/suites/SuiteRuntimeHazards.cpp
    src/suites/SuiteHandleRecreate.cpp
    src/suites/SuiteStateEdges.cpp
    src/suites/SuiteFeaturePacks.cpp
    src/suites/SuiteAbiCoverage.cpp
)

target_include_directories(lazcpp_lab PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/forms"
    ${_LAB_EXTRA_INC}
)
target_link_libraries(lazcpp_lab PRIVATE ${_LAB_LAZCPP_TARGET} ${_LAB_EXTRA_LIBS})
target_compile_definitions(lazcpp_lab PRIVATE
    LAZCPP_LAB_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    ${_LAB_EXTRA_DEFS}
)

if(MSVC)
    target_compile_options(lazcpp_lab PRIVATE /W4 /wd4100 /wd4996)
    target_link_libraries(lazcpp_lab PRIVATE psapi)
elseif(MINGW)
    target_compile_options(lazcpp_lab PRIVATE -Wall -Wextra -Wno-unused-parameter)
    target_link_libraries(lazcpp_lab PRIVATE psapi)
    if(LAZCPP_LINK_MODE STREQUAL "embedded" OR (LAZCPP_LINK_MODE STREQUAL "static" AND LAZCPP_LAB_STATIC_CRT))
        target_link_options(lazcpp_lab PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
else()
    target_compile_options(lazcpp_lab PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

lazcpp_configure_app(lazcpp_lab ${_LAB_APP_FLAGS})
if(LAZCPP_LINK_MODE STREQUAL "static" AND COMMAND lazcpp_enable_static_eager_all)
    lazcpp_enable_static_eager_all(lazcpp_lab)
endif()

# Packaging & linking smoke app (tests APP_ICON on Windows and MACOS_BUNDLE on macOS)
add_executable(lab_bundle_smoke
    src/bundle_smoke/main.cpp
)
target_link_libraries(lab_bundle_smoke PRIVATE ${_LAB_LAZCPP_TARGET})
if(MSVC)
    target_compile_options(lab_bundle_smoke PRIVATE /W4)
elseif(MINGW)
    target_compile_options(lab_bundle_smoke PRIVATE -Wall -Wextra)
    if(LAZCPP_LINK_MODE STREQUAL "embedded" OR (LAZCPP_LINK_MODE STREQUAL "static" AND LAZCPP_LAB_STATIC_CRT))
        target_link_options(lab_bundle_smoke PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
else()
    target_compile_options(lab_bundle_smoke PRIVATE -Wall -Wextra)
endif()

if(WIN32)
    lazcpp_configure_app(lab_bundle_smoke APP_ICON assets/lab.ico ${_LAB_APP_FLAGS})
elseif(APPLE AND LAZCPP_LAB_MACOS_BUNDLE)
    lazcpp_configure_app(lab_bundle_smoke MACOS_BUNDLE BUNDLE_ID io.lazcpp.lab APP_ICON assets/lab.icns ${_LAB_APP_FLAGS})
else()
    lazcpp_configure_app(lab_bundle_smoke ${_LAB_APP_FLAGS})
endif()

# ============================================================================
# Phase 4A: Isolated subprocess probes (P1-P4) & hygiene compat checks (BC1-BC4)
# ============================================================================
function(_lab_configure_helper_exe target)
    target_link_libraries(${target} PRIVATE ${_LAB_LAZCPP_TARGET} ${_LAB_EXTRA_LIBS})
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" ${_LAB_EXTRA_INC})
    if(_LAB_EXTRA_DEFS)
        target_compile_definitions(${target} PRIVATE ${_LAB_EXTRA_DEFS})
    endif()
    if(MSVC)
        target_link_libraries(${target} PRIVATE psapi)
    elseif(MINGW)
        target_link_libraries(${target} PRIVATE psapi)
        if(LAZCPP_LINK_MODE STREQUAL "embedded" OR (LAZCPP_LINK_MODE STREQUAL "static" AND LAZCPP_LAB_STATIC_CRT))
            target_link_options(${target} PRIVATE -static -static-libgcc -static-libstdc++)
        endif()
    endif()
    # Avoid parallel POST_BUILD races writing the same lazcpp.dll/.so; lazcpp_lab/lab_bundle_smoke/c11 already copy it
    lazcpp_configure_app(${target} NO_DLL_COPY)
endfunction()

foreach(_probe IN ITEMS probe_fpu_mxcsr probe_locale_signal probe_exit_order probe_blocking_dlgs)
    add_executable(${_probe} "src/probes/${_probe}.cpp")
    _lab_configure_helper_exe(${_probe})
    if(MSVC)
        target_compile_options(${_probe} PRIVATE /W4 /wd4100 /wd4996)
    else()
        target_compile_options(${_probe} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
    if(_probe STREQUAL "probe_locale_signal" AND LAZCPP_LINK_MODE STREQUAL "static" AND COMMAND lazcpp_enable_static_eager_all)
        lazcpp_enable_static_eager_all(${_probe})
    endif()
endforeach()

option(LAZCPP_LAB_BUILD_MEDIA_PROBE "Build experimental probe_lfm_media_bounds target" OFF)
if(LAZCPP_LAB_BUILD_MEDIA_PROBE)
    add_executable(probe_lfm_media_bounds "src/probes/probe_lfm_media_bounds.cpp")
    _lab_configure_helper_exe(probe_lfm_media_bounds)
    if(MSVC)
        target_compile_options(probe_lfm_media_bounds PRIVATE /W4 /wd4100 /wd4996)
    else()
        target_compile_options(probe_lfm_media_bounds PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
    if(LAZCPP_LINK_MODE STREQUAL "static" AND COMMAND lazcpp_enable_static_eager_all)
        lazcpp_enable_static_eager_all(probe_lfm_media_bounds)
    endif()
endif()

# BC1: Multi-TU ODR link check
add_executable(compat_multi_tu
    src/compat_checks/multi_tu_a.cpp
    src/compat_checks/multi_tu_b.cpp
)
_lab_configure_helper_exe(compat_multi_tu)

# BC2: Strict warning-as-error header check
add_executable(compat_strict_warnings
    src/compat_checks/strict_warnings.cpp
)
_lab_configure_helper_exe(compat_strict_warnings)
if(MSVC)
    target_compile_options(compat_strict_warnings PRIVATE /W4 /WX)
else()
    target_compile_options(compat_strict_warnings PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

# BC3 + BC4: Pure C11 consumer + ABI v1 struct size/offset _Static_assert lock
add_executable(compat_c11_consumer
    src/compat_checks/c11_consumer.c
)
if(LAZCPP_LINK_MODE STREQUAL "import")
    target_link_libraries(compat_c11_consumer PRIVATE lazcpp::sdk_import)
    target_compile_definitions(compat_c11_consumer PRIVATE LAZCPP_LAB_C11_LINKED=1)
    lazcpp_configure_app(compat_c11_consumer)
else()
    target_link_libraries(compat_c11_consumer PRIVATE lazcpp::sdk)
endif()
if(MSVC)
    target_compile_options(compat_c11_consumer PRIVATE /W4 /WX)
else()
    target_compile_options(compat_c11_consumer PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

# BC3: Strict ISO C++11 consumer check (locks B-10 SDK header compatibility)
add_executable(compat_cpp11_consumer
    src/compat_checks/cpp11_consumer.cpp
)
set_target_properties(compat_cpp11_consumer PROPERTIES
    CXX_STANDARD 11
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)
_lab_configure_helper_exe(compat_cpp11_consumer)
if(NOT LAZCPP_LINK_MODE STREQUAL "embedded")
    target_compile_definitions(compat_cpp11_consumer PRIVATE LAZCPP_LAB_CPP11_STUB_EMBED=1)
endif()
if(MSVC)
    # MSVC's lowest /std switch is /std:c++14; strict ISO C++11 syntax is enforced on GCC/Clang.
    target_compile_options(compat_cpp11_consumer PRIVATE /std:c++14 /permissive- /Zc:__cplusplus /W4 /WX)
else()
    target_compile_options(compat_cpp11_consumer PRIVATE -Wall -Wextra -pedantic-errors -Werror)
endif()

# BC3: C++20 consumer check
add_executable(compat_cpp20_consumer
    src/compat_checks/cpp20_consumer.cpp
)
set_target_properties(compat_cpp20_consumer PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)
_lab_configure_helper_exe(compat_cpp20_consumer)

# ============================================================================
# Phase 5: Deep torture binaries (Suites 14-16) & EX3 generated all-widgets check
# ============================================================================
foreach(_deep IN ITEMS lab_exhaustive_rtti lab_chaos_fuzz lab_scale_soak lab_extreme_chaos)
    add_executable(${_deep} "src/deep/${_deep}.cpp")
    _lab_configure_helper_exe(${_deep})
    target_compile_definitions(${_deep} PRIVATE LAZCPP_LAB_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    if(MSVC)
        target_compile_options(${_deep} PRIVATE /W4 /wd4100 /wd4996)
    else()
        target_compile_options(${_deep} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
    if(LAZCPP_LINK_MODE STREQUAL "static" AND COMMAND lazcpp_enable_static_eager_all)
        lazcpp_enable_static_eager_all(${_deep})
    endif()
endforeach()

# EX3: Auto-generate compile & instantiate check for all 104+ generated wrapper classes
find_program(_LAB_PYTHON_EXE NAMES python3 python)
set(_LAZ_PRIMARY_INC "${LAZCPP_INCLUDE_DIR}")
if(NOT _LAZ_PRIMARY_INC AND DEFINED lazcpp_DIR)
    set(_LAZ_PRIMARY_INC "${lazcpp_DIR}/include")
endif()
if(NOT _LAB_PYTHON_EXE)
    message(WARNING "Python 3 not found; skipping compat_ex3_all_widgets (EX3) target generation")
elseif(NOT EXISTS "${_LAZ_PRIMARY_INC}/lazcpp_widgets.hpp")
    message(WARNING "lazcpp_widgets.hpp not found under '${_LAZ_PRIMARY_INC}'; skipping compat_ex3_all_widgets (EX3)")
else()
    file(GLOB _EX3_SPLIT_HDRS CONFIGURE_DEPENDS "${_LAZ_PRIMARY_INC}/lazcpp/widgets/*.hpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen-ex3-widgets-test.py"
        "${_LAZ_PRIMARY_INC}/lazcpp_widgets.hpp"
        ${_EX3_SPLIT_HDRS}
    )
    set(_EX3_GEN_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/ex3_all_widgets.cpp")
    execute_process(
        COMMAND "${_LAB_PYTHON_EXE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen-ex3-widgets-test.py"
                --include-dir "${_LAZ_PRIMARY_INC}"
                --out "${_EX3_GEN_CPP}"
        RESULT_VARIABLE _EX3_RC
    )
    if(NOT _EX3_RC EQUAL 0 OR NOT EXISTS "${_EX3_GEN_CPP}")
        message(FATAL_ERROR "EX3 generator failed (rc=${_EX3_RC}) for ${_LAZ_PRIMARY_INC}")
    endif()
    add_executable(compat_ex3_all_widgets "${_EX3_GEN_CPP}")
    _lab_configure_helper_exe(compat_ex3_all_widgets)
    if(MSVC)
        target_compile_options(compat_ex3_all_widgets PRIVATE /W4 /wd4100 /wd4996)
    else()
        target_compile_options(compat_ex3_all_widgets PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
endif()

# Coverage-guided libFuzzer harness for .lfm / TPF0 parsing (unlocked by LAB-18 fix in v1.4.0)
if(LAZCPP_LAB_ENABLE_LIBFUZZER)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "LAZCPP_LAB_ENABLE_LIBFUZZER=ON requires Clang (clang++)")
    endif()
    foreach(_fuzz IN ITEMS fuzz_lfm_load fuzz_lfm_binary fuzz_image_codecs fuzz_rtti_props)
        add_executable(${_fuzz} "src/fuzz/${_fuzz}.cpp")
        target_link_libraries(${_fuzz} PRIVATE ${_LAB_LAZCPP_TARGET})
        target_compile_options(${_fuzz} PRIVATE -Wall -Wextra -Wno-unused-parameter -fsanitize=fuzzer,address -fno-omit-frame-pointer -g -O1)
        target_link_options(${_fuzz} PRIVATE -fsanitize=fuzzer,address)
        lazcpp_configure_app(${_fuzz} ${_LAB_APP_FLAGS})
    endforeach()
endif()
