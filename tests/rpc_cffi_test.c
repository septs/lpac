#include "ffi_lib.h"
#include "rpc_shared_test.h"

#include <criterion/parameterized.h>

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static rpc_test_client_callback g_test_client_callback;
static size_t g_invalid_callback_count;
static bool g_reentrant_invoke_rejected;

static int cffi_test_client_callback(const char *request, const size_t request_len, char **response,
                                     size_t *response_len, void *userdata) {
    if (response == NULL || response_len == NULL)
        return -1;
    *response = NULL;
    *response_len = 0;

    if (g_test_client_callback == NULL || request == NULL || request_len == 0
        || memchr(request, '\0', request_len) != NULL)
        return -1;
    cJSON *parsed_request = cJSON_ParseWithLength(request, request_len);
    if (parsed_request == NULL)
        return -1;
    cJSON_Delete(parsed_request);

    char *client_response = g_test_client_callback(request, userdata);
    if (client_response == NULL)
        return 0;

    const size_t client_response_len = strlen(client_response);
    char *copy = lpac_rpc_alloc(client_response_len + 1);
    if (copy == NULL) {
        free(client_response);
        return -1;
    }
    (void)memcpy(copy, client_response, client_response_len + 1);
    free(client_response);
    *response = copy;
    *response_len = client_response_len;
    return 0;
}

static int cffi_noop_client_callback(__attribute__((unused)) const char *request,
                                     __attribute__((unused)) const size_t request_len, char **response,
                                     size_t *response_len, __attribute__((unused)) void *userdata) {
    *response = NULL;
    *response_len = 0;
    return 0;
}

static int cffi_embedded_nul_client_callback(__attribute__((unused)) const char *request,
                                             __attribute__((unused)) const size_t request_len, char **response,
                                             size_t *response_len, __attribute__((unused)) void *userdata) {
    static const char invalid_response[] = {'{', '}', '\0', ' '};
    g_invalid_callback_count++;

    char *nested_response = (char *)1;
    size_t nested_response_len = 1;
    static const char nested_request[] = "{\"jsonrpc\":\"2.0\",\"id\":42,\"method\":\"missing\",\"params\":[]}";
    g_reentrant_invoke_rejected =
        lpac_rpc_invoke(nested_request, sizeof(nested_request) - 1, &nested_response, &nested_response_len) != 0
        && nested_response == NULL && nested_response_len == 0;
    lpac_rpc_fini();

    *response = lpac_rpc_alloc(sizeof(invalid_response));
    if (*response == NULL)
        return -1;
    (void)memcpy(*response, invalid_response, sizeof(invalid_response));
    *response_len = sizeof(invalid_response);
    return 0;
}

static int cffi_missing_response_client_callback(__attribute__((unused)) const char *request,
                                                 __attribute__((unused)) const size_t request_len, char **response,
                                                 size_t *response_len, __attribute__((unused)) void *userdata) {
    *response = NULL;
    *response_len = 1;
    return 0;
}

int rpc_test_backend_init(const rpc_test_client_callback callback, void *userdata) {
    g_test_client_callback = callback;
    return lpac_rpc_init(cffi_test_client_callback, userdata);
}

char *rpc_test_backend_dispatch(const char *request) {
    char *response = NULL;
    size_t response_len = 0;
    if (lpac_rpc_invoke(request, strlen(request), &response, &response_len) != 0)
        return NULL;
    return response;
}

void rpc_test_backend_free(char *response) { lpac_rpc_free(response); }

void rpc_test_backend_fini(void) {
    lpac_rpc_fini();
    g_test_client_callback = NULL;
}

