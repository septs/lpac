#include "emscripten.h"
#include "driver.h"
#include "lpac/utils.h"
#include "rpc_core.h"

#include <stdlib.h>

static rpc_ctx *g_rpc_ctx;

static int emscripten_send(rpc_ctx *ctx, cJSON *envelope, cJSON **response, __attribute__((unused)) void *userdata) {
    if (!ctx || !envelope)
        return -1;
    if (response)
        *response = NULL;
    _cleanup_cjson_free_ char *message = cJSON_PrintUnformatted(envelope);
    if (!message || !cJSON_HasObjectItem(envelope, "method"))
        return -1;
    _cleanup_free_ char *result = lpac_rpc_client(message);
    if (!result)
        return -1;
    *response = cJSON_Parse(result);
    if (*response)
        return -1;
    return 0;
}

EMSCRIPTEN_KEEPALIVE
const char *get_version(void) { return LPAC_VERSION; }

EMSCRIPTEN_KEEPALIVE
int lpac_rpc_init(void) {
    if (g_rpc_ctx)
        return 0;

    struct euicc_ctx *euicc = malloc(sizeof(*euicc));
    if (!euicc)
        return -1;

    rpc_ctx *ctx = malloc(sizeof(rpc_ctx));
    if (!ctx) {
        free(euicc);
        return -1;
    }
    ctx->euicc = euicc;
    ctx->on_send_request = emscripten_send;
    ctx->userdata = NULL;
    euicc->apdu.interface = &rpc_apdu_interface;
    euicc->http.interface = &rpc_http_interface;
    euicc->userdata = ctx;
    g_rpc_ctx = ctx;
    return 0;
}

EMSCRIPTEN_KEEPALIVE
char *lpac_rpc_server(const char *request) {
    if (!g_rpc_ctx)
        return NULL;
    _cleanup_cjson_ cJSON *message = cJSON_Parse(request);
    if (!message)
        return NULL;
    _cleanup_cjson_ cJSON *result = rpc_execute_request(g_rpc_ctx, message);
    if (!result)
        return NULL;
    _cleanup_cjson_free_ char *response = cJSON_PrintUnformatted(result);
    if (!response)
        return NULL;
    return strdup(response);
}