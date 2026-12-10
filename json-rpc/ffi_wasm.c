#include "ffi_wasm.h"
#include "driver.h"
#include "lpac/utils.h"
#include "rpc_core.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static rpc_ctx *g_rpc_ctx;

__attribute__((nonnull(1, 2))) static int emscripten_send(__attribute__((unused)) rpc_ctx *ctx,
                                                          const cJSON *restrict envelope, cJSON **restrict response,
                                                          __attribute__((unused)) void *userdata) {
    if (response != NULL)
        *response = NULL;
    _cleanup_cjson_free_ const char *_request = cJSON_PrintUnformatted(envelope);
    if (_request == NULL)
        return -1;
    const size_t request_len = strlen(_request);
    if (request_len == 0)
        return -1;

    _cleanup_free_ char *client_response = NULL;
    size_t client_response_len = 0;
    if (lpac_rpc_client(_request, request_len, &client_response, &client_response_len) != 0)
        return -1;
    if (response == NULL)
        return client_response == NULL && client_response_len == 0 ? 0 : -1;
    if (client_response == NULL || client_response_len == 0
        || memchr(client_response, '\0', client_response_len) != NULL)
        return -1;

    *response = cJSON_ParseWithLength(client_response, client_response_len);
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
int lpac_rpc_server(const char *restrict request, const size_t request_len, char **restrict response_out,
                    size_t *restrict response_len_out) {
    _cleanup_cjson_ cJSON *response = NULL;
    if (response_out == NULL || response_len_out == NULL)
        return -1;
    *response_out = NULL;
    *response_len_out = 0;
    if (g_rpc_ctx == NULL || request == NULL || request_len == 0 || memchr(request, '\0', request_len) != NULL)
        return -1;
    _cleanup_cjson_ cJSON *parsed_request = cJSON_ParseWithLength(request, request_len);
    if (parsed_request == NULL)
        return -1;
    rpc_dispatch(g_rpc_ctx, parsed_request, &response);
    if (response == NULL)
        return -1;
    char *formatted_response = cJSON_PrintUnformatted(response);
    if (formatted_response == NULL)
        return -1;
    *response_out = formatted_response;
    *response_len_out = strlen(formatted_response);
    return 0;
}