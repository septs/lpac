#include "cjson_ex.h"
#include "rpc_shared_test.h"

#include <criterion/criterion.h>
#include <criterion/parameterized.h>
#include <driver.h>
#include <rpc_core.h>

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    struct euicc_ctx euicc;
    rpc_ctx ctx;
    rpc_shared_state *replay;
} rpc_test_core_backend;

static rpc_test_core_backend g_backend;

int rpc_test_backend_init(const rpc_test_client_callback callback, void *userdata) {
    (void)callback;
    memset(&g_backend, 0, sizeof(g_backend));
    g_backend.replay = userdata;
    g_backend.ctx = (rpc_ctx){
        .euicc = &g_backend.euicc,
        .on_send_request = rpc_shared_send_request,
        .lcg_state = 0x13579BDF,
        .userdata = userdata,
    };
    g_backend.euicc.apdu.interface = &rpc_apdu_interface;
    g_backend.euicc.http.interface = &rpc_http_interface;
    g_backend.euicc.userdata = &g_backend.ctx;
    return 0;
}

char *rpc_test_backend_dispatch(const char *request) {
    cJSON *request_object = cJSON_Parse(request);
    if (request_object == NULL)
        return NULL;

    cJSON *response = NULL;
    (void)rpc_dispatch(&g_backend.ctx, request_object, &response);
    cJSON_Delete(request_object);
    if (response == NULL)
        return NULL;

    char *formatted_response = cJSON_PrintUnformatted(response);
    cJSON_Delete(response);
    return formatted_response;
}

void rpc_test_backend_free(char *response) { cJSON_free(response); }

void rpc_test_backend_fini(void) {
    euicc_http_cleanup(&g_backend.euicc);
    if (g_backend.euicc.http.server_address == NULL) {
        g_backend.euicc.http.server_address = strdup("rpc-test.example");
        if (g_backend.euicc.http.server_address == NULL)
            rpc_shared_set_replay_error(g_backend.replay,
                                        "Unable to allocate a server address for rpc_ctx_cleanup test");
    }
    rpc_ctx_cleanup(&g_backend.ctx);
    if (g_backend.euicc.http.server_address != NULL)
        rpc_shared_set_replay_error(g_backend.replay, "rpc_ctx_cleanup did not clear the server address");
    rpc_ctx_cleanup(&g_backend.ctx);
    memset(&g_backend, 0, sizeof(g_backend));
}

ParameterizedTestParameters(rpc_core_fixture, replay_matches_bidirectional_fixture) {
    size_t fixture_count = 0;
    rpc_shared_fixture_parameter *parameters = rpc_shared_fixture_test_parameters(&fixture_count);
    return cr_make_param_array(rpc_shared_fixture_parameter, parameters, fixture_count, NULL);
}

ParameterizedTest(rpc_shared_fixture_parameter fixture, rpc_core_fixture, replay_matches_bidirectional_fixture) {
    cr_assert(fixture.valid, "%s", fixture.error);

    char error[1024] = {0};
    cr_assert_eq(rpc_shared_replay_fixture(fixture.path, error, sizeof(error)), 0, "%s: %s", fixture.path, error);
}
