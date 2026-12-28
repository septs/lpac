add_library(lpac-utils SHARED lpac/utils.c)
install(TARGETS lpac-utils
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
target_link_libraries(lpac-utils PUBLIC ${CJSON_LIBRARY} cjson-ext euicc)
target_compile_options(lpac-utils PRIVATE -Wall -Wextra)

if(WIN32)
    # Only useful on Windows, and will lead to invalid arguments on ld.gold.
    target_compile_definitions(lpac-utils PRIVATE LPAC_UTILS_BUILD)
    target_link_options(lpac-utils PRIVATE "LINKER:--export-all-symbols")
    # FIXME: Glibc since 2.17 have move clock_* from librt to libc so
    #        single-thread program can use these functions without the
    #        overheads associated with multi-thread support.
    #        But MinGW doesn't.
    if(MINGW)
        execute_process(
            COMMAND "${CMAKE_C_COMPILER}" -print-file-name=libwinpthread.a
            OUTPUT_VARIABLE WINPTHREAD_STATIC_LIBRARY
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE WINPTHREAD_QUERY_RESULT
        )
        if(NOT WINPTHREAD_QUERY_RESULT STREQUAL "0" OR NOT EXISTS "${WINPTHREAD_STATIC_LIBRARY}")
            message(FATAL_ERROR "Unable to locate the MinGW static libwinpthread.a")
        endif()
        target_link_libraries(lpac-utils PRIVATE "${WINPTHREAD_STATIC_LIBRARY}")
    else()
        find_package(Threads REQUIRED)
        target_link_libraries(lpac-utils PRIVATE Threads::Threads)
    endif()
endif()

target_sources(
    lpac-utils
    PUBLIC
        FILE_SET public_headers
        TYPE HEADERS
        BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
        FILES
            lpac/utils.h
            lpac/list.h
)
