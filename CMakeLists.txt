cmake_minimum_required(VERSION 3.13)
project(rvemu VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(RVEMU_BUILD_TESTS "Build unit tests" ON)

# Emulator core as a library, shared by the CLI and the tests.
add_library(rvemu_core STATIC
  src/cpu.c
  src/decode.c
  src/elf.c
  src/memory.c
  src/uart.c
)
target_include_directories(rvemu_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

if(MSVC)
  target_compile_options(rvemu_core PUBLIC /W4)
  target_compile_definitions(rvemu_core PUBLIC _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(rvemu_core PUBLIC -Wall -Wextra -Wpedantic)
endif()

add_executable(rvemu src/main.c)
target_link_libraries(rvemu PRIVATE rvemu_core)

if(RVEMU_BUILD_TESTS)
  enable_testing()

  add_executable(rvemu_tests
    tests/test_main.c
    tests/test_isa.c
    tests/test_system.c
  )
  target_link_libraries(rvemu_tests PRIVATE rvemu_core)
  add_test(NAME unit COMMAND rvemu_tests)

  # End-to-end test of the sample programs. Needs bash; prefers Git Bash on
  # Windows over the WSL launcher. Skipped (exit 77) when the ELFs are
  # missing and no riscv64-unknown-elf-gcc is available to build them.
  find_program(RVEMU_BASH bash
    HINTS "C:/Program Files/Git/bin" "C:/Program Files/Git/usr/bin")
  if(RVEMU_BASH)
    add_test(NAME programs
      COMMAND ${RVEMU_BASH} ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_programs.sh
              $<TARGET_FILE:rvemu> ${CMAKE_CURRENT_SOURCE_DIR}/programs)
    set_tests_properties(programs PROPERTIES SKIP_RETURN_CODE 77)
  endif()
endif()
