cmake_minimum_required(VERSION 3.14)
project(StreamLib C)

option(USE_OPTIONAL "Enable the _Optional qualifier" OFF)
option(USE_FORTIFY "Enable Fortify memory-allocation checking" OFF)
option(USE_FLEX "Build and test Acorn flex buffer streams" OFF)
option(ENABLE_CLANG_TIDY "Run clang-tidy during compilation" OFF)
option(WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

include(FetchContent)

FetchContent_Declare(GKey GIT_REPOSITORY https://github.com/chrisbazley/GKeyLib.git GIT_TAG main)
if(CMAKE_C_COMPILER_ID STREQUAL "SDCC")
    # Use CBUtil's compact SDCC assertion header and matching runtime.
    FetchContent_Declare(CBUtil GIT_REPOSITORY https://github.com/chrisbazley/CBUtilLib.git
        GIT_TAG 69d5b1e2c53c63c2054175c48a5beb4c264d8982)
else()
    FetchContent_Declare(CBUtil GIT_REPOSITORY https://github.com/chrisbazley/CBUtilLib.git GIT_TAG main)
endif()

FetchContent_MakeAvailable(GKey CBUtil)

if(USE_FLEX)
    string(TOUPPER "${CMAKE_SYSTEM_NAME}" SYSTEM_NAME_UPPER)
    if(NOT USE_FORTIFY AND NOT SYSTEM_NAME_UPPER STREQUAL "RISCOS")
        message(FATAL_ERROR
            "Host USE_FLEX builds require USE_FORTIFY=ON for pseudo-flex")
    endif()

    FetchContent_Declare(OptionalAcornC
        GIT_REPOSITORY https://github.com/chrisbazley/OptionalAcornC.git
        GIT_TAG main)
    FetchContent_MakeAvailable(OptionalAcornC)

    if(USE_FORTIFY)
        FetchContent_Declare(CBPseudo
            GIT_REPOSITORY https://github.com/chrisbazley/CBPseudoLib.git
            GIT_TAG main)
        FetchContent_MakeAvailable(CBPseudo)
    endif()
endif()

if(USE_OPTIONAL)
    include(CheckCSourceCompiles)
    check_c_source_compiles("_Optional int *p; int main(void) { return p != 0; }"
        HAVE_C_OPTIONAL_QUALIFIER)
    if(NOT HAVE_C_OPTIONAL_QUALIFIER)
        message(FATAL_ERROR "USE_OPTIONAL requires compiler support for _Optional")
    endif()

    add_compile_definitions(USE_OPTIONAL)

    if(CMAKE_GENERATOR STREQUAL "Xcode")
        set(CMAKE_XCODE_ATTRIBUTE_RUN_CLANG_STATIC_ANALYZER "YES")
        set(CMAKE_XCODE_ATTRIBUTE_CLANG_ANALYZER_OTHER_FLAGS
            "-analyzer-checker optionality,core -analyzer-max-loop 32")
    endif()
endif()

if(USE_FORTIFY)
    FetchContent_Declare(Fortify
        GIT_REPOSITORY https://github.com/chrisbazley/Fortify.git
        GIT_TAG main
    )

    FetchContent_MakeAvailable(Fortify)
    link_libraries(Fortify)
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_XCODE_ATTRIBUTE_RUN_CLANG_STATIC_ANALYZER "YES")

if(MSVC)
    # MSVC equivalent of -Wall -Wextra is /W4
    add_compile_options(/W4 /wd4200 /wd4996 /wd4130)
elseif(NOT CMAKE_C_COMPILER_ID STREQUAL "SDCC")
    # For GCC and Clang
    add_compile_options(-Wall -Wextra -Wsign-compare -pedantic)
endif()

if(WARNINGS_AS_ERRORS AND CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    if(MSVC)
        add_compile_options(/WX)
    elseif(CMAKE_C_COMPILER_ID STREQUAL "SDCC")
        add_compile_options(--Werror)
    else()
        add_compile_options(-Werror)
        if(USE_OPTIONAL)
            add_compile_options(-Werror=null-to-nonoptional)
        endif()
    endif()
endif()

if(ENABLE_CLANG_TIDY AND CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang|AppleClang")
        message(FATAL_ERROR "ENABLE_CLANG_TIDY requires Clang")
    endif()

    find_program(CLANG_TIDY_EXE
        NAMES clang-tidy
        HINTS "/opt/homebrew/opt/llvm/bin"
    )

    if(NOT CLANG_TIDY_EXE)
        message(FATAL_ERROR
            "ENABLE_CLANG_TIDY is ON, but clang-tidy was not found")
    endif()

    set(CMAKE_C_CLANG_TIDY
        "${CLANG_TIDY_EXE}"
        # Keep the stream invariants expressed by assert visible to analysis;
        # this does not change NDEBUG for the compiler building Release code.
        "--extra-arg=-UNDEBUG"
        "--checks=-*,clang-analyzer-*,-clang-analyzer-security.insecureAPI.*"
        "--warnings-as-errors=clang-analyzer-*"
    )

    message(STATUS "clang-tidy: ${CLANG_TIDY_EXE}")
    message(STATUS "_Optional static analysis enabled")
endif()

set(SOURCES Reader.c ReaderGKey.c ReaderMem.c ReaderNull.c
             ReaderChar.c Reader16.c Reader32.c ReaderSeek.c
             Writer.c WriterGKey.c WriterMem.c WriterNull.c
             WriterHeap.c WriterGKC.c WriterChar.c Writer16.c Writer32.c WriterSeek.c)
if(NOT CMAKE_C_COMPILER_ID STREQUAL "SDCC")
    list(APPEND SOURCES ReaderRaw.c WriterRaw.c)
endif()
file(GLOB PUBLIC_HEADERS "*.h")
file(GLOB PRIVATE_HEADERS "Internal/*.h")

add_library(Stream STATIC ${SOURCES} ${PUBLIC_HEADERS} ${PRIVATE_HEADERS})
target_link_libraries(Stream PRIVATE GKey CBUtil)
if(CMAKE_C_COMPILER_ID STREQUAL "SDCC")
    target_compile_definitions(Stream PUBLIC STREAMLIB_NO_STDIO)
endif()

if(USE_FLEX)
    target_sources(Stream PRIVATE ReaderFlex.c WriterFlex.c)
    target_compile_definitions(Stream PUBLIC ACORN_FLEX)
    target_link_libraries(Stream PUBLIC OptionalAcornC)
    if(USE_FORTIFY)
        target_link_libraries(Stream PRIVATE CBPseudo)
    else()
        target_link_libraries(Stream PRIVATE flex)
    endif()
endif()
set_target_properties(Stream PROPERTIES
    PUBLIC_HEADER "${PUBLIC_HEADERS}"
    DEBUG_POSTFIX "dbg"
)

target_include_directories(Stream PUBLIC .)

target_compile_definitions(Stream PRIVATE
    $<$<AND:$<CONFIG:Debug>,$<NOT:$<C_COMPILER_ID:SDCC>>>:DEBUG_OUTPUT>
)

install(TARGETS Stream
    ARCHIVE DESTINATION lib
    PUBLIC_HEADER DESTINATION include
)

include(CTest)

# Dependency builds use the library without building its test suite.
if(BUILD_TESTING AND CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR
   AND IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests")
  add_subdirectory(tests)
endif()
