#include "ffi_wasm.h"
#include "driver.h"
#include "lpac/utils.h"
#include "rpc_core.h"

#include <stdlib.h>
#include <string.h>

#define RPC_MAX_REQUEST_SIZE 0x4000 // 16 KiB

static rpc_ctx *g_rpc_ctx;

__attribute__((nonnull(1, 2))) static int emscripten_send(__attribute__((unused)) rpc_ctx *ctx, const cJSON *envelope,
                                                          cJSON **response, __attribute__((unused)) void *userdata) {
    if (response != NULL)
        *response = NULL;
    _cleanup_cjson_free_ const char *_request = cJSON_PrintUnformatted(envelope);
    if (_request == NULL)
        return -1;
    _cleanup_free_ const char *_response = lpac_rpc_client(_request);
    if (response == NULL)
        return 0;
    if (_response == NULL)
        return -1;
    *response = cJSON_Parse(_response);
    if (*response == NULL)
        return -1;
    return 0;
}

EMSCRIPTEN_KEEPALIVE
const char *lpac_version(void) { return LPAC_VERSION; }

EMSCRIPTEN_KEEPALIVE
int lpac_rpc_init(void) {
    if (g_rpc_ctx)
        return 0;

    struct euicc_ctx *euicc = calloc(1, sizeof(*euicc));
    if (euicc == NULL)
        return -1;

    rpc_ctx *ctx = malloc(sizeof(rpc_ctx));
    if (ctx == NULL) {
        free(euicc);
        return -1;
    }
    ctx->euicc = euicc;
    ctx->on_send_request = emscripten_send;
    ctx->lcg_state = 0x13579BDF;
    ctx->userdata = NULL;
    euicc->apdu.interface = &rpc_apdu_interface;
    euicc->http.interface = &rpc_http_interface;
    euicc->userdata = ctx;
    g_rpc_ctx = ctx;
    return 0;
}

EMSCRIPTEN_KEEPALIVE
char *lpac_rpc_server(const char *request) {
    _cleanup_cjson_ cJSON *parsed_request = NULL;
    _cleanup_cjson_ cJSON *response = NULL;
    _cleanup_cjson_free_ const char *formatted_response = NULL;
    if (!g_rpc_ctx) {
        cJSON *result = rpc_error(-32700, "The 'lpac_rpc_init' is not called");
        response = make_response_obj(NULL, result);
        goto exit;
    }
    if (request == NULL) {
        cJSON *result = rpc_error(-32701, "The 'request' MUST be non-null");
        response = make_response_obj(NULL, result);
        goto exit;
    }
    if (memchr(request, '\0', RPC_MAX_REQUEST_SIZE + 1) == NULL) {
        cJSON *result = rpc_error(-32702, "The request length exceeds the maximum allowed size");
        response = make_response_obj(NULL, result);
        goto exit;
    }
    parsed_request = cJSON_Parse(request);
    if (parsed_request == NULL)
        return NULL;
    rpc_dispatch(g_rpc_ctx, parsed_request, &response);
    if (response == NULL)
        return NULL;
exit:
    formatted_response = cJSON_PrintUnformatted(response);
    if (formatted_response == NULL)
        return NULL;
    return strdup(formatted_response);
}