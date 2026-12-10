if (NOT DEFINED WASM_OBJDUMP OR NOT DEFINED WASM_FILE)
    message(FATAL_ERROR "WASM_OBJDUMP and WASM_FILE must be provided")
endif ()

execute_process(
        COMMAND "${WASM_OBJDUMP}" --details --section=import "${WASM_FILE}"
        RESULT_VARIABLE WASM_OBJDUMP_RESULT
        OUTPUT_VARIABLE WASM_OBJDUMP_OUTPUT
        ERROR_VARIABLE WASM_OBJDUMP_ERROR
)

if (NOT "${WASM_OBJDUMP_RESULT}" STREQUAL "0")
    message(FATAL_ERROR "Failed to inspect ${WASM_FILE} with wasm-objdump: ${WASM_OBJDUMP_ERROR}")
endif ()

if (WASM_OBJDUMP_OUTPUT MATCHES "wasi_snapshot_preview")
    message(FATAL_ERROR "WASI imports are not allowed in ${WASM_FILE}")
else ()
    message(STATUS "No WASI imports found in ${WASM_FILE}")
endif ()