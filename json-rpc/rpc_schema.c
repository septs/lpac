#include "rpc_schema.h"
#include "lpac/utils.h"
#include <lpac/list.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    const method_metadata *metadata;
    method_type type;
    struct list_head list;
} schema_slot;

static LIST_HEAD(g_schema_slots);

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
    cJSON *schema = cJSON_CreateObject();
    const size_t ref_length = strlen(prefix) + strlen(type_name);
    char ref[ref_length + 1];
    snprintf(ref, ref_length + 1, "%s%s", prefix, type_name);
    cJSON_AddStringToObject(schema, "$ref", ref);
    return schema;
}

static bool rpc_schema_tag_list(cJSON *method_object, const char *const names[RPC_MAX_TAGS]) {
    _cleanup_cjson_ cJSON *tags = cJSON_CreateArray();
    for (size_t index = 0; names[index] != NULL; index++) {
        cJSON_AddItemToArray(tags, rpc_schema_ref_obj("#/components/tags/", names[index]));
    }
    if (cJSON_GetArraySize(tags) == 0)
        return NULL;
    return cJSON_AddItemToObject(method_object, "tags", cJSON_Duplicate(tags, true));
}

static bool rpc_schema_error_list(cJSON *method_object, const method_error types[RPC_MAX_ERRORS]) {
    _cleanup_cjson_ cJSON *errors = cJSON_CreateArray();
    for (size_t index = 0; index < RPC_MAX_ERRORS; index++) {
        if (!types[index].message)
            break;
        cJSON *error = cJSON_CreateObject();
        cJSON_AddNumberToObject(error, "code", types[index].code);
        cJSON_AddStringToObject(error, "message", types[index].message);
        cJSON_AddItemToArray(errors, error);
    }
    if (cJSON_GetArraySize(errors) == 0)
        return NULL;
    return cJSON_AddItemToObject(method_object, "errors", cJSON_Duplicate(errors, true));
}

static bool rpc_schema_param_list(cJSON *method_object, const method_parameter types[RPC_MAX_PARAMS]) {
    _cleanup_cjson_ cJSON *params = cJSON_CreateArray();
    for (size_t index = 0; index < RPC_MAX_PARAMS; index++) {
        if (!types[index].name)
            break;
        cJSON *definition = cJSON_CreateObject();
        cJSON_AddStringToObject(definition, "name", types[index].name);
        cJSON_AddBoolToObject(definition, "required", types[index].required);
        cJSON_AddItemToObject(definition, "schema",
                              rpc_schema_ref_obj("#/components/contentDescriptors/", types[index].type));
        cJSON_AddItemToArray(params, definition);
    }
    cJSON_AddStringToObject(method_object, "paramStructure", "by-position");
    return cJSON_AddItemToObject(method_object, "params", cJSON_Duplicate(params, true));
}

static cJSON *build_method_schema_obj(const schema_slot *slot) {
    cJSON *method_object = cJSON_CreateObject();
    cJSON_AddStringToObject(method_object, "name", slot->name);
    cJSON_AddStringToObject(method_object, "description", slot->metadata->description);
    rpc_schema_tag_list(method_object, slot->metadata->tags);
    rpc_schema_param_list(method_object, slot->metadata->params);
    cJSON_AddItemToObject(method_object, "result",
                          rpc_schema_ref_obj("#/components/contentDescriptors/", slot->metadata->result));
    rpc_schema_error_list(method_object, slot->metadata->errors);
    cJSON_AddBoolToObject(method_object, "deprecated", slot->metadata->deprecated);
    return method_object;
}

cJSON *rpc_schema_methods(const method_type type) {
    cJSON *methods = cJSON_CreateArray();
    list_for_each_entry_scoped(slot, schema_slot, &g_schema_slots, list) {
        if (slot->type == type)
            cJSON_AddItemToArray(methods, build_method_schema_obj(slot));
    }
    return methods;
}
