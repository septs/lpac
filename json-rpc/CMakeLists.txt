option(LPAC_BUILD_RPC_WASM "Build the JSON-RPC WebAssembly reactor" OFF)
set(LPAC_BUILD_RPC_WASM_ASYNCIFY ON CACHE BOOL "Always enable Asyncify for the JSON-RPC WebAssembly reactor" FORCE)
option(LPAC_BUILD_RPC_CFFI "Build the native JSON-RPC CFFI static library" OFF)
option(LPAC_BUILD_RPC_SCHEMA "Embed the generated OpenRPC schema" OFF)
option(LPAC_BUILD_RPC_DRIVER "Build JSON-RPC support for dynamically loaded eUICC drivers" OFF)

set(LPAC_BUILD_RPC_DRIVER_NAME "duplex-rpc" CACHE STRING "Build builtin driver name" FORCE)

if (LPAC_BUILD_RPC_CFFI AND (EMSCRIPTEN OR LPAC_DYNAMIC_LIBEUICC))
    message(FATAL_ERROR "LPAC_BUILD_RPC_CFFI requires a native build with static libeuicc")
elseif (LPAC_BUILD_RPC_WASM AND NOT EMSCRIPTEN)
    message(FATAL_ERROR "LPAC_BUILD_RPC_WASM requires Emscripten")
elseif ((LPAC_BUILD_RPC_CFFI OR LPAC_BUILD_RPC_WASM) AND (LPAC_BUILD_RPC_DRIVER OR LPAC_BUILD_RPC_SCHEMA))
    message(FATAL_ERROR "LPAC_BUILD_RPC_{CFFI,WASM} is incompatible with LPAC_BUILD_RPC_{DRIVER,SCHEMA}")
endif ()

set(LPAC_RPC_SOURCES
        rpc_core.c
        cjson_ex.c
        driver.c
        applet/builtin.c
        applet/utility.c
        applet/es9p.c
        applet/es10a.c
        applet/es10b.c
        applet/es10c.c
        applet/euicc.c
        applet/euicc_certificate.c
        applet/helpers.c
        applet/interface_apdu.c)

if (LPAC_BUILD_RPC_DRIVER AND NOT EMSCRIPTEN)
    list(APPEND LPAC_RPC_SOURCES applet/driver_loader.c)
endif ()

