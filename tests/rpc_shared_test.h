#pragma once

#include <cjson-ext/cJSON_ex.h>
#include <rpc_core.h>

#include <stdbool.h>
#include <stddef.h>

#ifndef LPAC_RPC_FIXTURE_DIR
#    define LPAC_RPC_FIXTURE_DIR "tests/fixtures"
#endif

#define RPC_SHARED_FIXTURE_PATH_MAX 4096

typedef struct {
    cJSON *events;
    int event_count;
    int next_event;
    size_t host_request_count;
    size_t host_response_count;
    size_t callback_request_count;
    size_t callback_response_count;
    char error[1024];
} rpc_shared_state;

typedef char *(*rpc_test_client_callback)(const char *request, void *userdata);

typedef struct {
    bool valid;
    char path[RPC_SHARED_FIXTURE_PATH_MAX];
    char error[1024];
} rpc_shared_fixture_parameter;

void rpc_shared_set_replay_error(rpc_shared_state *state, const char *format, ...);
int rpc_shared_collect_fixture_paths(char ***fixture_paths, size_t *fixture_count, char *error, size_t error_size);
void rpc_shared_free_fixture_paths(char **fixture_paths, size_t fixture_count);
rpc_shared_fixture_parameter *rpc_shared_fixture_test_parameters(size_t *fixture_count);
cJSON *rpc_shared_read_fixture(const char *path, char *error, size_t error_size);
cJSON *rpc_shared_next_message(rpc_shared_state *state, bool expect_response);
int rpc_shared_compare_message(rpc_shared_state *state, bool expect_response, const cJSON *actual);
int rpc_shared_send_request(rpc_ctx *ctx, const cJSON *request, cJSON **response, void *userdata);
char *rpc_shared_client_request(const char *request, void *userdata);
int rpc_shared_replay_fixture(const char *fixture_path, char *error, size_t error_size);

int rpc_test_backend_init(rpc_test_client_callback callback, void *userdata);
char *rpc_test_backend_dispatch(const char *request);
void rpc_test_backend_free(char *response);
void rpc_test_backend_fini(void);