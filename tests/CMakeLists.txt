find_package(Criterion REQUIRED)
find_package(Python3 COMPONENTS Interpreter REQUIRED)

add_custom_target(rebuild-fixture
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/rebuild_fixture.py"
        --lpac "$<TARGET_FILE:lpac>"
        --fixture-dir "${CMAKE_SOURCE_DIR}/tests/fixtures"
    DEPENDS lpac
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "Rebuild JSON-RPC fixtures using lpac"
    VERBATIM)

if (NOT LPAC_BUILD_LIBEUICC_ONLY)
    add_executable(lpac-utils-tests utils_test.c)
    target_compile_options(lpac-utils-tests PRIVATE -Wall -Wextra -Wconversion)
    target_link_libraries(lpac-utils-tests PRIVATE lpac-utils Criterion::Criterion)

    add_executable(lpac-tests applet_test.c)
    target_compile_options(lpac-tests PRIVATE -Wall -Wextra -Wconversion)
    target_link_libraries(lpac-tests PRIVATE lpac-lib lpac-internal Criterion::Criterion)

    set(LPAC_RPC_TEST_COMMON_SOURCES rpc_shared_test.c ${CMAKE_SOURCE_DIR}/json-rpc/rpc_schema.c)

    add_executable(lpac-rpc-core-tests ${LPAC_RPC_TEST_COMMON_SOURCES} rpc_core_test.c)
    target_sources(lpac-rpc-core-tests PRIVATE $<TARGET_OBJECTS:lpac-rpc-runtime>)
    target_compile_options(lpac-rpc-core-tests PRIVATE -Wall -Wextra -Wconversion)
    target_include_directories(lpac-rpc-core-tests PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/json-rpc)
    target_link_libraries(lpac-rpc-core-tests PRIVATE lpac-utils euicc cjson-ext Criterion::Criterion)
    if (TARGET euicc-driver-loader)
        target_link_libraries(lpac-rpc-core-tests PRIVATE euicc-driver-loader)
    endif ()
    target_compile_definitions(lpac-rpc-core-tests PRIVATE
        LPAC_RPC_FIXTURE_DIR=\"${CMAKE_SOURCE_DIR}/tests/fixtures\"
    )
    add_test(NAME lpac-rpc-core-tests COMMAND lpac-rpc-core-tests)

    if (LPAC_BUILD_RPC_CFFI)
        add_executable(lpac-rpc-cffi-tests ${LPAC_RPC_TEST_COMMON_SOURCES} rpc_cffi_test.c)
        target_compile_options(lpac-rpc-cffi-tests PRIVATE -Wall -Wextra -Wconversion)
        target_include_directories(lpac-rpc-cffi-tests PRIVATE
            ${CMAKE_SOURCE_DIR}
            ${CMAKE_SOURCE_DIR}/json-rpc
            ${CMAKE_SOURCE_DIR}/cjson-ext
        )
        target_compile_definitions(lpac-rpc-cffi-tests PRIVATE
            LPAC_RPC_FIXTURE_DIR=\"${CMAKE_SOURCE_DIR}/tests/fixtures\"
        )
        target_link_libraries(lpac-rpc-cffi-tests PRIVATE
            lpac-rpc-cffi lpac-utils cjson Criterion::Criterion)
        add_test(NAME lpac-rpc-cffi-tests COMMAND lpac-rpc-cffi-tests)
    endif ()

    if (NOT EMSCRIPTEN)
        add_executable(lpac-rpc-emscripten-tests ${LPAC_RPC_TEST_COMMON_SOURCES}
            rpc_emscripten_test.c ${CMAKE_SOURCE_DIR}/json-rpc/ffi_wasm.c)
        target_sources(lpac-rpc-emscripten-tests PRIVATE $<TARGET_OBJECTS:lpac-rpc-runtime>)
        target_compile_options(lpac-rpc-emscripten-tests PRIVATE -Wall -Wextra -Wconversion)
        target_include_directories(lpac-rpc-emscripten-tests PRIVATE
            ${CMAKE_SOURCE_DIR}
            ${CMAKE_SOURCE_DIR}/json-rpc
        )
        target_compile_definitions(lpac-rpc-emscripten-tests PRIVATE
            LPAC_RPC_FIXTURE_DIR=\"${CMAKE_SOURCE_DIR}/tests/fixtures\"
        )
        set_source_files_properties(${CMAKE_SOURCE_DIR}/json-rpc/ffi_wasm.c
            PROPERTIES COMPILE_DEFINITIONS "__EMSCRIPTEN__;EMSCRIPTEN_KEEPALIVE=")
        target_link_libraries(lpac-rpc-emscripten-tests PRIVATE lpac-utils euicc cjson-ext Criterion::Criterion)
        if (TARGET euicc-driver-loader)
            target_link_libraries(lpac-rpc-emscripten-tests PRIVATE euicc-driver-loader)
        endif ()
        add_test(NAME lpac-rpc-emscripten-tests COMMAND lpac-rpc-emscripten-tests)
    endif ()

    add_test(NAME lpac-utils-tests COMMAND lpac-utils-tests)
    add_test(NAME lpac-tests COMMAND lpac-tests)
endif ()

add_executable(libeuicc-tests libeuicc_test.c)
target_compile_options(libeuicc-tests PRIVATE -Wall -Wextra -Wconversion)
target_link_libraries(libeuicc-tests PRIVATE euicc euicc-internal Criterion::Criterion)

add_test(NAME libeuicc-tests COMMAND libeuicc-tests)

