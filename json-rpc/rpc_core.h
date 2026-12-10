#pragma once
#include "cjson-ext/cJSON_ex.h"
#include "euicc/euicc.h"
#include <stdbool.h>

typedef struct rpc_ctx rpc_ctx;

typedef int (*rpc_send_function)(rpc_ctx *ctx, cJSON *envelope, cJSON **response, void *userdata);

typedef cJSON *(*method_handler)(rpc_ctx *ctx, const cJSON *arguments);

struct rpc_ctx {
    struct euicc_ctx *euicc;
    rpc_send_function on_send_request;
    void *userdata;
};

// region method registry

void rpc_add_handler(const char *method, method_handler handler) __attribute__((nonnull));

#if defined(_MSC_VER)
#    pragma section(".CRT$XCU", read)
#    define RPC_AUTO_INIT(fn_name)                                                                          \
        static void fn_name(void);                                                                          \
        __declspec(allocate(".CRT$XCU")) static void(__cdecl *const fn_name##_initializer)(void) = fn_name; \
        static void fn_name(void)
#elif defined(__GNUC__) || defined(__clang__)
#    define RPC_AUTO_INIT(fn_name)                              \
        static void fn_name(void) __attribute__((constructor)); \
        static void fn_name(void)
#else
#    error "RPC_METHOD requires compiler support for startup registration"
#endif

#define RPC_HANDLER_NAME(category, name) handle_##category##_##name

#define RPC_METHOD(category, name)                                                        \
    static cJSON *RPC_HANDLER_NAME(category, name)(rpc_ctx * ctx, const cJSON *params);   \
    RPC_AUTO_INIT(RPC_HANDLER_NAME(category, name##__init)) {                             \
        rpc_add_handler(#category "." #name, RPC_HANDLER_NAME(category, name));           \
    }                                                                                     \
    static cJSON *RPC_HANDLER_NAME(category, name)(__attribute__((unused)) rpc_ctx * ctx, \
                                                   __attribute__((unused)) const cJSON *arguments)

// endregion

// region helper utility

bool is_rpc_response(const cJSON *message) __attribute__((nonnull));

cJSON *make_request_object(const cJSON *id, const char *method, const cJSON *params) __attribute__((nonnull(2)));

cJSON *make_response_object(const cJSON *id, cJSON *result);

// endregion

// region context

int rpc_send_request(rpc_ctx *ctx, const char *method, const cJSON *params, cJSON **result, cJSON **error)
    __attribute__((nonnull(1, 2)));

int rpc_send_notify(rpc_ctx *ctx, const char *method, const cJSON *params) __attribute__((nonnull(1, 2)));

cJSON *rpc_execute_request(rpc_ctx *ctx, const cJSON *request) __attribute__((nonnull));

// endregion

// region error handling

#define ERR_OPERATION_FAILED 1000
#define ERR_INVALID_ARGUMENT 1100
#define ERR_NOT_IMPLEMENTED 1200

cJSON *rpc_error_with_data(int32_t code, const char *message, cJSON *data) __attribute__((nonnull(2)));

#define rpc_error(code, message) rpc_error_with_data((code), (message), NULL)

#define RPC_ERR_PARSING_FAILED rpc_error(-32700, "Parsing Error")
#define RPC_ERR_INVALID_REQUEST rpc_error(-32600, "Invalid Request")
#define RPC_ERR_METHOD_NOT_FOUND rpc_error(-32601, "Method Not Found")
#define RPC_ERR_INVALID_PARAMS rpc_error(-32602, "Invalid Parameters")
#define RPC_ERR_INTERNAL_ERROR rpc_error(-32603, "Internal Error")
#define RPC_ERR_ID_NOT_ACCEPTED rpc_error(-32604, "The 'id' field only accepts integers or strings")

// endregion
