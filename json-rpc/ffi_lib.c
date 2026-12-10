#include "ffi_lib.h"

#include "driver.h"
#include "lpac/utils.h"
#include "rpc_core.h"

#include <stdlib.h>
#include <string.h>

#define RPC_MAX_REQUEST_SIZE 0x4000 // 16 KiB

static rpc_ctx *g_rpc_ctx;
static struct euicc_ctx *g_euicc;
static lpac_rpc_client_callback g_client_callback;

static int cffi_send_request(__attribute__((unused)) rpc_ctx *ctx, const cJSON *envelope, cJSON **response,
                             void *userdata) {
    if (response)
        *response = NULL;
    _cleanup_cjson_free_ const char *request = cJSON_PrintUnformatted(envelope);
    if (request == NULL)
        return -1;
    _cleanup_free_ char *client_response = g_client_callback(request, userdata);
    if (response == NULL)
        return 0;
    if (client_response == NULL)
        return -1;
    *response = cJSON_Parse(client_response);
    return *response ? 0 : -1;
}

const char *lpac_version(void) { return LPAC_VERSION; }

int lpac_rpc_init(const lpac_rpc_client_callback callback, void *userdata) {
    if (callback == NULL || g_rpc_ctx != NULL)
        return -1;

    struct euicc_ctx *euicc = calloc(1, sizeof(*euicc));
    if (euicc == NULL)
        return -1;

    rpc_ctx *ctx = calloc(1, sizeof(*ctx));
    if (ctx == NULL) {
        free(euicc);
        return -1;
    }

    ctx->euicc = euicc;
    ctx->on_send_request = cffi_send_request;
    ctx->lcg_state = 0x13579BDF;
    ctx->userdata = userdata;
    euicc->apdu.interface = &rpc_apdu_interface;
    euicc->http.interface = &rpc_http_interface;
    euicc->userdata = ctx;

    g_euicc = euicc;
    g_rpc_ctx = ctx;
    g_client_callback = callback;
    return 0;
}

void lpac_rpc_fini(void) {
    if (g_euicc)
        euicc_http_cleanup(g_euicc);
    if (g_rpc_ctx)
        rpc_ctx_cleanup(g_rpc_ctx);
    free(g_euicc);
    free(g_rpc_ctx);
    g_euicc = NULL;
    g_rpc_ctx = NULL;
    g_client_callback = NULL;
}

char *lpac_rpc_invoke(const char *request) {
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

char *lpac_rpc_alloc(const size_t size) { return malloc(size); }

void lpac_rpc_free(void *memory) { free(memory); }