#include "ffi_lib.h"
#include "rpc_shared_test.h"

#include <criterion/parameterized.h>

int rpc_test_backend_init(const rpc_test_client_callback callback, void *userdata) {
    return lpac_rpc_init(callback, userdata);
}

char *rpc_test_backend_dispatch(const char *request) { return lpac_rpc_invoke(request); }

void rpc_test_backend_free(char *response) { lpac_rpc_free(response); }

void rpc_test_backend_fini(void) { lpac_rpc_fini(); }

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
