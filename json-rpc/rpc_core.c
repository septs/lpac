#include "rpc_core.h"

#include "cjson_ex.h"
#include "lpac/list.h"
#include "lpac/utils.h"
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t method_hash;
    method_handler handler;
    struct list_head list;
} method_spec;

static LIST_HEAD(g_rpc_methods);

#define RPC_VERSION_NAME "jsonrpc"
#define RPC_VERSION_VALUE "2.0"

// region utility

/** 32-bit LCG (linear congruential generator) */
static cJSON *next_request_id(rpc_ctx *ctx) {
    ctx->lcg_state = 1103515245U * ctx->lcg_state + 12345U;
    const uint8_t bin[4] = {
        (uint8_t)((ctx->lcg_state >> 24) & 0xff),
        (uint8_t)((ctx->lcg_state >> 16) & 0xff),
        (uint8_t)((ctx->lcg_state >> 8) & 0xff),
        (uint8_t)((ctx->lcg_state) & 0xff),
    };
    return cJSON_CreateHexadecimalString(bin, sizeof(bin));
}

/** FNV-1a (32-bits) */
static uint32_t fnv1a(const char *input) {
    uint32_t hash = 0x811c9dc5U;
    for (const char *p = input; *p != '\0'; ++p) {
        hash ^= (uint8_t)*p;
        hash *= 0x01000193U;
    }
    return hash;
}

static cJSON *normalize_parameters(const cJSON *value) {
    if (value == NULL)
        return cJSON_CreateArray();
    if (cJSON_IsArray(value))
        return cJSON_Duplicate(value, true);
    cJSON *values = cJSON_CreateArray();
    cJSON_AddItemToArray(values, cJSON_Duplicate(value, true));
    return values;
}

static bool rpc_is_error_object(const cJSON *obj) {
    if (!cJSON_IsObject(obj) || cJSON_GetArraySize(obj) != 3)
        return false;
    const bool has_code = cJSON_IsNumber(cJSON_GetObjectItem(obj, "code"));
    const bool has_message = cJSON_IsString(cJSON_GetObjectItem(obj, "message"));
    const bool has_data = cJSON_HasObjectItem(obj, "data");
    return has_code && has_message && has_data;
}

inline bool rpc_is_notification(const cJSON *envelope) {
    if (!cJSON_IsObject(envelope))
        return false;
    const cJSON *id = cJSON_GetObjectItem(envelope, "id");
    return id == NULL || cJSON_IsNull(id);
}

static bool rpc_is_valid_version(const cJSON *envelope) {
    const cJSON *version = cJSON_GetObjectItem(envelope, RPC_VERSION_NAME);
    return cJSON_IsString(version) && version->valuestring != NULL
           && strcmp(version->valuestring, RPC_VERSION_VALUE) == 0;
}

static bool rpc_is_valid_id(const cJSON *id) {
    if (cJSON_IsString(id))
        return id->valuestring != NULL;
    if (cJSON_IsNumber(id))
        return isfinite(id->valuedouble);
    return false;
}

static bool rpc_is_valid_request(const cJSON *envelope, cJSON **error) {
    if (!cJSON_IsObject(envelope)) {
        *error = RPC_ERR_INVALID_REQUEST;
        return false;
    }
    if (!rpc_is_valid_version(envelope)) {
        *error = RPC_ERR_INVALID_VERSION;
        return false;
    }
    const cJSON *id = cJSON_GetObjectItem(envelope, "id");
    if (!rpc_is_valid_id(id)) {
        *error = RPC_ERR_INVALID_ID;
        return false;
    }
    const cJSON *method = cJSON_GetObjectItem(envelope, "method");
    if (!cJSON_IsString(method) || method->valuestring == NULL) {
        *error = RPC_ERR_INVALID_METHOD;
        return false;
    }
    const cJSON *params = cJSON_GetObjectItem(envelope, "params");
    if (params == NULL || cJSON_IsNull(params))
        return true;
    if (!cJSON_IsArray(params)) {
        *error = RPC_ERR_INVALID_PARAMS;
        return false;
    }
    return true;
}

inline bool rpc_is_response(const cJSON *envelope) {
    if (!cJSON_IsObject(envelope) || cJSON_GetArraySize(envelope) != 3)
        return false;
    if (!rpc_is_valid_version(envelope))
        return false;
    const bool has_id = cJSON_HasObjectItem(envelope, "id");
    const bool has_result = cJSON_HasObjectItem(envelope, "result");
    const bool has_error = cJSON_HasObjectItem(envelope, "error");
    return has_id && has_result != has_error;
}

