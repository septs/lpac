#include "rpc_schema.h"

#include "cjson_ex.h"
#include "lpac/utils.h"
#include <lpac/list.h>

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    const method_metadata *metadata;
    method_type type;
    struct list_head list;
} schema_slot;

static LIST_HEAD(g_schema_slots);

#define REF_SCHEMA "#/components/schemas/"
#define REF_TAG "#/components/tags/"

void rpc_add_meta(const char *method, const method_type type, const method_metadata *metadata) {
    schema_slot *slot = malloc(sizeof(*slot));
    if (slot == NULL)
        return;
    slot->name = method;
    slot->type = type;
    slot->metadata = metadata;
    list_add_tail(&slot->list, &g_schema_slots);
}

static cJSON *rpc_schema_ref_obj(const char *prefix, const char *type_name) {
    if (!prefix || !type_name)
        return NULL;
    _cleanup_free_ char *ref = calloc(sizeof(char), strlen(prefix) + strlen(type_name) + 1);
    strcat(ref, prefix);
    strcat(ref, type_name);
    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, "$ref", ref,
        JSON_TYPE_END);
    // clang-format on
}

static cJSON *rpc_schema_tags(const char *const names[RPC_MAX_TAGS]) {
    cJSON *tags = cJSON_CreateArray();
    for (size_t index = 0; names[index] != NULL; index++) {
        const char *prefix = REF_TAG;
        const char *type_name = names[index];
        cJSON_AddItemToArray(tags, rpc_schema_ref_obj(prefix, type_name));
    }
    return tags;
}

static cJSON *rpc_schema_errors(const method_error types[RPC_MAX_ERRORS]) {
    cJSON *errors = cJSON_CreateArray();
    for (size_t index = 0; index < RPC_MAX_ERRORS; index++) {
        if (!types[index].message)
            break;
        // clang-format off
        cJSON *error = cJSON_CreateObjectVa(
            JSON_TYPE_I32, "code", types[index].code,
            JSON_TYPE_STR, "message", types[index].message,
            JSON_TYPE_END);
        // clang-format on
        cJSON_AddItemToArray(errors, error);
    }
    return errors;
}

static cJSON *rpc_schema_params(const method_parameter types[RPC_MAX_PARAMS]) {
    cJSON *params = cJSON_CreateArray();
    for (size_t index = 0; index < RPC_MAX_PARAMS; index++) {
        if (!types[index].name)
            break;
        const method_parameter param = types[index];
        // clang-format off
        cJSON *definition = cJSON_CreateObjectVa(
            JSON_TYPE_STR, "name", param.name,
            JSON_TYPE_STR, "summary", param.summary,
            JSON_TYPE_FLG, "required", param.required,
            JSON_TYPE_ANY, "schema", rpc_schema_ref_obj(REF_SCHEMA, param.ref),
            JSON_TYPE_STR, "description", param.description,
            JSON_TYPE_END);
        // clang-format on
        cJSON_AddItemToArray(params, definition);
    }
    return params;
}

static cJSON *rpc_schema_result_obj(const method_result result) {
    // clang-format off
    if (result.ref == NULL) {
        const char *title = "The result is void";
        const char *description = "The function does not return a value";
        return cJSON_CreateObjectVa(
            JSON_TYPE_STR, "name", title,
            JSON_TYPE_STR, "summary", "No return value",
            JSON_TYPE_STR, "description", description,
            JSON_TYPE_ANY, "schema", cJSON_CreateObjectVa(
                JSON_TYPE_STR, "type", "null",
                JSON_TYPE_STR, "title", title,
                JSON_TYPE_STR, "description", description,
                JSON_TYPE_END),
            JSON_TYPE_END);
    }
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, "name", result.name,
        JSON_TYPE_STR, "summary", result.summary,
        JSON_TYPE_STR, "description", result.description,
        JSON_TYPE_ANY, "schema", rpc_schema_ref_obj(REF_SCHEMA, result.ref),
        JSON_TYPE_END);
    // clang-format on
}

cJSON *rpc_schema_methods(const method_type type) {
    cJSON *methods = cJSON_CreateArray();
    list_for_each_entry_scoped(slot, schema_slot, &g_schema_slots, list) {
        if (slot->type != type)
            continue;
        const method_metadata *metadata = slot->metadata;
        // clang-format off
        cJSON* method_obj = cJSON_CreateObjectVa(
            JSON_TYPE_STR, "name", slot->name,
            JSON_TYPE_STR, "summary", metadata->summary,
            JSON_TYPE_STR, "description", metadata->description,
            JSON_TYPE_ANY, "tags", rpc_schema_tags(metadata->tags),
            JSON_TYPE_STR, "paramStructure", "by-position",
            JSON_TYPE_ANY, "params", rpc_schema_params(metadata->params),
            JSON_TYPE_ANY, "result", rpc_schema_result_obj(metadata->result),
            JSON_TYPE_ANY, "errors", rpc_schema_errors(metadata->errors),
            JSON_TYPE_FLG, "deprecated", metadata->deprecated,
            JSON_TYPE_END);
        // clang-format on
        cJSON_AddItemToArray(methods, method_obj);
    }
    return methods;
}
