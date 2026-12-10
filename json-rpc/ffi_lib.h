#pragma once
#include <stddef.h>

#if defined(_WIN32)
#    define LPAC_RPC_CFFI_API __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#    define LPAC_RPC_CFFI_API __attribute__((visibility("default")))
#else
#    define LPAC_RPC_CFFI_API
#endif

/**
 * Handle a request sent from LPAC to the host.
 *
 * The request MUST be readable for request_len bytes; the length excludes an optional NUL terminator. On success, set
 * both output parameters, which MUST refer to separate writable objects. For notifications, set the response to NULL
 * and its length to zero. Otherwise, return exact JSON response bytes allocated with lpac_rpc_alloc(); the response
 * length excludes an optional NUL terminator. The request bytes and output parameter objects MUST NOT overlap.
 * Embedded NUL bytes are NOT ALLOWED.
 *
 * @return 0 on success, otherwise non-zero.
 */
typedef int (*lpac_rpc_client_callback)(const char *restrict request, size_t request_len, char **restrict response,
                                        size_t *restrict response_len, void *userdata);

LPAC_RPC_CFFI_API const char *lpac_version(void);

LPAC_RPC_CFFI_API int lpac_rpc_init(lpac_rpc_client_callback callback, void *userdata);

LPAC_RPC_CFFI_API void lpac_rpc_fini(void);

/**
 * Process a JSON-RPC request received from the host.
 *
 * The request MUST be readable for request_len bytes; the length excludes an optional NUL terminator and MUST NOT
 * exceed 16 KiB. Embedded NUL bytes are rejected. On success, response receives a NUL-terminated JSON-RPC response
 * allocated by LPAC, and response_len receives its length excluding the terminator. Both output pointers are required,
 * MUST refer to separate writable objects, and are cleared on failure when valid. The request bytes and output
 * parameter objects MUST NOT overlap.
 *
 * @return 0 on success, otherwise non-zero.
 */
LPAC_RPC_CFFI_API int lpac_rpc_invoke(const char *restrict request, size_t request_len, char **restrict response,
                                      size_t *restrict response_len);

LPAC_RPC_CFFI_API char *lpac_rpc_alloc(size_t size);

LPAC_RPC_CFFI_API void lpac_rpc_free(void *memory);