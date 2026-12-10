#include "ffi_lib.h"

#include "driver.h"
#include "lpac/utils.h"
#include "rpc_core.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static rpc_ctx *g_rpc_ctx;
static struct euicc_ctx *g_euicc;
static lpac_rpc_client_callback g_client_callback;
static size_t g_rpc_invoke_depth;

static int cffi_send_request(__attribute__((unused)) rpc_ctx *ctx, const cJSON *restrict envelope,
                             cJSON **restrict response, void *userdata) {
    if (response)
        *response = NULL;
    _cleanup_cjson_free_ const char *request = cJSON_PrintUnformatted(envelope);
    if (request == NULL)
        return -1;

    _cleanup_free_ char *client_response = NULL;
    size_t client_response_len = 0;
    if (g_client_callback == NULL
        || g_client_callback(request, strlen(request), &client_response, &client_response_len, userdata) != 0)
        return -1;

    if (response == NULL)
        return client_response == NULL && client_response_len == 0 ? 0 : -1;
    if (client_response == NULL || client_response_len == 0
        || memchr(client_response, '\0', client_response_len) != NULL)
        return -1;

    *response = cJSON_ParseWithLength(client_response, client_response_len);
    return *response ? 0 : -1;
}

const char *lpac_version(void) { return LPAC_VERSION; }

void lpac_rpc_fini(void) {
    if (g_rpc_invoke_depth != 0)
        return;
    rpc_cleanup(g_rpc_ctx);
    free(g_euicc);
    free(g_rpc_ctx);
    g_euicc = NULL;
    g_rpc_ctx = NULL;
    g_client_callback = NULL;
}

int lpac_rpc_init(const lpac_rpc_client_callback callback, void *userdata) {
    if (callback == NULL || g_rpc_ctx != NULL || g_rpc_invoke_depth != 0)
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

int lpac_rpc_invoke(const char *restrict request, const size_t request_len, char **restrict response_out,
                    size_t *restrict response_len_out) {
    _cleanup_cjson_ cJSON *parsed_request = NULL;
    _cleanup_cjson_ cJSON *response = NULL;
    _cleanup_cjson_free_ const char *formatted_response = NULL;
    if (response_out != NULL && response_len_out != NULL && (void *)response_out == (void *)response_len_out)
        return -1;
    if (response_out != NULL)
        *response_out = NULL;
    if (response_len_out != NULL)
        *response_len_out = 0;
    if (response_out == NULL || response_len_out == NULL || g_rpc_ctx == NULL || g_rpc_invoke_depth != 0
        || request == NULL || request_len == 0 || memchr(request, '\0', request_len) != NULL)
        return -1;

    g_rpc_invoke_depth++;
    int result_code = -1;
    parsed_request = cJSON_ParseWithLength(request, request_len);
    if (parsed_request == NULL)
        goto exit;
    rpc_dispatch(g_rpc_ctx, parsed_request, &response);
    if (response == NULL)
        goto exit;
    formatted_response = cJSON_PrintUnformatted(response);
    if (formatted_response == NULL)
        goto exit;

    const size_t response_len = strlen(formatted_response);
    char *result = strdup(formatted_response);
    if (result == NULL)
        goto exit;

    *response_out = result;
    *response_len_out = response_len;
    result_code = 0;
exit:
    g_rpc_invoke_depth--;
    return result_code;
}

char *lpac_rpc_alloc(const size_t size) { return malloc(size); }

void lpac_rpc_free(void *memory) { free(memory); }