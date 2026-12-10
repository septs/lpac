if (NOT LPAC_BUILD_RPC_CFFI)
    set(LPAC_BUILD_RPC_SCHEMA ON CACHE BOOL "Build and embed the OpenRPC schema" FORCE)
    set(LPAC_BUILD_RPC_DRIVER ON CACHE BOOL "Build JSON-RPC support for dynamically loaded eUICC drivers" FORCE)
endif ()

add_library(lpac-lib STATIC)
target_link_libraries(lpac-lib PRIVATE cjson-ext euicc lpac-utils euicc-driver-loader)
if (MINGW)
    target_link_libraries(lpac-lib PRIVATE "-Wl,-Bstatic" winpthread "-Wl,-Bdynamic")
else ()
    find_package(Threads REQUIRED)
    target_link_libraries(lpac-lib PRIVATE Threads::Threads)
endif ()
target_sources(
    lpac-lib
    PRIVATE
        applet/rpc.c
        applet/rpc/serve.c
        applet/rpc/discover.c
        applet/chip/defaultsmdp.c
        applet/chip/info.c
        applet/chip/purge.c
        applet/notification/list.c
        applet/notification/notification_common.c
        applet/notification/process.c
        applet/notification/remove.c
        applet/notification/replay.c
        applet/notification/dump.c
        applet/profile/delete.c
        applet/profile/disable.c
        applet/profile/discovery.c
        applet/profile/enable.c
        applet/profile/list.c
        applet/profile/nickname.c
        applet/profile/download.c
        applet/chip.c
        applet/notification.c
        applet/profile.c
        applet/version.c
        applet.c
        jprint.c
        lpac.c
)
target_include_directories(lpac-lib PRIVATE ${CMAKE_SOURCE_DIR}/json-rpc)
target_sources(
    lpac-lib
    PUBLIC
        FILE_SET public_headers
        TYPE HEADERS
        FILES
            lpac.h
)
target_compile_options(lpac-lib PRIVATE -Wall -Wextra -Wconversion)

add_library(lpac-internal INTERFACE)
target_sources(
    lpac-internal
    INTERFACE
        FILE_SET private_headers
        TYPE HEADERS
        FILES
            main.h
            jprint.h
            applet.h
)

add_executable(lpac lpac.rc)
target_link_libraries(lpac PRIVATE lpac-lib lpac-rpc-runtime)
target_sources(
    lpac
    PRIVATE
        main.c
)
target_compile_options(lpac PRIVATE -Wall -Wextra -Wconversion)

set_target_properties(lpac PROPERTIES
    BUILD_RPATH "${CMAKE_BINARY_DIR}"
)

install(TARGETS lpac RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