Test(rpc_cffi, invoke_rejects_invalid_requests_and_clears_outputs) {
    static const char request[] = "{}";
    static const char request_with_nul[] = {'{', '}', '\0', ' '};
    char *response = (char *)1;
    size_t response_len = 1;

    cr_assert_eq(lpac_rpc_init(cffi_noop_client_callback, NULL), 0);

    cr_assert_neq(lpac_rpc_invoke(request, 0, &response, &response_len), 0);
    cr_assert_null(response);
    cr_assert_eq(response_len, 0);

    response = (char *)1;
    response_len = 1;
    cr_assert_neq(lpac_rpc_invoke(request_with_nul, sizeof(request_with_nul), &response, &response_len), 0);
    cr_assert_null(response);
    cr_assert_eq(response_len, 0);

    response_len = 1;
    cr_assert_neq(lpac_rpc_invoke(NULL, 1, &response, &response_len), 0);
    cr_assert_null(response);
    cr_assert_eq(response_len, 0);

    lpac_rpc_fini();
}

Test(rpc_cffi, invoke_accepts_oversized_request) {
    static const char request_prefix[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"missing\",\"params\":[]}";
    char request[0x4001];
    char *response = NULL;
    size_t response_len = 0;

    cr_assert_eq(lpac_rpc_init(cffi_noop_client_callback, NULL), 0);
    (void)memcpy(request, request_prefix, sizeof(request_prefix) - 1);
    (void)memset(request + sizeof(request_prefix) - 1, ' ', sizeof(request) - (sizeof(request_prefix) - 1));

    cr_assert_eq(lpac_rpc_invoke(request, sizeof(request), &response, &response_len), 0);
    cr_assert_not_null(response);
    cr_assert_gt(response_len, 0);
    lpac_rpc_free(response);
    lpac_rpc_fini();
}

Test(rpc_cffi, callback_response_is_length_checked_and_reentry_is_rejected) {
    static const char request[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"euicc.init\",\"params\":[]}";
    char *response = NULL;
    size_t response_len = 0;

    g_invalid_callback_count = 0;
    g_reentrant_invoke_rejected = false;
    cr_assert_eq(lpac_rpc_init(cffi_embedded_nul_client_callback, NULL), 0);
    cr_assert_eq(lpac_rpc_invoke(request, sizeof(request) - 1, &response, &response_len), 0);
    cr_assert_eq(g_invalid_callback_count, 1);
    cr_assert(g_reentrant_invoke_rejected);

    cJSON *parsed_response = cJSON_ParseWithLength(response, response_len);
    cr_assert_not_null(parsed_response);
    cr_assert_not_null(cJSON_GetObjectItemCaseSensitive(parsed_response, "error"));
    cJSON_Delete(parsed_response);
    lpac_rpc_free(response);
    lpac_rpc_fini();
}

Test(rpc_cffi, callback_rejects_inconsistent_response_outputs) {
    static const char request[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"euicc.init\",\"params\":[]}";
    char *response = NULL;
    size_t response_len = 0;

    cr_assert_eq(lpac_rpc_init(cffi_missing_response_client_callback, NULL), 0);
    cr_assert_eq(lpac_rpc_invoke(request, sizeof(request) - 1, &response, &response_len), 0);

    cJSON *parsed_response = cJSON_ParseWithLength(response, response_len);
    cr_assert_not_null(parsed_response);
    cr_assert_not_null(cJSON_GetObjectItemCaseSensitive(parsed_response, "error"));
    cJSON_Delete(parsed_response);
    lpac_rpc_free(response);
    lpac_rpc_fini();
}

ParameterizedTestParameters(rpc_cffi_fixture, replay_matches_bidirectional_fixture) {
    size_t fixture_count = 0;
    rpc_shared_fixture_parameter *parameters = rpc_shared_fixture_test_parameters(&fixture_count);
    return cr_make_param_array(rpc_shared_fixture_parameter, parameters, fixture_count, NULL);
}

ParameterizedTest(rpc_shared_fixture_parameter fixture, rpc_cffi_fixture, replay_matches_bidirectional_fixture) {
    cr_assert(fixture.valid, "%s", fixture.error);

    char error[1024] = {0};
    cr_assert_eq(rpc_shared_replay_fixture(fixture.path, error, sizeof(error)), 0, "%s: %s", fixture.path, error);
}
