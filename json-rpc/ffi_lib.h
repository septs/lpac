#pragma once
#include <stddef.h>

#if defined(_WIN32)
#    define LPAC_RPC_CFFI_API __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#    define LPAC_RPC_CFFI_API __attribute__((visibility("default")))
#else
#    define LPAC_RPC_CFFI_API
#endif

typedef char *(*lpac_rpc_client_callback)(const char *request, void *userdata);

LPAC_RPC_CFFI_API const char *lpac_version(void);

LPAC_RPC_CFFI_API int lpac_rpc_init(lpac_rpc_client_callback callback, void *userdata);

LPAC_RPC_CFFI_API void lpac_rpc_fini(void);

LPAC_RPC_CFFI_API char *lpac_rpc_invoke(const char *request);

LPAC_RPC_CFFI_API char *lpac_rpc_alloc(size_t size);

LPAC_RPC_CFFI_API void lpac_rpc_free(void *memory);