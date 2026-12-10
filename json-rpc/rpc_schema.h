#pragma once
#include "rpc_core.h"

#include <stdbool.h>

#define RPC_MAX_TAGS 16
#define RPC_MAX_PARAMS 32
#define RPC_MAX_ERRORS 32

typedef struct {
    const int32_t code;
    const char *message;
} method_error;

typedef struct {
    const char *name;
    const char *ref;
    const char *summary;
    const char *description;
    const bool required;
} method_parameter;

typedef struct {
    const char *name;
    const char *summary;
    const char *description;
    const char *ref;
} method_result;

typedef struct {
    const char *summary;
    const char *description;
    const char *tags[RPC_MAX_TAGS];
    const method_parameter params[RPC_MAX_PARAMS];
    const method_result result;
    const method_error errors[RPC_MAX_ERRORS];
    const bool deprecated;
} method_metadata;

typedef enum { METHOD_TYPE_SERVER, METHOD_TYPE_CLIENT } method_type;

void rpc_add_meta(const char *method, method_type type, const method_metadata *metadata) __attribute__((nonnull));

cJSON *__attribute__((returns_nonnull)) rpc_schema_methods(method_type type);

#ifdef RPC_SCHEMA_GENERATOR
#    define RPC_META(category, name, type, ...)                  \
        RPC_AUTO_INIT(rpc_meta_##category##_##name##__init) {    \
            static const method_metadata metadata = __VA_ARGS__; \
            rpc_add_meta(#category "." #name, type, &metadata);  \
        }
#else
#    define RPC_META(category, name, type, ...) \
        _Static_assert(sizeof((method_metadata)__VA_ARGS__), "invalid RPC metadata");
#endif

#define RPC_SPEC(category, name, ...) RPC_META(category, name, METHOD_TYPE_SERVER, __VA_ARGS__)
#define RPC_CALL(category, name, ...)                                    \
    static const char *method_##category##_##name = #category "." #name; \
    RPC_META(category, name, METHOD_TYPE_CLIENT, __VA_ARGS__)
