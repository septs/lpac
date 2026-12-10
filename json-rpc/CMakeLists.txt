# Shared JSON-RPC implementation sources for native and WebAssembly targets.
option(LPAC_BUILD_OPENRPC_SCHEMA "Build and embed the OpenRPC schema" ON)

set(LPAC_RPC_SOURCES
        rpc_core.c
        cjson_ex.c
        driver.c
        applet/builtin.c
        applet/es9p.c
        applet/utils.c
        applet/es10a.c
        applet/es10b.c
        applet/es10c.c
        applet/euicc.c
)

if (NOT EMSCRIPTEN)
    list(APPEND LPAC_RPC_SOURCES applet/euicc_driver.c)
endif ()

# The CLI links the runtime objects directly; lpac-rpc packages them as a static library.
add_library(lpac-rpc-runtime OBJECT ${LPAC_RPC_SOURCES})
target_link_libraries(lpac-rpc-runtime PRIVATE cjson-ext euicc lpac-utils)
if (NOT EMSCRIPTEN)
    target_link_libraries(lpac-rpc-runtime PRIVATE euicc-driver-loader)
endif ()
target_include_directories(lpac-rpc-runtime PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})

add_library(lpac-rpc STATIC)
target_link_libraries(lpac-rpc PRIVATE cjson-ext euicc lpac-utils)
if (NOT EMSCRIPTEN)
    target_link_libraries(lpac-rpc PRIVATE euicc-driver-loader)
endif ()
target_sources(lpac-rpc PRIVATE $<TARGET_OBJECTS:lpac-rpc-runtime>)
target_include_directories(lpac-rpc PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})

include(${CMAKE_SOURCE_DIR}/cmake/git-version.cmake)
if (NOT DEFINED LPAC_VERSION)
    set(LPAC_VERSION ${CMAKE_PROJECT_VERSION})
endif ()
target_compile_definitions(lpac-rpc-runtime PRIVATE LPAC_VERSION="${LPAC_VERSION}")

# OpenRPC embedding requires assembler support and a runnable, non-WASM generator.
if (LPAC_BUILD_LIBEUICC_ONLY OR EMSCRIPTEN)
    set(LPAC_OPENRPC_SCHEMA_BUILD_SUPPORTED FALSE)
elseif (NOT MSVC AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    enable_language(ASM)
    set(LPAC_OPENRPC_SCHEMA_BUILD_SUPPORTED TRUE)
endif ()

# Generate and embed the OpenRPC document when requested and supported.
if (LPAC_BUILD_OPENRPC_SCHEMA AND LPAC_OPENRPC_SCHEMA_BUILD_SUPPORTED)
    add_executable(lpac-rpc-schema-generator rpc_schema_generator.c rpc_schema.c ${LPAC_RPC_SOURCES})
    target_compile_definitions(lpac-rpc-schema-generator PRIVATE RPC_SCHEMA_GENERATOR LPAC_VERSION="${LPAC_VERSION}")
    target_compile_options(lpac-rpc-schema-generator PRIVATE -Wall -Wextra -Wconversion)
    target_include_directories(lpac-rpc-schema-generator PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(lpac-rpc-schema-generator PRIVATE lpac-utils euicc-driver-loader)
    set(LPAC_RPC_SCHEMA_GENERATOR_DEPENDENCY lpac-rpc-schema-generator)

    set(LPAC_OPENRPC_SERVER_SCHEMA "${CMAKE_CURRENT_BINARY_DIR}/openrpc-server.json")
    set(LPAC_OPENRPC_CLIENT_SCHEMA "${CMAKE_CURRENT_BINARY_DIR}/openrpc-client.json")
    set(LPAC_OPENRPC_ASSEMBLY "${CMAKE_CURRENT_BINARY_DIR}/openrpc_data.S")
    configure_file(openrpc_data.S.in "${LPAC_OPENRPC_ASSEMBLY}" @ONLY)
    add_custom_command(
            OUTPUT "${LPAC_OPENRPC_SERVER_SCHEMA}" "${LPAC_OPENRPC_CLIENT_SCHEMA}"
            COMMAND "$<TARGET_FILE:lpac-rpc-schema-generator>"
            "${CMAKE_CURRENT_SOURCE_DIR}/schema.server.json" "${LPAC_OPENRPC_SERVER_SCHEMA}"
            COMMAND "$<TARGET_FILE:lpac-rpc-schema-generator>"
            "${CMAKE_CURRENT_SOURCE_DIR}/schema.client.json" "${LPAC_OPENRPC_CLIENT_SCHEMA}"
            DEPENDS ${LPAC_RPC_SCHEMA_GENERATOR_DEPENDENCY}
            "${CMAKE_CURRENT_SOURCE_DIR}/schema.server.json" "${CMAKE_CURRENT_SOURCE_DIR}/schema.client.json"
            rpc_schema_generator.c rpc_schema.c rpc_schema.h ${LPAC_RPC_SOURCES}
            VERBATIM
    )
    add_custom_target(openrpc-schema ALL DEPENDS "${LPAC_OPENRPC_SERVER_SCHEMA}" "${LPAC_OPENRPC_CLIENT_SCHEMA}")
    add_dependencies(lpac-rpc openrpc-schema)
    target_sources(lpac-rpc-runtime PRIVATE "${LPAC_OPENRPC_ASSEMBLY}")
    target_compile_definitions(lpac-rpc-runtime PRIVATE LPAC_OPENRPC_DATA_SECTION)
    add_dependencies(lpac-rpc-runtime openrpc-schema)
endif ()

# The Emscripten reactor is an optional standalone target, separate from the native CLI.
if (EMSCRIPTEN AND LPAC_BUILD_RPC_WASM)
    target_compile_definitions(euicc PRIVATE LIBEUICC_REDUCED_STDLIB_CALL)
    add_executable(lpac-rpc-wasm ${LPAC_RPC_SOURCES} emscripten.c)
    target_compile_definitions(lpac-rpc-wasm PRIVATE LPAC_VERSION="${LPAC_VERSION}")
    target_compile_options(lpac-rpc-wasm PRIVATE "$<$<CONFIG:MinSizeRel>:-Oz>")
    target_include_directories(lpac-rpc-wasm PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(lpac-rpc-wasm PRIVATE cjson-ext euicc lpac-utils)
    find_program(WASM_OBJDUMP_EXECUTABLE NAMES wasm-objdump REQUIRED)
    target_link_options(lpac-rpc-wasm PRIVATE
            "$<$<CONFIG:MinSizeRel>:-Oz>"
            "--no-entry"
            "-sSTACK_SIZE=65536" # 64 KiB
            "-sINITIAL_MEMORY=196608" # 3 pages = 192 KiB
            "-sPURE_WASI=0"
            "-sFILESYSTEM=0"
            "-sSTANDALONE_WASM=1"
            "-sERROR_ON_UNDEFINED_SYMBOLS=0"
            "-sEXPORTED_FUNCTIONS=_malloc,_free"
    )
    set_target_properties(lpac-rpc-wasm PROPERTIES OUTPUT_NAME "lpac-rpc" SUFFIX ".wasm")
    add_custom_command(TARGET lpac-rpc-wasm POST_BUILD
            COMMAND "${CMAKE_COMMAND}"
            "-DWASM_OBJDUMP=${WASM_OBJDUMP_EXECUTABLE}"
            "-DWASM_FILE=$<TARGET_FILE:lpac-rpc-wasm>"
            -P "${CMAKE_SOURCE_DIR}/cmake/no-wasi.cmake"
            VERBATIM
    )
endif ()