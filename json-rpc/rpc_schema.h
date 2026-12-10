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
    const char *type;
    const bool required;
} method_parameter;

typedef struct {
    const char *description;
    const char *tags[RPC_MAX_TAGS];
    const method_parameter params[RPC_MAX_PARAMS];
    const char *result;
    const method_error errors[RPC_MAX_ERRORS];
    const bool deprecated;
} method_metadata;

typedef enum {
    METHOD_TYPE_SERVER,
    METHOD_TYPE_CLIENT,
} method_type;

void rpc_add_meta(const char *method, method_type type, const method_metadata *metadata) __attribute__((nonnull));

cJSON *rpc_schema_methods(method_type type);

#define RPC_META_NAME(category, name) rpc_meta_##category##_##name

#ifdef RPC_SCHEMA_GENERATOR
#    define RPC_SPEC(category, name)                                                               \
        static const method_metadata RPC_META_NAME(category, name);                                \
        RPC_AUTO_INIT(RPC_META_NAME(category, name##__init)) {                                     \
            rpc_add_meta(#category "." #name, METHOD_TYPE_SERVER, &RPC_META_NAME(category, name)); \
        }                                                                                          \
        static const method_metadata RPC_META_NAME(category, name)
#    define RPC_CALL(category, name)                                                               \
        static const method_metadata RPC_META_NAME(category, name);                                \
        RPC_AUTO_INIT(RPC_META_NAME(category, name##__init)) {                                     \
            rpc_add_meta(#category "." #name, METHOD_TYPE_CLIENT, &RPC_META_NAME(category, name)); \
        }                                                                                          \
        static const char *method_##category##_##name = #category "." #name;                       \
        static const method_metadata RPC_META_NAME(category, name)
#elif defined(__GNUC__) || defined(__clang__)
#    define RPC_SPEC(category, name) static const method_metadata RPC_META_NAME(category, name) __attribute__((unused))
#    define RPC_CALL(category, name)                                         \
        static const char *method_##category##_##name = #category "." #name; \
        RPC_SPEC(category, name)
#else
#    define RPC_SPEC(category, name)

static const method_metadata RPC_META_NAME(category, name)
#    define RPC_CALL(category, name)                                         \
        static const char *method_##category##_##name = #category "." #name; \
        RPC_SPEC(category, name)
#endif
