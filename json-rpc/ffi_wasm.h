#pragma once

#ifndef __EMSCRIPTEN__
#    error "emscripten.h is only available when compiling with Emscripten"
#endif

#ifndef EMSCRIPTEN_KEEPALIVE
#    include <emscripten/emscripten.h>
#endif

#include <stddef.h>

EMSCRIPTEN_KEEPALIVE
const char *lpac_version(void);

EMSCRIPTEN_KEEPALIVE
int lpac_rpc_init(void);

/**
 * @brief Process a JSON-RPC request received from the host.
 *
 * @param request Readable request bytes in module memory.
 * @param request_len Request length in bytes, excluding an optional NUL terminator; no fixed API limit is imposed.
 * @param response Receives a NUL-terminated response allocated with the module's malloc; no fixed response limit is
 *                 imposed.
 * @param response_len Receives the response length, excluding its NUL terminator.
 *                     The output parameter objects MUST be separate and MUST NOT overlap the request bytes.
 * @return 0 if a response was produced (including JSON-RPC error responses), otherwise non-zero. Reentrant calls from
 *         the host callback fail. If both output pointers are valid, they are set to NULL and zero on failure.
 */
EMSCRIPTEN_KEEPALIVE
int lpac_rpc_server(const char *restrict request, size_t request_len, char **restrict response,
                    size_t *restrict response_len);

/**
 * @brief Send a request from LPAC to the host.
 *
 * Asyncify is always enabled for the WebAssembly build. The host MAY handle
 * requests synchronously; to perform asynchronous I/O, it MUST implement the
 * Asyncify suspend/resume protocol and MUST NOT return a Promise alone as the
 * import result.
 *
 * @param request Readable JSON-RPC request bytes in module memory.
 * @param request_len Request length in bytes, excluding an optional NUL terminator; no fixed API limit is imposed.
 * @param response Receives response bytes allocated with the module's malloc, or NULL for notifications; no fixed
 *                 response limit is imposed.
 * @param response_len Receives the response length in bytes, excluding an optional NUL terminator; no fixed API limit
 *                     is imposed.
 *                     The output parameter objects MUST be separate and MUST NOT overlap the request bytes.
 * @return 0 if the host handled the request, otherwise non-zero. For notifications, the response pointer and length
 *         are NULL and zero. Ownership of a non-NULL response transfers to LPAC.
 */
EMSCRIPTEN_KEEPALIVE
extern int lpac_rpc_client(const char *restrict request, size_t request_len, char **restrict response,
                           size_t *restrict response_len);
