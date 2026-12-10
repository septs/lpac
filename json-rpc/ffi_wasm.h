#pragma once

#ifndef __EMSCRIPTEN__
#    error "emscripten.h is only available when compiling with Emscripten"
#endif

#ifndef EMSCRIPTEN_KEEPALIVE
#    include <emscripten/emscripten.h>
#endif

EMSCRIPTEN_KEEPALIVE
const char *lpac_version(void);

EMSCRIPTEN_KEEPALIVE
int lpac_rpc_init(void);

EMSCRIPTEN_KEEPALIVE
char *lpac_rpc_server(const char *request);

/**
 * @brief Handle a request from LPAC in the host.
 *
 * Asyncify support is OPTIONAL and is enabled at build time with
 * LPAC_BUILD_RPC_WASM_ASYNCIFY. Without it, the host MUST handle requests
 * synchronously. With it, the host MAY handle requests synchronously; to
 * perform asynchronous I/O, it MUST implement the Asyncify suspend/resume
 * protocol and MUST NOT return a Promise alone as the import result.
 *
 * @param request NUL-terminated JSON-RPC request string owned by LPAC.
 * @return NULL for notifications; otherwise, a NUL-terminated response string
 *         allocated with the module's malloc. Ownership transfers to LPAC.
 */
EMSCRIPTEN_KEEPALIVE
extern char *lpac_rpc_client(const char *request) __attribute__((nonnull));