add_library(lpac-rpc-runtime OBJECT ${LPAC_RPC_SOURCES})
target_compile_features(lpac-rpc-runtime PRIVATE c_std_11)
target_link_libraries(lpac-rpc-runtime PRIVATE lpac-utils)
target_include_directories(lpac-rpc-runtime PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(lpac-rpc-runtime PRIVATE LPAC_BUILD_RPC_DRIVER_NAME="${LPAC_BUILD_RPC_DRIVER_NAME}")
target_compile_options(lpac-rpc-runtime PUBLIC -Wall -Wextra -Wpedantic -Werror)

add_library(lpac-rpc STATIC)
target_link_libraries(lpac-rpc PRIVATE lpac-utils)
target_sources(lpac-rpc PRIVATE $<TARGET_OBJECTS:lpac-rpc-runtime>)
target_include_directories(lpac-rpc PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(lpac-rpc PUBLIC -Wall -Wextra -Wpedantic -Werror)

if (LPAC_BUILD_RPC_DRIVER AND NOT EMSCRIPTEN)
    target_link_libraries(lpac-rpc-runtime PRIVATE euicc-driver-loader)
    target_link_libraries(lpac-rpc PRIVATE euicc-driver-loader)
endif ()

if (LPAC_BUILD_RPC_CFFI)
    include(GNUInstallDirs)
    set_property(TARGET lpac-rpc-runtime PROPERTY POSITION_INDEPENDENT_CODE ON)

    add_library(lpac-rpc-cffi STATIC ffi_lib.c $<TARGET_OBJECTS:lpac-rpc-runtime>)
    add_dependencies(lpac-rpc-cffi lpac-rpc-runtime)
    target_include_directories(
            lpac-rpc-cffi
            PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/lpac-rpc>
            PRIVATE ${CMAKE_SOURCE_DIR})
    target_link_libraries(lpac-rpc-cffi PRIVATE lpac-utils)
    if (MSVC)
        target_link_options(lpac-rpc-cffi INTERFACE "/WHOLEARCHIVE:$<TARGET_FILE:lpac-rpc-cffi>")
    elseif (APPLE)
        target_link_options(lpac-rpc-cffi INTERFACE "-Wl,-force_load,$<TARGET_FILE:lpac-rpc-cffi>")
    elseif (CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_link_options(
                lpac-rpc-cffi
                INTERFACE
                "-Wl,--whole-archive,$<TARGET_FILE:lpac-rpc-cffi>,--no-whole-archive")
    else ()
        message(FATAL_ERROR "LPAC_BUILD_RPC_CFFI requires a linker with whole-archive support")
    endif ()
    target_sources(lpac-rpc-cffi PUBLIC FILE_SET public_headers TYPE HEADERS BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR} FILES ffi_lib.h)
    target_compile_options(lpac-rpc-cffi PUBLIC -Wall -Wextra -Wpedantic -Werror)
    install(
            TARGETS lpac-rpc-cffi
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT lpac-rpc-cffi
            FILE_SET public_headers DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/lpac-rpc COMPONENT lpac-rpc-cffi)
endif ()

if (NOT LPAC_BUILD_LIBEUICC_ONLY AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    # Build the schema artifacts as a standalone target, independently of whether the runtime embeds them.
    set(OPENRPC_SERVER_SCHEMA "${CMAKE_CURRENT_BINARY_DIR}/openrpc-server.json")
    set(OPENRPC_SERVER_TEMPLATE "${CMAKE_CURRENT_SOURCE_DIR}/schema.server.json")
    set(OPENRPC_CLIENT_SCHEMA "${CMAKE_CURRENT_BINARY_DIR}/openrpc-client.json")
    set(OPENRPC_CLIENT_TEMPLATE "${CMAKE_CURRENT_SOURCE_DIR}/schema.client.json")

    if (NOT CMAKE_CROSSCOMPILING)
        add_executable(lpac-rpc-schema-generator rpc_schema_generator.c rpc_schema.c ${LPAC_RPC_SOURCES})
        target_compile_definitions(lpac-rpc-schema-generator PRIVATE RPC_SCHEMA_GENERATOR LPAC_BUILD_RPC_DRIVER_NAME="${LPAC_BUILD_RPC_DRIVER_NAME}")
        target_compile_options(lpac-rpc-schema-generator PRIVATE -Wall -Wextra -Wconversion)
        target_include_directories(lpac-rpc-schema-generator PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(lpac-rpc-schema-generator PRIVATE lpac-utils)
        if (LPAC_BUILD_RPC_DRIVER AND NOT (LPAC_BUILD_RPC_WASM OR LPAC_BUILD_RPC_CFFI))
            target_link_libraries(lpac-rpc-schema-generator PRIVATE euicc-driver-loader)
        endif ()

        add_custom_command(
                OUTPUT "${OPENRPC_SERVER_SCHEMA}" "${OPENRPC_CLIENT_SCHEMA}"
                COMMAND "$<TARGET_FILE:lpac-rpc-schema-generator>" "${OPENRPC_SERVER_TEMPLATE}" "${OPENRPC_SERVER_SCHEMA}"
                COMMAND "$<TARGET_FILE:lpac-rpc-schema-generator>" "${OPENRPC_CLIENT_TEMPLATE}" "${OPENRPC_CLIENT_SCHEMA}"
                DEPENDS lpac-rpc-schema-generator "${OPENRPC_SERVER_TEMPLATE}" "${OPENRPC_CLIENT_TEMPLATE}"
                rpc_schema_generator.c rpc_schema.c rpc_schema.h ${LPAC_RPC_SOURCES}
                VERBATIM)
        add_custom_target(openrpc-schema DEPENDS "${OPENRPC_SERVER_SCHEMA}" "${OPENRPC_CLIENT_SCHEMA}")
    endif ()

    # OpenRPC embedding requires assembler support and either a native generator or
    # schema documents generated by a separate native build.
    if (LPAC_BUILD_RPC_SCHEMA)
        enable_language(ASM)

        if (CMAKE_CROSSCOMPILING)
            if (NOT EXISTS "${OPENRPC_SERVER_SCHEMA}" OR NOT EXISTS "${OPENRPC_CLIENT_SCHEMA}")
                message(FATAL_ERROR "OpenRPC documents are missing from ${CMAKE_CURRENT_BINARY_DIR}; generate them with a native build first")
            endif ()
        else ()
            add_dependencies(lpac-rpc-runtime openrpc-schema)
        endif ()

        set(LPAC_RPC_ASSEMBLY "${CMAKE_CURRENT_BINARY_DIR}/openrpc_data.S")
        configure_file(openrpc_data.S.in "${LPAC_RPC_ASSEMBLY}" @ONLY)
        target_sources(lpac-rpc-runtime PRIVATE "${LPAC_RPC_ASSEMBLY}")
        target_compile_definitions(lpac-rpc-runtime PRIVATE LPAC_OPENRPC_DATA_SECTION)
    endif ()
endif ()

# The Emscripten reactor is an optional standalone target, separate from the native CLI.
if (EMSCRIPTEN AND LPAC_BUILD_RPC_WASM)
    include(GNUInstallDirs)
    target_compile_definitions(euicc PRIVATE LIBEUICC_REDUCED_STDLIB_CALL)
    add_executable(lpac-rpc-wasm ${LPAC_RPC_SOURCES} ffi_wasm.c)
    target_compile_features(lpac-rpc-wasm PRIVATE c_std_11)
    target_include_directories(lpac-rpc-wasm PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(lpac-rpc-wasm PRIVATE lpac-utils)
    target_compile_options(lpac-rpc-wasm PUBLIC -Wall -Wextra -Wpedantic -Werror)
    target_link_options(
            lpac-rpc-wasm
            PRIVATE
            "--no-entry"
            "-flto"
            "-sSTACK_SIZE=16384" # 16 KiB
            "-sINITIAL_MEMORY=1114112" # 17 pages = 1088 KiB
            "-sMALLOC=dlmalloc"
            "-sPURE_WASI=0"
            "-sFILESYSTEM=0"
            "-sSTANDALONE_WASM=1"
            "-sSUPPORT_ERRNO=0"
            "-sSUPPORT_LONGJMP=0"
            "-sERROR_ON_UNDEFINED_SYMBOLS=0"
            "-sEXPORTED_FUNCTIONS=_malloc,_free"
            "-sASYNCIFY=1"
            "-sASYNCIFY_IMPORTS=lpac_rpc_client")
    set_target_properties(lpac-rpc-wasm PROPERTIES OUTPUT_NAME "lpac-rpc" SUFFIX ".wasm")
    add_custom_command(TARGET lpac-rpc-wasm POST_BUILD COMMAND
            "${CMAKE_COMMAND}" "-DWASM_FILE=$<TARGET_FILE:lpac-rpc-wasm>" -P
            "${CMAKE_SOURCE_DIR}/cmake/no-wasi.cmake"
            VERBATIM)
    install(TARGETS lpac-rpc-wasm RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT lpac-rpc-wasm)
endif ()
