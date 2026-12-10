if (NOT DEFINED WASM_FILE)
    message(FATAL_ERROR "The 'WASM_FILE' MUST be provided")
endif ()

find_program(OBJDUMP_EXEC NAMES wasm-objdump REQUIRED)

execute_process(
        COMMAND "${OBJDUMP_EXEC}" --details --section=import "${WASM_FILE}"
        OUTPUT_VARIABLE OBJDUMP_OUTPUT OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE OBJDUMP_RESULT)

if (OBJDUMP_RESULT EQUAL 0 AND OBJDUMP_OUTPUT MATCHES "wasi_snapshot_preview")
    message(FATAL_ERROR "WASI imports are not allowed in ${WASM_FILE}")
elseif (NOT OBJDUMP_RESULT EQUAL 0)
    message(FATAL_ERROR "Failed to inspect ${WASM_FILE} with wasm-objdump: ${OBJDUMP_ERROR}")
endif ()
