#include <criterion/criterion.h>

#include "rpc_core.h"
#include "rpc_schema.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char method[64];
    cJSON *params;
    size_t request_count;
    int response_id_offset;
    bool return_error;
    bool has_id;
    bool has_response_output;
    uint32_t request_id;
} RpcSendTestData;

static int no_response_send(rpc_ctx *ctx, cJSON *envelope, cJSON **response, void *userdata) {
    (void)ctx;
    (void)envelope;
    (void)response;
    (void)userdata;
    return 0;
}

static rpc_ctx *new_rpc_ctx(rpc_send_function on_send_request) {
    rpc_ctx *ctx = malloc(sizeof(rpc_ctx));
    cr_assert_not_null(ctx);
    ctx->euicc = NULL;
    ctx->on_send_request = on_send_request;
    ctx->userdata = NULL;
    return ctx;
}

static int capture_outgoing_request(rpc_ctx *ctx, cJSON *envelope, cJSON **response, void *userdata) {
    (void)ctx;
    RpcSendTestData *data = userdata;
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(envelope, "id");
    const cJSON *method = cJSON_GetObjectItemCaseSensitive(envelope, "method");
    const cJSON *params = cJSON_GetObjectItemCaseSensitive(envelope, "params");
    data->has_id = id != NULL;
    data->has_response_output = response != NULL;
    if (cJSON_IsNumber(id))
        data->request_id = (uint32_t)cJSON_GetNumberValue(id);
    data->request_count++;
    if (method && cJSON_IsString(method))
        snprintf(data->method, sizeof(data->method), "%s", method->valuestring);
    cJSON_Delete(data->params);
    data->params = cJSON_Duplicate(params, true);

    if (!response)
        return 0;

    cJSON *reply = cJSON_CreateObject();
    if (!reply)
        return -1;
    if (cJSON_IsNumber(id)) {
        cJSON_AddNumberToObject(reply, "id", cJSON_GetNumberValue(id) + data->response_id_offset);
    } else {
        cJSON_AddItemToObject(reply, "id", cJSON_Duplicate(id, true));
    }
    if (data->return_error) {
        cJSON *error = cJSON_CreateObject();
        if (!error || !cJSON_AddNumberToObject(error, "code", ERR_OPERATION_FAILED)
            || !cJSON_AddStringToObject(error, "message", "test error")
            || !cJSON_AddItemToObject(reply, "error", error)) {
            cJSON_Delete(error);
            cJSON_Delete(reply);
            return -1;
        }
    } else if (!cJSON_AddNumberToObject(reply, "result", 42)) {
        cJSON_Delete(reply);
        return -1;
    }
    *response = reply;
    return 0;
}

static cJSON *registered_method_result(rpc_ctx *ctx, const cJSON *params) {
    (void)ctx;
    (void)params;
    return cJSON_CreateNumber(2);
}

static cJSON *replacement_method_result(rpc_ctx *ctx, const cJSON *params) {
    (void)ctx;
    (void)params;
    return cJSON_CreateNumber(3);
}

static cJSON *second_registered_method_result(rpc_ctx *ctx, const cJSON *params) {
    (void)ctx;
    (void)params;
    return cJSON_CreateNumber(4);
}

Test(rpc, named_methods_dispatch_and_replacements_take_effect) {
    rpc_add_handler("test.list-storage", registered_method_result);
    rpc_add_handler("test.list-storage-next", second_registered_method_result);

    rpc_add_handler("test.list-storage", replacement_method_result);

    rpc_ctx *ctx = new_rpc_ctx(no_response_send);
    cJSON *request = cJSON_Parse("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"test.list-storage\"}");
    cr_assert_not_null(request);
    cJSON *response = rpc_execute_request(ctx, request);
    cr_assert_not_null(response);
    cr_assert_eq(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(response, "result")), 3);

    cJSON *second_request = cJSON_Parse("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"test.list-storage-next\"}");
    cr_assert_not_null(second_request);
    cJSON *second_response = rpc_execute_request(ctx, second_request);
    cr_assert_not_null(second_response);
    cr_assert_eq(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(second_response, "result")), 4);

    cJSON_Delete(second_response);
    cJSON_Delete(second_request);
    cJSON_Delete(response);
    cJSON_Delete(request);
    free(ctx);
}

Test(rpc, execute_request_requires_id_and_returns_response) {
    rpc_ctx *ctx = new_rpc_ctx(no_response_send);
    rpc_add_handler("test.request-result", registered_method_result);

    cJSON *request = cJSON_Parse("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"test.request-result\"}");
    cr_assert_not_null(request);
    cJSON *response = rpc_execute_request(ctx, request);
    cr_assert_not_null(response);
    cr_assert_eq(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(response, "id")), 1);
    cr_assert_eq(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(response, "result")), 2);

    cJSON *request_without_id = cJSON_Parse("{\"jsonrpc\":\"2.0\",\"method\":\"test.request-result\"}");
    cr_assert_not_null(request_without_id);
    cJSON *invalid_request_response = rpc_execute_request(ctx, request_without_id);
    cr_assert_not_null(invalid_request_response);
    const cJSON *error = cJSON_GetObjectItemCaseSensitive(invalid_request_response, "error");
    cr_assert_not_null(error);
    cr_assert_str_eq(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(error, "message")),
                     "The 'id' field only accepts integers or strings");

    cJSON_Delete(invalid_request_response);
    cJSON_Delete(request_without_id);
    cJSON_Delete(response);
    cJSON_Delete(request);
    free(ctx);
}

