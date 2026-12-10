#pragma once

#ifndef __EMSCRIPTEN__
#    error "emscripten.h is only available when compiling with Emscripten"
#endif

#include <emscripten/emscripten.h>

EMSCRIPTEN_KEEPALIVE
const char *get_version(void);

EMSCRIPTEN_KEEPALIVE
int lpac_rpc_init(void);

EMSCRIPTEN_KEEPALIVE
char *lpac_rpc_server(const char *request) __attribute__((nonnull));

/* Host import: synchronous; return NULL for notifications.
 * Response strings must be allocated with lpac_rpc_alloc; ownership transfers to LPAC. */
EMSCRIPTEN_KEEPALIVE
extern char *lpac_rpc_client(const char *request) __attribute__((nonnull));
