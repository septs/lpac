#pragma once
#include "cjson-ext/cJSON_ex.h"
#include "euicc/euicc.h"
#include <stdbool.h>

typedef struct rpc_ctx rpc_ctx;

/**
 * @brief Send a JSON-RPC envelope to the remote peer.
 *
 * @details The callback is provided by the transport. For requests, it MUST
 *          store the received response in `*response`; for notifications,
 *          `response` MUST be NULL and the callback MUST NOT expect a response.
 *
 * @param ctx RPC context associated with the call.
 * @param request JSON-RPC request or notification to send.
 * @param response Output pointer for the received response, or NULL for a notification.
 * @param userdata Transport-specific data from the RPC context.
 * @return 0 on success; a non-zero value on transport failure.
 */
typedef int (*rpc_send_request)(rpc_ctx *ctx, const cJSON *request, cJSON **response, void *userdata)
    __attribute__((nonnull(1, 2)));

/**
 * @brief Handle a method invoked on the local peer.
 *
 * @param ctx RPC context for the invocation.
 * @param arguments Method parameters, represented as a JSON array.
 * @return A JSON result object, or a JSON-RPC error object to report failure.
 *         Ownership of the returned object transfers to the RPC runtime.
 */
typedef cJSON *(*method_handler)(rpc_ctx *ctx, const cJSON *arguments) __attribute__((nonnull));

/**
 * The RPC context
 */
struct rpc_ctx {
    struct euicc_ctx *euicc;
    rpc_send_request on_send_request;
    uint32_t lcg_state;
    void *userdata;
};

// region utility

/**
 * @brief Check whether an envelope is a notification.
 *
 * @details An envelope is considered a notification when it is a JSON object
 *          without an `id` member or with a null `id`.
 *
 * @param envelope JSON-RPC envelope to inspect; MAY be NULL.
 * @return true if the envelope is a notification; otherwise false.
 */
bool rpc_is_notification(const cJSON *envelope);

/**
 * @brief Check whether an envelope has the shape of a JSON-RPC response.
 *
 * @details The envelope MUST be an object with exactly three members:
 *          `jsonrpc`, `id`, and exactly one of `result` or `error`. The
 *          `jsonrpc` member MUST be the string `2.0`.
 *
 * @param envelope JSON-RPC envelope to inspect.
 * @return true if the envelope has the expected response shape; otherwise false.
 */
bool rpc_is_response(const cJSON *envelope) __attribute__((nonnull));

/**
 * @brief Check whether a response matches a request.
 *
 * @details The request and response match when their `id` members are equal.
 *
 * @param request JSON-RPC request whose identifier is compared.
 * @param envelope JSON-RPC response whose identifier is compared.
 * @return true if the identifiers match; otherwise false.
 */
bool rpc_is_match_response(const cJSON *request, const cJSON *envelope) __attribute__((nonnull));

/**
 * @brief Create a JSON-RPC 2.0 request object.
 *
 * @details The identifier is copied. A NULL `params` value becomes an empty
 *          array; a non-array value is wrapped in an array; an array is copied.
 *
 * @param id Request identifier to copy; MAY be NULL to create a notification-style envelope.
 * @param method Method name.
 * @param params Parameters to normalize and copy, or NULL for no parameters.
 * @return Newly allocated request object, or NULL if allocation fails. The
 *         caller owns the returned object.
 */
cJSON *make_request_obj(const cJSON *id, const char *method, const cJSON *params) __attribute__((nonnull(2)));

/**
 * @brief Create a JSON-RPC 2.0 response object.
 *
 * @details If `result` has the shape of a JSON-RPC error object, it is stored
 *          under `error`; otherwise it is stored under `result`. The identifier
 *          is copied and ownership of `result` is transferred to the new object.
 *
 * @param id Request identifier to copy.
 * @param result Result or error object to include; ownership is transferred.
 * @return Newly allocated response object, or NULL if allocation fails. The
 *         caller owns the returned object.
 */
cJSON *make_response_obj(const cJSON *id, cJSON *result) __attribute__((nonnull(2)));

// endregion

// region method registry

/**
 * @brief Register a local method handler.
 *
 * @details The handler is associated with the supplied method name and can be
 *          invoked when a matching request is passed to rpc_invoke().
 *
 * @param method Fully qualified method name.
 * @param handler Function that handles calls to the method.
 */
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

/**
 * @brief Declare and register a JSON-RPC method handler.
 *
 * @details Defines a handler named `handle_<category>_<name>` and registers it
 *          during program initialization under the method name
 *          `<category>.<name>`.
 *
 * @param category Method namespace/category token.
 * @param name Method name token.
 */