Test(rpc, response_detection_accepts_jsonrpc_responses) {
    cJSON *result_response = cJSON_Parse("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":42}");
    cJSON *error_response = cJSON_Parse("{\"jsonrpc\":\"2.0\",\"id\":1,\"error\":{\"code\":-1}}");
    cJSON *request = cJSON_Parse("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"test.method\"}");
    cJSON *invalid_response = cJSON_Parse("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":42,\"error\":{\"code\":-1}}");

    cr_assert_not_null(result_response);
    cr_assert_not_null(error_response);
    cr_assert_not_null(request);
    cr_assert_not_null(invalid_response);
    cr_assert(is_rpc_response(result_response));
    cr_assert(is_rpc_response(error_response));
    cr_assert_not(is_rpc_response(request));
    cr_assert_not(is_rpc_response(invalid_response));

    cJSON_Delete(result_response);
    cJSON_Delete(error_response);
    cJSON_Delete(request);
    cJSON_Delete(invalid_response);
}

Test(rpc, error_codes_are_shared_by_category_and_messages_remain_specific) {
    cJSON *first_error = rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve the profile list.");
    cJSON *second_error = rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve the EID.");

    cr_assert_eq(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(first_error, "code")), 1000);
    cr_assert_eq(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(second_error, "code")), 1000);
    cr_assert_str_neq(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(first_error, "message")),
                      cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(second_error, "message")));

    cJSON_Delete(first_error);
    cJSON_Delete(second_error);
}

Test(rpc, send_request_copies_result_and_wraps_scalar_params) {
    RpcSendTestData data = {0};
    rpc_ctx *ctx = new_rpc_ctx(capture_outgoing_request);
    ctx->userdata = &data;
    cJSON *params = cJSON_CreateNumber(9);
    cJSON *result = NULL;
    cJSON *error = NULL;

    cr_assert_eq(rpc_send_request(ctx, "test.outgoing", params, &result, &error), 0);
    cr_assert_eq(data.request_count, 1U);
    cr_assert_str_eq(data.method, "test.outgoing");
    cr_assert(data.has_id);
    cr_assert(cJSON_IsArray(data.params));
    cr_assert_eq(cJSON_GetNumberValue(cJSON_GetArrayItem(data.params, 0)), 9);
    cr_assert(cJSON_IsNumber(params));
    cr_assert_eq(cJSON_GetNumberValue(params), 9);
    cr_assert_eq(cJSON_GetNumberValue(result), 42);
    cr_assert_null(error);

    cJSON_Delete(error);
    cJSON_Delete(result);
    cJSON_Delete(params);
    cJSON_Delete(data.params);
    free(ctx);
}

Test(rpc, generated_ids_follow_31_bit_lcg_sequence) {
    RpcSendTestData data = {0};
    rpc_ctx *ctx = new_rpc_ctx(capture_outgoing_request);
    ctx->userdata = &data;

    cr_assert_eq(rpc_send_request(ctx, "test.first-id", NULL, NULL, NULL), 0);
    uint32_t first_id = data.request_id;
    cr_assert_leq(first_id, UINT32_C(0x7FFFFFFF));

    cr_assert_eq(rpc_send_request(ctx, "test.second-id", NULL, NULL, NULL), 0);
    uint32_t expected_next_id = (uint32_t)(((uint64_t)1103515245U * first_id + 12345U) & UINT32_C(0x7FFFFFFF));
    cr_assert_eq(data.request_id, expected_next_id);
    cr_assert_leq(data.request_id, UINT32_C(0x7FFFFFFF));

    cJSON_Delete(data.params);
    free(ctx);
}

Test(rpc, send_request_returns_error_separately) {
    RpcSendTestData data = {.return_error = true};
    rpc_ctx *ctx = new_rpc_ctx(capture_outgoing_request);
    ctx->userdata = &data;
    cJSON *result = NULL;
    cJSON *error = NULL;

    cr_assert_eq(rpc_send_request(ctx, "test.error", NULL, &result, &error), 0);
    cr_assert_null(result);
    cr_assert(cJSON_IsObject(error));
    cr_assert_eq(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(error, "code")), (double)ERR_OPERATION_FAILED);

    cJSON_Delete(error);
    cJSON_Delete(data.params);
    free(ctx);
}

Test(rpc, send_request_rejects_mismatched_response_id) {
    RpcSendTestData data = {.response_id_offset = 1};
    rpc_ctx *ctx = new_rpc_ctx(capture_outgoing_request);
    ctx->userdata = &data;

    cr_assert_eq(rpc_send_request(ctx, "test.mismatched-id", NULL, NULL, NULL), -1);

    cJSON_Delete(data.params);
    free(ctx);
}

Test(rpc, send_notification_has_no_id) {
    RpcSendTestData data = {0};
    rpc_ctx *ctx = new_rpc_ctx(capture_outgoing_request);
    ctx->userdata = &data;

    cr_assert_eq(rpc_send_notify(ctx, "test.notification", NULL), 0);
    cr_assert_eq(data.request_count, 1U);
    cr_assert_str_eq(data.method, "test.notification");
    cr_assert_not(data.has_id);
    cr_assert_not(data.has_response_output);
    cr_assert(cJSON_IsArray(data.params));
    cr_assert_eq(cJSON_GetArraySize(data.params), 0);

    cJSON_Delete(data.params);
    free(ctx);
}
