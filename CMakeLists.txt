cmake_minimum_required(VERSION 3.16)
project(CipherNGP VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CIPHERNGP_BUILD_GUI "Build CipherSMS-style desktop GUI frontend" ON)
option(CIPHERNGP_BUILD_TESTS "Build unit, integration, and C ABI tests" ON)

set(CORE_SOURCES
    src/core/cartridge.cpp
    src/core/bus.cpp
    src/core/tlcs900h.cpp
    src/core/z80.cpp
    src/core/k2ge.cpp
    src/core/apu.cpp
    src/core/timers.cpp
    src/core/interrupts.cpp
    src/core/bios_hle.cpp
    src/core/input.cpp
    src/core/rtc.cpp
    src/core/savestate.cpp
    src/core/system.cpp
    src/core/Api.cpp
)

# Standalone Linux shared library (.so) with clean C ABI (libcipherngp.so.1)
add_library(cipherngp_core SHARED ${CORE_SOURCES})
set_target_properties(cipherngp_core PROPERTIES
    OUTPUT_NAME cipherngp
    VERSION 1.0.0
    SOVERSION 1
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
target_include_directories(cipherngp_core
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(cipherngp_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Optional static archive for embedded builds
add_library(cipherngp_static STATIC ${CORE_SOURCES})
set_target_properties(cipherngp_static PROPERTIES OUTPUT_NAME cipherngp_static)
target_include_directories(cipherngp_static
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# Headless CLI runner (links dynamically to libcipherngp.so)
add_executable(cipherngp_cli src/frontend/main_cli.cpp)
target_include_directories(cipherngp_cli PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(cipherngp_cli PRIVATE cipherngp_static)

# Desktop GUI frontend (uses runtime dlopen for libSDL2-2.0.so.0 + libcairo.so.2 + zlib)
if(CIPHERNGP_BUILD_GUI)
    find_package(ZLIB REQUIRED)
    add_executable(cipherngp src/frontend/gui_ciphersms.cpp)
    target_include_directories(cipherngp PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    target_link_libraries(cipherngp PRIVATE cipherngp_core ZLIB::ZLIB ${CMAKE_DL_LIBS})
    set_target_properties(cipherngp PROPERTIES
        BUILD_RPATH "$ORIGIN"
        INSTALL_RPATH "$ORIGIN/../lib"
    )
endif()

# Test suite
if(CIPHERNGP_BUILD_TESTS)
    enable_testing()
    add_executable(cipherngp_tests tests/test_cipherngp.cpp)
    target_include_directories(cipherngp_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(cipherngp_tests PRIVATE cipherngp_static)
    add_test(NAME cipherngp_tests COMMAND cipherngp_tests)

    add_executable(cipherngp_abi_c tests/abi_pure_c.c)
    target_link_libraries(cipherngp_abi_c PRIVATE cipherngp_core)
    # The C smoke test uses assert() as its test oracle, even in Release.
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(cipherngp_abi_c PRIVATE -UNDEBUG)
    endif()
    set_target_properties(cipherngp_abi_c PROPERTIES BUILD_RPATH "$ORIGIN")
    add_test(NAME cipherngp_abi_c COMMAND cipherngp_abi_c)
endif()

# Install rules for dropping libcipherngp.so into other projects
include(GNUInstallDirs)
install(TARGETS cipherngp_core
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
install(DIRECTORY include/cipherngp DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
if(TARGET cipherngp)
    install(TARGETS cipherngp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
