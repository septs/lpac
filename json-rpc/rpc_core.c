#include "rpc_core.h"

#include "lpac/utils.h"
#include <lpac/list.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    method_handler handler;
    struct list_head list;
} method_spec;

static LIST_HEAD(g_rpc_methods);

// region id generator

static uint32_t lcg_state = 0x13579BDF;

static cJSON *get_next_id(void) {
    lcg_state = (1103515245U * lcg_state + 12345U) & 0x7FFFFFFFU;
    return cJSON_CreateNumber(lcg_state);
}

// endregion

// region error handling

cJSON *rpc_error_with_data(const int32_t code, const char *message, cJSON *data) {
    cJSON *error_object = cJSON_CreateObject();
    cJSON_AddNumberToObject(error_object, "code", code);
    cJSON_AddStringToObject(error_object, "message", message);
    cJSON_AddItemToObject(error_object, "data", data);
    return error_object;
}

static bool is_error_object(const cJSON *obj) {
    if (!cJSON_IsObject(obj))
        return false;

    bool has_code = false;
    bool has_message = false;

    const cJSON *item;

    cJSON_ArrayForEach(item, obj) {
        if (!item->string)
            return false;
        if (strcmp(item->string, "code") == 0) {
            if (!cJSON_IsNumber(item))
                return false;
            has_code = true;
        } else if (strcmp(item->string, "message") == 0) {
            if (!cJSON_IsString(item) || !item->valuestring)
                return false;
            has_message = true;
        } else if (strcmp(item->string, "data") == 0) {
            // allow any value
        } else {
            return false;
        }
    }
    return has_code && has_message;
}

// endregion

// region method registry

static method_handler find_handler(const char *method) {
    list_for_each_entry_scoped(spec, method_spec, &g_rpc_methods, list) {
        if (spec->name && strcmp(spec->name, method) == 0)
            return spec->handler;
    }
    return NULL;
}

void rpc_add_handler(const char *method, const method_handler handler) {
    method_spec *spec = malloc(sizeof(*spec));
    if (spec == NULL)
        return;
    spec->name = method;
    spec->handler = handler;
    list_add_tail(&spec->list, &g_rpc_methods);
}

// endregion

// region helper utility

static cJSON *normalize_parameters(const cJSON *value) {
    if (value == NULL)
        return cJSON_CreateArray();
    if (cJSON_IsArray(value))
        return cJSON_Duplicate(value, true);
    cJSON *values = cJSON_CreateArray();
    cJSON_AddItemToArray(values, cJSON_Duplicate(value, true));
    return values;
}

inline bool is_rpc_response(const cJSON *message) {
    return cJSON_IsObject(message) && !cJSON_HasObjectItem(message, "method")
           && cJSON_HasObjectItem(message, "result") != cJSON_HasObjectItem(message, "error")
           && cJSON_HasObjectItem(message, "id");
}

inline cJSON *make_request_object(const cJSON *id, const char *method, const cJSON *params) {
    cJSON *request = cJSON_CreateObject();
    cJSON_AddStringToObject(request, "jsonrpc", "2.0");
    cJSON_AddNullToObject(request, "id");
    cJSON_ReplaceItemInObject(request, "id", cJSON_Duplicate(id, true));
    cJSON_AddStringToObject(request, "method", method);
    cJSON_AddItemToObject(request, "params", normalize_parameters(params));
    return request;
}

inline cJSON *make_response_object(const cJSON *id, cJSON *result) {
    cJSON *response = cJSON_CreateObject();
    cJSON_AddStringToObject(response, "jsonrpc", "2.0");
    cJSON_AddNullToObject(response, "id");
    cJSON_ReplaceItemInObject(response, "id", cJSON_Duplicate(id, true));
    cJSON_AddNullToObject(response, "result");
    const char *name = is_error_object(result) ? "error" : "result";
    cJSON_ReplaceItemInObject(response, name, result);
    return response;
}

// endregion

// region context

int rpc_send_request(rpc_ctx *ctx, const char *method, const cJSON *params, cJSON **result, cJSON **error) {
    if (result)
        *result = NULL;
    if (error)
        *error = NULL;
    _cleanup_cjson_ cJSON *id = get_next_id();
    _cleanup_cjson_ cJSON *envelope = NULL;
    _cleanup_cjson_ cJSON *request = make_request_object(id, method, params);
    if (!id || !request)
        return -1;
    if (ctx->on_send_request(ctx, request, &envelope, ctx->userdata) != 0)
        return -1;
    if (!envelope || !cJSON_Compare(id, cJSON_GetObjectItem(envelope, "id"), true))
        return -1;

    const cJSON *response_result = cJSON_GetObjectItem(envelope, "result");
    const cJSON *response_error = cJSON_GetObjectItem(envelope, "error");
    if (result && response_result)
        *result = cJSON_Duplicate(response_result, true);
    if (error && response_error)
        *error = cJSON_Duplicate(response_error, true);
    return 0;
}

int rpc_send_notify(rpc_ctx *ctx, const char *method, const cJSON *params) {
    _cleanup_cjson_ cJSON *notification = make_request_object(NULL, method, params);
    if (!notification)
        return -1;
    return ctx->on_send_request(ctx, notification, NULL, ctx->userdata);
}

cJSON *rpc_execute_request(rpc_ctx *ctx, const cJSON *request) {
    if (!cJSON_IsObject(request))
        return make_response_object(NULL, RPC_ERR_PARSING_FAILED);
    const cJSON *id = cJSON_GetObjectItem(request, "id");
    if (!(cJSON_IsString(id) || cJSON_IsNumber(id)))
        return make_response_object(NULL, RPC_ERR_ID_NOT_ACCEPTED);
    const char *method = cJSON_GetStringValue(cJSON_GetObjectItem(request, "method"));
    if (method == NULL)
        return make_response_object(id, RPC_ERR_INVALID_REQUEST);
    const cJSON *params = cJSON_GetObjectItem(request, "params");
    const method_handler handler = find_handler(method);
    if (handler == NULL)
        return make_response_object(id, RPC_ERR_METHOD_NOT_FOUND);
    return make_response_object(id, handler(ctx, params));
}

// endregion