#include "rpc_shared_test.h"

#include <criterion/parameterized.h>
#include <stdlib.h>

int lpac_rpc_init(void);
char *lpac_rpc_server(const char *request);

static rpc_test_client_callback g_client_callback;
static void *g_client_userdata;

char *lpac_rpc_client(const char *request) {
    if (g_client_callback == NULL)
        return NULL;
    return g_client_callback(request, g_client_userdata);
}

int rpc_test_backend_init(const rpc_test_client_callback callback, void *userdata) {
    g_client_callback = callback;
    g_client_userdata = userdata;
    const int result = lpac_rpc_init();
    if (result != 0)
        rpc_test_backend_fini();
    return result;
}

char *rpc_test_backend_dispatch(const char *request) { return lpac_rpc_server(request); }

void rpc_test_backend_free(char *response) { free(response); }

void rpc_test_backend_fini(void) {
    g_client_callback = NULL;
    g_client_userdata = NULL;
}

ParameterizedTestParameters(rpc_emscripten_fixture, replay_matches_bidirectional_fixture) {
    size_t fixture_count = 0;
    rpc_shared_fixture_parameter *parameters = rpc_shared_fixture_test_parameters(&fixture_count);
    return cr_make_param_array(rpc_shared_fixture_parameter, parameters, fixture_count, NULL);
}

ParameterizedTest(rpc_shared_fixture_parameter fixture, rpc_emscripten_fixture, replay_matches_bidirectional_fixture) {
    cr_assert(fixture.valid, "%s", fixture.error);

    char error[1024] = {0};
    cr_assert_eq(rpc_shared_replay_fixture(fixture.path, error, sizeof(error)), 0, "%s: %s", fixture.path, error);
}