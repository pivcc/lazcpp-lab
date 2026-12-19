cmake_minimum_required(VERSION 3.15)
project(lazcpp_lab VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Link mode: import (default), embedded, or dynamic
set(LAZCPP_LINK_MODE "import" CACHE STRING "lazcpp link mode: import, embedded, or dynamic")
set_property(CACHE LAZCPP_LINK_MODE PROPERTY STRINGS import embedded dynamic)

option(LAZCPP_LAB_MACOS_BUNDLE "Build lab_bundle_smoke as a macOS .app bundle" OFF)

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
elseif(LAZCPP_LINK_MODE STREQUAL "dynamic")
    set(_LAB_LAZCPP_TARGET lazcpp::sdk)
    set(_LAB_APP_FLAGS NO_DLL_COPY)
elseif(LAZCPP_LINK_MODE STREQUAL "import")
    set(_LAB_LAZCPP_TARGET lazcpp::sdk_import)
else()
    message(FATAL_ERROR "Unknown LAZCPP_LINK_MODE='${LAZCPP_LINK_MODE}' (expected import, embedded, or dynamic)")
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
    if(LAZCPP_LINK_MODE STREQUAL "embedded")
        target_link_options(lazcpp_lab PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
else()
    target_compile_options(lazcpp_lab PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

lazcpp_configure_app(lazcpp_lab ${_LAB_APP_FLAGS})

# Packaging & linking smoke app (tests APP_ICON on Windows and MACOS_BUNDLE on macOS)
add_executable(lab_bundle_smoke
    src/bundle_smoke/main.cpp
)
target_link_libraries(lab_bundle_smoke PRIVATE ${_LAB_LAZCPP_TARGET})
if(MSVC)
    target_compile_options(lab_bundle_smoke PRIVATE /W4)
elseif(MINGW)
    target_compile_options(lab_bundle_smoke PRIVATE -Wall -Wextra)
    if(LAZCPP_LINK_MODE STREQUAL "embedded")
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
    if(_LAB_EXTRA_INC)
        target_include_directories(${target} PRIVATE ${_LAB_EXTRA_INC})
    endif()
    if(_LAB_EXTRA_DEFS)
        target_compile_definitions(${target} PRIVATE ${_LAB_EXTRA_DEFS})
    endif()
    if(MINGW AND LAZCPP_LINK_MODE STREQUAL "embedded")
        target_link_options(${target} PRIVATE -static -static-libgcc -static-libstdc++)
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
endforeach()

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
