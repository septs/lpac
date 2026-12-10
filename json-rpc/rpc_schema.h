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

typedef enum {
    METHOD_TYPE_SERVER,
    METHOD_TYPE_CLIENT,
} method_type;

void rpc_add_meta(const char *method, method_type type, const method_metadata *metadata) __attribute__((nonnull));

cJSON *__attribute__((returns_nonnull)) rpc_schema_methods(method_type type);

#define RPC_META_NAME(category, name) rpc_meta_##category##_##name
#define RPC_METHOD_NAME(category, name) static const char *method_##category##_##name

#ifdef RPC_SCHEMA_GENERATOR
#    define RPC_META(category, name, type)                                           \
        static const method_metadata RPC_META_NAME(category, name);                  \
        RPC_AUTO_INIT(RPC_META_NAME(category, name##__init)) {                       \
            rpc_add_meta(#category "." #name, type, &RPC_META_NAME(category, name)); \
        }                                                                            \
        static const method_metadata RPC_META_NAME(category, name)
#else
#    define RPC_META(category, name, type) \
        static const method_metadata RPC_META_NAME(category, name) __attribute__((unused))
#endif

#define RPC_SPEC(category, name) RPC_META(category, name, METHOD_TYPE_SERVER)
#define RPC_CALL(category, name)                           \
    RPC_METHOD_NAME(category, name) = #category "." #name; \
    RPC_META(category, name, METHOD_TYPE_CLIENT)
