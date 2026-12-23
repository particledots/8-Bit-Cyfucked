# The 8-Bit Cyfucked engine. Plain C++17, no JUCE, no plugin code: the module's circuit (Circuit.h), the scales (Scales.h),
# the CC stream (CcStream, from Func Tione) and the whole engine: song position, keys, notes, CVs (Engine).

add_library(cyf_engine STATIC
    src/CcStream.cpp
    src/Engine.cpp
)

target_include_directories(cyf_engine PUBLIC include)
target_compile_features(cyf_engine PUBLIC cxx_std_17)

if(CYF_BUILD_TESTS)
    add_executable(cyf_engine_test tests/engine_test.cpp)
    target_link_libraries(cyf_engine_test PRIVATE cyf_engine)
    add_test(NAME engine COMMAND cyf_engine_test)

    # Songs made with 0.1.0 sound the same: today's engine against a frozen copy of the 0.1.0 one.
    add_executable(cyf_unchanged_test tests/unchanged_test.cpp tests/frozen-0.1.0/Engine.cpp tests/frozen-0.1.0/CcStream.cpp)
    target_include_directories(cyf_unchanged_test PRIVATE tests/frozen-0.1.0)
    target_link_libraries(cyf_unchanged_test PRIVATE cyf_engine)
    add_test(NAME unchanged COMMAND cyf_unchanged_test)

    # Writes the engine's real MIDI stream to stdout; the mapper test (Node.js) feeds it through the Scripter mapper.
    add_executable(cyf_ccdump tests/ccdump.cpp)
    target_link_libraries(cyf_ccdump PRIVATE cyf_engine)

    find_program(NODE_EXE node)
    if(NODE_EXE)
        add_test(NAME mapper
                 COMMAND ${CMAKE_COMMAND} -E env
                         CYF_CCDUMP=$<TARGET_FILE:cyf_ccdump>
                         ${NODE_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mapper_test.js
                         ${CMAKE_SOURCE_DIR}/tools/mapper/Cyfucked-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/FuncTione-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Ogdoad-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Cellomata-Mapper.js)
    endif()
endif()
