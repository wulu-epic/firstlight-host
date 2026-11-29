cmake_minimum_required(VERSION 3.24)
project(firstlight_host CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
  add_compile_options(/W3)
endif()

# ADR-003: game-facing stubs need the SysV ABI (FL_SYSV_ABI). Only clang
# implements it on Windows. Phase 1 stubs are zero-arg so MSVC builds work;
# Phase 2+ requires clang-cl.
if(MSVC AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  message(WARNING
    "MSVC detected: FL_SYSV_ABI is a no-op. Fine for Phase 1; "
    "Phase 2+ (game-facing stubs) requires clang-cl. See docs/decisions.md ADR-003.")
endif()

add_library(fl_host STATIC
  src/base/version.cpp
  src/elf/elf_image.cpp
  src/mem/address_space.cpp
  src/nids/import_registry.cpp
  src/nids/worklist.cpp
  src/loader/process_image.cpp
)
target_include_directories(fl_host PUBLIC src)

enable_testing()

add_executable(fl_tests
  tests/main.cpp
  tests/smoke_test.cpp
  tests/elf_image_test.cpp
  tests/address_space_test.cpp
  tests/import_registry_test.cpp
  tests/worklist_test.cpp
  tests/loader_integration_test.cpp
)
target_link_libraries(fl_tests PRIVATE fl_host)
target_include_directories(fl_tests PRIVATE tests)
add_test(NAME unit_tests COMMAND fl_tests)
