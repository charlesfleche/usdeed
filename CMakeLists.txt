cmake_minimum_required(VERSION 3.14)

project(usdeed)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)  # Maybe match USD and stay 17 ?
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_definitions(
    -DTBB_SUPPRESS_DEPRECATED_MESSAGES=1
)
add_compile_options(
  #    -flto  # TODO: add later
    # -fvisibility=hidden
    -pedantic-errors
    # -Wabi
    -Wall
    -Wcast-align
    -Wcast-qual
    -Wdouble-promotion
    -Wduplicated-cond
    # -Werror  # TODO: ensure this on CI
    -Wextra
    -Wformat
    -Wformat-nonliteral
    -Wformat-security
    -Winvalid-pch
    -Wlogical-op
    -Wmissing-declarations
    -Wmissing-format-attribute
    -Wmissing-include-dirs
    -Wno-deprecated  # TODO: remove
    -Wnull-dereference
    -Wodr
    -Wpedantic
    -Wpointer-arith
    -Wredundant-decls
    -Wshadow
    -Wsuggest-final-methods
    -Wsuggest-final-types
    -Wsuggest-override
    -Wswitch-default
    -Wswitch-enum
    -Wuseless-cast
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
include(${USD_ROOT}/pxrConfig.cmake)

find_package(glfw3 3.4 REQUIRED)
find_package(OpenGL REQUIRED)

add_subdirectory(extern)
add_subdirectory(usdeed)