#define RPC_METHOD(category, name)                                                        \
    static cJSON *RPC_HANDLER_NAME(category, name)(rpc_ctx * ctx, const cJSON *params);   \
    RPC_AUTO_INIT(RPC_HANDLER_NAME(category, name##__init)) {                             \
        rpc_add_handler(#category "." #name, RPC_HANDLER_NAME(category, name));           \
    }                                                                                     \
    static cJSON *RPC_HANDLER_NAME(category, name)(__attribute__((unused)) rpc_ctx * ctx, \
                                                   __attribute__((unused)) const cJSON *arguments)

// endregion

// region error handling

// Error codes use 0xCCSS: category byte followed by subtype byte.

#define ERR_OPERATION_FAILED 1000
#define ERR_INTERNAL_ERROR 1001

#define ERR_INVALID_ARGUMENT 2000
#define ERR_INVALID_FORMAT 2001
#define ERR_OUT_OF_RANGE 2002
#define ERR_INVALID_VALUE 2003
#define ERR_MISSING_ARGUMENT 2004
#define ERR_PARSE_FAILED 2005

#define ERR_INVALID_STATE 3000

/**
 * @brief Create a JSON-RPC error object.
 *
 * @details The returned object contains `code`, `message`, and `data` members;
 *          `data` is set to JSON null. The `message` member MUST be a string
 *          that provides a short description of the error and SHOULD be
 *          limited to a concise single sentence.
 *
 * @param code Application or protocol error code.
 * @param message Short, human-readable description of the error.
 * @return Newly allocated JSON-RPC error object, or NULL if allocation fails.
 *         The caller owns the returned object.
 */
cJSON *rpc_error(int32_t code, const char *message) __attribute__((nonnull(2)));

#define RPC_ERR_PARSING_FAILED rpc_error(-32700, "The request could not be parsed")
#define RPC_ERR_INVALID_REQUEST rpc_error(-32600, "The request is invalid")
#define RPC_ERR_METHOD_NOT_FOUND rpc_error(-32601, "The requested method was not found")
#define RPC_ERR_INVALID_PARAMS rpc_error(-32602, "The 'params' member MUST be an array when present and non-null")
#define RPC_ERR_INTERNAL_ERROR rpc_error(-32603, "The server encountered an internal error")
#define RPC_ERR_INVALID_VERSION rpc_error(-32604, "The 'jsonrpc' member MUST be the string '2.0'")
#define RPC_ERR_INVALID_ID rpc_error(-32605, "The 'id' member MUST be a string or finite number")
#define RPC_ERR_INVALID_METHOD rpc_error(-32606, "The 'method' member MUST be a string")

// endregion

/**
 * @brief Call a method on the remote peer.
 *
 * @details Creates a request, sends it using the context transport, and checks
 *          that the response identifier matches. The output pointers are
 *          initialized to NULL; any returned result or error is a copy owned
 *          by the caller. Either output pointer MAY be NULL.
 *
 * @param ctx RPC context containing the transport callback and user data.
 * @param method Remote method name.
 * @param params Method parameters, or NULL for no parameters.
 * @param result Output for the response result, or NULL if not needed.
 * @param error Output for the response error, or NULL if not needed.
 * @return 0 if a matching response was received; -1 if request creation,
 *         transport, or response matching fails.
 */
int rpc_call(rpc_ctx *ctx, const char *method, const cJSON *params, cJSON **result, cJSON **error)
    __attribute__((nonnull(1, 2)));

/**
 * @brief Send a notification to the remote peer.
 *
 * @details Creates a request envelope without an identifier and sends it
 *          without waiting for a response.
 *
 * @param ctx RPC context containing the transport callback and user data.
 * @param method Remote method name.
 * @param params Notification parameters, or NULL for no parameters.
 * @return The transport callback's status; -1 if the notification cannot be
 *         created.
 */
int rpc_notify(rpc_ctx *ctx, const char *method, const cJSON *params) __attribute__((nonnull));

/**
 * @brief Invoke a method on the local peer.
 *
 * @details Validates the request and dispatches it to the registered handler.
 *          The response output is initialized to NULL and, when created, is
 *          owned by the caller. A JSON-RPC error response is produced when
 *          request validation or method lookup fails.
 *
 * @param ctx RPC context passed to the method handler.
 * @param request JSON-RPC request object to validate and dispatch.
 * @param response Output for the generated JSON-RPC response.
 * @return 0 if the handler succeeds; -1 if validation, dispatch, or the
 *         handler reports an error.
 */
int rpc_dispatch(rpc_ctx *ctx, const cJSON *request, cJSON **response) __attribute__((nonnull));

/**
 * @brief Release resources retained by the RPC context.
 *
 * @details Frees the server address stored in the associated eUICC context
 *          and clears the pointer. Safe to call more than once.
 *
 * @param ctx RPC context to clean up.
 */
void rpc_ctx_cleanup(const rpc_ctx *ctx) __attribute__((nonnull));