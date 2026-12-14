if(CMAKE_C_COMPILER_ID STREQUAL "SDCC")
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    find_program(UCSIM_Z80_EXECUTABLE NAMES ucsim_z80)
    if(NOT UCSIM_Z80_EXECUTABLE)
        message(FATAL_ERROR "SDCC tests require ucsim_z80 on PATH")
    endif()

    # Reuse the existing suites that do not require a host filesystem.
    function(add_stream_sdcc_test name source entry_point)
        add_executable(${name} ${source} "${cbutil_SOURCE_DIR}/tests/sdcc/runtime.c")
        target_compile_definitions(${name} PRIVATE TEST_FUNCTION=${entry_point})
        target_link_libraries(${name} PRIVATE Stream CBUtil)
        target_link_options(${name} PRIVATE --data-loc 0xf000)
        add_test(NAME ${name}
            COMMAND "${Python3_EXECUTABLE}" "${cbutil_SOURCE_DIR}/tests/sdcc/run.py"
                "${UCSIM_Z80_EXECUTABLE}" "$<TARGET_FILE:${name}>")
        set_tests_properties(${name} PROPERTIES TIMEOUT 65)
    endfunction()

    add_stream_sdcc_test(StreamReaderNullTests RNullTest.c ReaderNull_tests)
    add_stream_sdcc_test(StreamMemoryTests RWTest.c ReaderWriter_tests)
    add_stream_sdcc_test(StreamReaderTests ReaderTest.c Reader_tests)
    add_stream_sdcc_test(StreamWriterTests WriterTest.c Writer_tests)
    add_stream_sdcc_test(StreamWriterGKCTests WGKCTest.c WriterGKC_tests)
    return()
endif()

file(GLOB SOURCES "*.c")
file(GLOB PRIVATE_HEADERS "*.h")

add_executable(StreamTests ${SOURCES} ${PRIVATE_HEADERS})
target_link_libraries(StreamTests PRIVATE Stream GKey CBUtil)
if(USE_FLEX AND USE_FORTIFY)
    target_link_libraries(StreamTests PRIVATE CBPseudo)
endif()
add_test(NAME "StreamTests" COMMAND StreamTests)