bool rpc_is_match_response(const cJSON *request, const cJSON *envelope) {
    const cJSON *a = cJSON_GetObjectItem(request, "id");
    const cJSON *b = cJSON_GetObjectItem(envelope, "id");
    return cJSON_Compare(a, b, /* case sensitive = */ true);
}

inline cJSON *make_request_obj(const cJSON *id, const char *method, const cJSON *params) {
    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, RPC_VERSION_NAME, RPC_VERSION_VALUE,
        JSON_TYPE_ANY, "id", cJSON_Duplicate(id, true),
        JSON_TYPE_STR, "method", method,
        JSON_TYPE_ANY, "params", normalize_parameters(params),
        JSON_TYPE_END);
    // clang-format on
}

inline cJSON *make_response_obj(const cJSON *id, cJSON *result) {
    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, RPC_VERSION_NAME, RPC_VERSION_VALUE,
        JSON_TYPE_ANY, "id", cJSON_Duplicate(id, true),
        JSON_TYPE_ANY, rpc_is_error_object(result) ? "error" : "result", result,
        JSON_TYPE_END);
    // clang-format on
}

__attribute__((nonnull(1, 2))) static int infer_response_obj(const cJSON *envelope, const cJSON *id, cJSON **result,
                                                             cJSON **error) {
    const cJSON *envelope_id = cJSON_GetObjectItem(envelope, "id");
    if (!cJSON_Compare(id, envelope_id, true))
        return -1;
    const cJSON *_result = cJSON_GetObjectItem(envelope, "result");
    const cJSON *_error = cJSON_GetObjectItem(envelope, "error");
    if (result != NULL)
        *result = cJSON_Duplicate(_result, true);
    if (error != NULL)
        *error = cJSON_Duplicate(_error, true);
    return 0;
}

// endregion

// region method registry

static method_handler find_handler(const char *method) {
    if (method == NULL)
        return NULL;
    const uint32_t method_hash = fnv1a(method);
    list_for_each_entry_scoped(spec, method_spec, &g_rpc_methods, list) {
        if (spec->method_hash == method_hash)
            return spec->handler;
    }
    return NULL;
}

void rpc_add_handler(const char *method, const method_handler handler) {
    method_spec *spec = malloc(sizeof(*spec));
    if (spec == NULL)
        return;
    spec->method_hash = fnv1a(method);
    spec->handler = handler;
    list_add_tail(&spec->list, &g_rpc_methods);
}

// endregion

cJSON *rpc_error(const int32_t code, const char *message) {
    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_I64, "code", (uint64_t)code,
        JSON_TYPE_STR, "message", message,
        JSON_TYPE_ANY, "data", NULL,
        JSON_TYPE_END);
    // clang-format on
}

int rpc_call(rpc_ctx *ctx, const char *method, const cJSON *params, cJSON **result, cJSON **error) {
    if (result)
        *result = NULL;
    if (error)
        *error = NULL;
    _cleanup_cjson_ cJSON *id = next_request_id(ctx);
    _cleanup_cjson_ cJSON *envelope = NULL;
    _cleanup_cjson_ cJSON *request = make_request_obj(id, method, params);
    if (id == NULL || request == NULL)
        return -1;
    if (ctx->on_send_request(ctx, request, &envelope, ctx->userdata) != 0)
        return -1;
    if (!rpc_is_match_response(request, envelope))
        return -1;
    return infer_response_obj(envelope, id, result, error);
}

int rpc_notify(rpc_ctx *ctx, const char *method, const cJSON *params) {
    _cleanup_cjson_ cJSON *request = make_request_obj(NULL, method, params);
    if (!request)
        return -1;
    return ctx->on_send_request(ctx, request, NULL, ctx->userdata);
}

int rpc_dispatch(rpc_ctx *ctx, const cJSON *request, cJSON **response) {
    *response = NULL;
    cJSON *error = NULL;
    const cJSON *id = cJSON_GetObjectItem(request, "id");
    if (!rpc_is_valid_request(request, &error)) {
        *response = make_response_obj(id, error);
        return -1;
    }
    const char *method = cJSON_GetObjectString(request, "method");
    const cJSON *params = cJSON_GetObjectItem(request, "params");
    const method_handler handler = find_handler(method);
    if (handler == NULL) {
        *response = make_response_obj(id, RPC_ERR_METHOD_NOT_FOUND);
        return -1;
    }
    cJSON *result = handler(ctx, params);
    *response = make_response_obj(id, result);
    return rpc_is_error_object(result) ? -1 : 0;
}

void rpc_ctx_cleanup(const rpc_ctx *ctx) {
    if (ctx->euicc == NULL)
        return;
    free((void *)ctx->euicc->http.server_address);
    ctx->euicc->http.server_address = NULL;
}
