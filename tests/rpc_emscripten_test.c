#include "rpc_shared_test.h"

#include <criterion/criterion.h>
#include <criterion/parameterized.h>
#include <stdlib.h>
#include <string.h>

#define RPC_MAX_SIZE 0x4000

int lpac_rpc_init(void);
int lpac_rpc_server(const char *request, size_t request_len, char **response, size_t *response_len);
int lpac_rpc_client(const char *request, size_t request_len, char **response, size_t *response_len);

static rpc_test_client_callback g_client_callback;
static void *g_client_userdata;

int lpac_rpc_client(const char *request, const size_t request_len, char **response, size_t *response_len) {
    if (response == NULL || response_len == NULL)
        return -1;

    *response = NULL;
    *response_len = 0;
    if (request == NULL || request_len == 0 || memchr(request, '\0', request_len) != NULL || g_client_callback == NULL)
        return -1;

    char *request_string = malloc(request_len + 1);
    if (request_string == NULL)
        return -1;
    (void)memcpy(request_string, request, request_len);
    request_string[request_len] = '\0';
    char *callback_response = g_client_callback(request_string, g_client_userdata);
    free(request_string);
    if (callback_response == NULL)
        return 0;

    const size_t callback_response_len = strlen(callback_response);
    if (callback_response_len == 0) {
        free(callback_response);
        return -1;
    }
    char *response_bytes = malloc(callback_response_len);
    if (response_bytes == NULL) {
        free(callback_response);
        return -1;
    }
    (void)memcpy(response_bytes, callback_response, callback_response_len);
    free(callback_response);
    *response = response_bytes;
    *response_len = callback_response_len;
    return 0;
}

int rpc_test_backend_init(const rpc_test_client_callback callback, void *userdata) {
    g_client_callback = callback;
    g_client_userdata = userdata;
    const int result = lpac_rpc_init();
    if (result != 0)
        rpc_test_backend_fini();
    return result;
}

char *rpc_test_backend_dispatch(const char *request) {
    char *response = NULL;
    size_t response_len = 0;
    if (lpac_rpc_server(request, strlen(request), &response, &response_len) != 0)
        return NULL;
    return response;
}

void rpc_test_backend_free(char *response) { free(response); }

void rpc_test_backend_fini(void) {
    g_client_callback = NULL;
    g_client_userdata = NULL;
}

Test(rpc_emscripten, server_accepts_maximum_length_without_terminator) {
    const char request_prefix[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"missing\",\"params\":[]}";
    char request[RPC_MAX_SIZE];
    char *response = NULL;
    size_t response_len = 0;

    cr_assert_eq(lpac_rpc_init(), 0);
    (void)memcpy(request, request_prefix, sizeof(request_prefix) - 1);
    (void)memset(request + sizeof(request_prefix) - 1, ' ', sizeof(request) - (sizeof(request_prefix) - 1));

    cr_assert_eq(lpac_rpc_server(request, sizeof(request), &response, &response_len), 0);
    cr_assert_not_null(response);
    cr_assert_eq(response_len, strlen(response));

    cJSON *parsed_response = cJSON_ParseWithLength(response, response_len);
    cr_assert_not_null(parsed_response);
    cJSON_Delete(parsed_response);
    free(response);
}

Test(rpc_emscripten, server_accepts_oversized_request) {
    static const char request_prefix[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"missing\",\"params\":[]}";
    char request[RPC_MAX_SIZE + 1];
    char *response = NULL;
    size_t response_len = 0;

    cr_assert_eq(lpac_rpc_init(), 0);
    (void)memcpy(request, request_prefix, sizeof(request_prefix) - 1);
    (void)memset(request + sizeof(request_prefix) - 1, ' ', sizeof(request) - (sizeof(request_prefix) - 1));

    cr_assert_eq(lpac_rpc_server(request, sizeof(request), &response, &response_len), 0);
    cr_assert_not_null(response);
    free(response);
}

Test(rpc_emscripten, server_accepts_oversized_response) {
    static const char request_prefix[] = "{\"jsonrpc\":\"2.0\",\"id\":\"";
    static const char request_suffix[] = "\",\"method\":\"missing\",\"params\":[]}";
    char request[RPC_MAX_SIZE];
    char *response = NULL;
    size_t response_len = 0;
    const size_t id_length = sizeof(request) - (sizeof(request_prefix) - 1) - (sizeof(request_suffix) - 1);
    (void)memcpy(request, request_prefix, sizeof(request_prefix) - 1);
    (void)memset(request + sizeof(request_prefix) - 1, 'a', id_length);
    (void)memcpy(request + sizeof(request_prefix) - 1 + id_length, request_suffix, sizeof(request_suffix) - 1);

    cr_assert_eq(lpac_rpc_init(), 0);
    cr_assert_eq(lpac_rpc_server(request, sizeof(request), &response, &response_len), 0);
    cr_assert_not_null(response);
    cr_assert_gt(response_len, RPC_MAX_SIZE);

    cJSON *parsed_response = cJSON_ParseWithLength(response, response_len);
    cr_assert_not_null(parsed_response);
    cJSON_Delete(parsed_response);
    free(response);
}

Test(rpc_emscripten, server_rejects_embedded_nul_and_clears_outputs) {
    const char request[] = {'{', '}', '\0', ' '};
    char *response = NULL;
    size_t response_len = 1;

    cr_assert_eq(lpac_rpc_init(), 0);
    cr_assert_neq(lpac_rpc_server(request, sizeof(request), &response, &response_len), 0);
    cr_assert_null(response);
    cr_assert_eq(response_len, 0);
}

Test(rpc_emscripten, server_rejects_invalid_json_and_clears_outputs) {
    const char request[] = "{";
    char *response = NULL;
    size_t response_len = 1;

    cr_assert_eq(lpac_rpc_init(), 0);
    cr_assert_neq(lpac_rpc_server(request, sizeof(request) - 1, &response, &response_len), 0);
    cr_assert_null(response);
    cr_assert_eq(response_len, 0);
}

ParameterizedTestParameters(rpc_emscripten_fixture, replay_fixtures) {
    size_t fixture_count = 0;
    rpc_shared_fixture_parameter *parameters = rpc_shared_fixture_test_parameters(&fixture_count);
    return cr_make_param_array(rpc_shared_fixture_parameter, parameters, fixture_count, NULL);
}

ParameterizedTest(rpc_shared_fixture_parameter fixture, rpc_emscripten_fixture, replay_fixtures) {
    cr_assert(fixture.valid, "%s", fixture.error);

    char error[1024] = {0};
    const int replay_result = rpc_shared_replay_fixture(fixture.path, error, sizeof(error));
    cr_assert_eq(replay_result, 0, "%s: %s", fixture.path, error);
}