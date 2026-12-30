
cmake_minimum_required(VERSION 3.10)
project(azi_project C)

include(GNUInstallDirs)

# Use C11
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Option to build shared libraries (ON -> .so/.dylib, OFF -> .a)
option(BUILD_SHARED_LIBS "Build shared libraries" ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)


add_compile_options(
  -ffp-contract=off            # disable FMA contractions (changes rounding)
  -fexcess-precision=standard  # consistent intermediate precision
  -fno-fast-math               # keep IEEE semantics; avoid reassociation etc.
  -fno-associative-math
  -fno-reciprocal-math
  -fno-unsafe-math-optimizations
  -Werror
)

# C warnings shared by GCC and Clang.
if (CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(
        -Wall
        -Wextra
        -Wpedantic
        -Wshadow
        -Wpointer-arith
        -Wcast-qual
        -Wcast-align
        -Wmissing-prototypes
        -Wstrict-prototypes
        -Wconversion
        -Wsign-conversion
        -Wformat=2
        -Wundef
        -Wwrite-strings
        -Wswitch-enum
        -Wswitch-default
        -Wimplicit-fallthrough
        -Wmissing-field-initializers
        -Wnull-dereference
        -Wdouble-promotion
        -Wold-style-definition
        -Wmissing-declarations
        -Wredundant-decls
        -Wbad-function-cast
        -Wnested-externs
        -Wformat-security
        -Wsign-compare
        -Warray-bounds
        -Wvla
        -Wfloat-equal
    )
endif()

# Additional warnings supported specifically by GCC.
if (CMAKE_C_COMPILER_ID STREQUAL "GNU")
    add_compile_options(
        -Wrestrict
        -Wstringop-overflow=4
        -Wstringop-truncation
        -Wformat-overflow=2
        -Wformat-truncation=2
        -Wshift-overflow=2
        -Wvla-larger-than=8192
        -Walloca-larger-than=1024
        -Wstrict-overflow=3
        -Warray-bounds=2
        -Wlogical-op
        -Wduplicated-cond
        -Wduplicated-branches
    )
endif()

# ---------- Library: myazi ----------
add_library(myparse STATIC
    src/parseutil.c
)
target_include_directories(myparse
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
 )
add_library(myazi
    src/libmyazi.c
)

target_include_directories(myazi
    PUBLIC
        ${CMAKE_SOURCE_DIR}/inc
)
target_link_libraries(myazi PUBLIC m)

add_library(cosinefit
    src/cosine_fit_math.c
)
target_include_directories(cosinefit
    PUBLIC
        ${CMAKE_SOURCE_DIR}/inc
)
target_link_libraries(cosinefit PRIVATE m)

# Define GNU extensions for glibc (e.g., tm_gmtoff)
target_compile_definitions(myazi PRIVATE _GNU_SOURCE)

# ---------- Executable: azi ----------
add_executable(azi
    src/azi.c
    src/solar_cli.c
)
add_executable(sun
    src/sun.c
    src/solar_cli.c
)

add_executable(noon
    src/noon.c
)

add_executable(cosine_fit
    src/cosine_fit.c
    src/fit_io.c
)
add_executable(function_fit
    src/function_fit.c
    src/function_fit_expression.c
    src/fit_io.c
)
target_include_directories(function_fit PRIVATE ${CMAKE_SOURCE_DIR}/inc)

# Define GNU extensions for the executable as well
target_compile_definitions(azi PRIVATE _GNU_SOURCE)
target_compile_definitions(noon PRIVATE _GNU_SOURCE)
target_compile_definitions(sun PRIVATE _GNU_SOURCE)

# Link against libmyazi and libm (math)
target_link_libraries(azi PRIVATE myazi myparse)
target_link_libraries(noon PRIVATE myazi myparse)
target_link_libraries(sun PRIVATE myazi myparse)
target_link_libraries(cosine_fit PRIVATE cosinefit myparse m)
target_link_libraries(function_fit PRIVATE myparse m)

# Libraries and executables
install(TARGETS myazi cosinefit azi noon cosine_fit function_fit
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})

# Public C headers
install(DIRECTORY inc/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        FILES_MATCHING PATTERN "*.h")

# ---------- Optional: output directories ----------
# set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
# set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
# set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

include(CTest)
enable_testing()
add_subdirectory(tests)

find_package(Doxygen QUIET)
if (DOXYGEN_FOUND)
    set(DOXYGEN_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/docs")
    set(DOXYGEN_GENERATE_HTML YES)
    set(DOXYGEN_GENERATE_LATEX NO)
    set(DOXYGEN_RECURSIVE YES)
    set(DOXYGEN_EXTRACT_ALL YES)
    set(DOXYGEN_DOTFILE_DIRS "${CMAKE_BINARY_DIR}/docs")

    add_custom_target(cmake-dependency-graph
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/docs"
        COMMAND ${CMAKE_COMMAND}
            "--graphviz=${CMAKE_BINARY_DIR}/docs/target-dependencies.dot"
            "${CMAKE_BINARY_DIR}"
        COMMENT "Generating the CMake target dependency graph"
        VERBATIM
    )

    doxygen_add_docs(doxygen
        ${PROJECT_SOURCE_DIR}/docs/mainpage.dox
        ${PROJECT_SOURCE_DIR}/inc
        ${PROJECT_SOURCE_DIR}/src
        COMMENT "Generating API documentation with Doxygen"
    )
    add_dependencies(doxygen cmake-dependency-graph)
else()
    add_custom_target(doxygen
        COMMAND ${CMAKE_COMMAND} -E echo "Doxygen not found"
        COMMAND ${CMAKE_COMMAND} -E false
        COMMENT "Doxygen is required for the doxygen target"
    )
endif()

find_program(CLANG_TIDY_EXE
    NAMES
        clang-tidy-19
        clang-tidy-18
        clang-tidy-17
        clang-tidy-16
        clang-tidy-15
        clang-tidy
)

file(GLOB_RECURSE TIDY_SOURCES CONFIGURE_DEPENDS
    ${PROJECT_SOURCE_DIR}/src/*.c
    ${PROJECT_SOURCE_DIR}/inc/*.h
    ${PROJECT_SOURCE_DIR}/tests/*.c
)

if (CLANG_TIDY_EXE)
    add_custom_target(clang-tidy
        COMMAND ${CLANG_TIDY_EXE}
            -p ${CMAKE_BINARY_DIR}
            --extra-arg=-Wno-unknown-warning-option
            --extra-arg=-Wno-error=unknown-warning-option
            ${TIDY_SOURCES}
        COMMENT "Running clang-tidy over C sources"
    )
else()
    add_custom_target(clang-tidy
        COMMAND ${CMAKE_COMMAND} -E echo "clang-tidy not found"
        COMMAND ${CMAKE_COMMAND} -E false
        COMMENT "clang-tidy is required for clang-tidy target"
    )
endif()

