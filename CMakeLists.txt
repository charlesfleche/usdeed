cmake_minimum_required(VERSION 3.14)

project(usdeed)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Each library exports only what its export macro marks, such as ED_BASE_API. Before the
# targets, so that it also applies to ImGui.
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
add_definitions(
    -DTBB_SUPPRESS_DEPRECATED_MESSAGES=1
)
include_directories(
    ${CMAKE_SOURCE_DIR}
)

find_program(MOLD_PROGRAM mold)
if (MOLD_PROGRAM)
    set(CMAKE_LINKER_TYPE MOLD)
    message(STATUS "mold found: ${MOLD_PROGRAM}")
else ()
    message(STATUS "mold not found")
endif ()

set(Python3_FIND_STRATEGY LOCATION)
#find_package(Python3 COMPONENTS Development REQUIRED)
#message("Python3_VERSION: ${Python3_VERSION}")

# set(PXR_FIND_OPENSUBDIV_IN_CONFIG OFF)
set(OpenSubdiv_DIR ${USD_ROOT}/lib/cmake/OpenSubdiv)
set(TBB_DIR ${USD_ROOT}/lib/cmake/TBB)
set(OpenColorIO_DIR ${USD_ROOT}/lib/cmake/OpenColorIO)
set(Ptex_DIR ${USD_ROOT}/share/cmake/Ptex)
# pxrTargets.cmake uses these targets, but pxrConfig.cmake does not find them.
# QUIET: an OpenUSD install without Ptex or Vulkan does not need them.
find_package(Ptex CONFIG QUIET)
find_package(Vulkan QUIET COMPONENTS shaderc_combined)
include(${USD_ROOT}/pxrConfig.cmake)

find_package(glfw3 3.4 REQUIRED)
find_package(OpenGL REQUIRED)

# Dear ImGui Test Engine has its own license, which is not an OSI license: the
# normal build must not download, compile, or link it.
option(ED_UI_TESTS "Build the UI tests, with Dear ImGui Test Engine" OFF)

add_subdirectory(extern)

# After extern: the third-party code compiles without these warnings.
add_compile_options(
  #    -flto  # TODO: add later
    -pedantic-errors
    # -Wabi
    -Wall
    -Wcast-align
    -Wcast-qual
    -Wconversion
    -Wdouble-promotion
    # Debug only: an optimized build has other warnings.
    $<$<CONFIG:Debug>:-Werror>
    -Wextra
    -Wformat
    -Wformat-nonliteral
    -Wformat-security
    -Winvalid-pch
    -Wmissing-declarations
    -Wmissing-format-attribute
    -Wmissing-include-dirs
    -Wno-deprecated  # TODO: remove
    -Wnull-dereference
    -Wodr
    -Wold-style-cast
    -Wpedantic
    -Wpointer-arith
    -Wredundant-decls
    -Wshadow
    -Wsuggest-override
    -Wswitch-default
    -Wswitch-enum
)
# Options that Clang does not know.
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options(
        -Wduplicated-cond
        -Wlogical-op
        -Wsuggest-final-methods
        -Wsuggest-final-types
        -Wuseless-cast
    )
endif ()

enable_testing()

# A command that runs in valgrind goes after this one.
set(ED_VALGRIND valgrind --error-exitcode=1 --leak-check=full
  --errors-for-leak-kinds=definite
  --suppressions=${CMAKE_SOURCE_DIR}/tools/valgrind.supp)

# Adds the test `name`: the program of testenv/<name>.cpp, linked to `library`.
# `ctest -C valgrind` also runs it in valgrind, as `name`.valgrind.
function(ed_add_test name library)
  add_executable(${name} testenv/${name}.cpp)
  target_link_libraries(${name} PRIVATE ${library})
  add_test(NAME ${name} COMMAND ${name})
  add_test(NAME ${name}.valgrind CONFIGURATIONS valgrind
    COMMAND ${ED_VALGRIND} --show-leak-kinds=definite,possible
      $<TARGET_FILE:${name}>)
  set_tests_properties(${name}.valgrind PROPERTIES LABELS valgrind)
  # TIMEOUT: a hang fails soon. ctest waits 25 minutes by default. valgrind is
  # slow, and the other builds and tests of tools/check.sh slow it more.
  # LSAN_OPTIONS: only the `asan` build reads it.
  set_tests_properties(${name} ${name}.valgrind PROPERTIES
    TIMEOUT 60
    ENVIRONMENT "LSAN_OPTIONS=suppressions='${CMAKE_SOURCE_DIR}/tools/lsan.supp'")
  set_tests_properties(${name}.valgrind PROPERTIES TIMEOUT 300)
endfunction()

# Only the gcc preset: the compilers do not export the same weak symbols, and the
# other builds add coverage and test code.
option(ED_TEST_SYMBOLS "Test the exported symbols of the libraries" OFF)

# For a shared library or a module: links it with usdeed/exports.map, and tests
# its exported symbols against the symbols.txt of its folder.
function(ed_check_exports target)
  if (UNIX AND NOT APPLE)
    set(map ${PROJECT_SOURCE_DIR}/usdeed/exports.map)
    target_link_options(${target} PRIVATE -Wl,--version-script=${map})
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${map})
  endif ()
  if (ED_TEST_SYMBOLS)
    add_test(NAME testSymbols_${target}
      COMMAND ${PROJECT_SOURCE_DIR}/tools/check_symbols.sh
        $<TARGET_FILE:${target}> ${CMAKE_CURRENT_SOURCE_DIR}/symbols.txt)
  endif ()
endfunction()

add_subdirectory(usdeed)
