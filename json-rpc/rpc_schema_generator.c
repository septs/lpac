#include "rpc_schema.h"

#include "lpac/utils.h"

#include <ctype.h>
#include <errno.h>
#include <libgen.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

__attribute__((nonnull)) static cJSON *read_json_file(const char *path) {
    FILE *input = fopen(path, "rb");
    if (!input) {
        fprintf(stderr, "Failed to open schema file: %s\n", path);
        return NULL;
    }

    if (fseek(input, 0, SEEK_END) != 0) {
        fprintf(stderr, "Failed to seek schema file: %s\n", path);
        fclose(input);
        return NULL;
    }

    const long file_size = ftell(input);
    if (file_size < 0 || fseek(input, 0, SEEK_SET) != 0) {
        fprintf(stderr, "Failed to read schema file: %s\n", path);
        fclose(input);
        return NULL;
    }
    if ((uintmax_t)file_size >= SIZE_MAX) {
        fprintf(stderr, "Schema file is too large: %s\n", path);
        fclose(input);
        return NULL;
    }

    const size_t size = (size_t)file_size;
    _cleanup_free_ char *contents = malloc(size + 1);
    if (!contents) {
        fprintf(stderr, "Failed to allocate memory for schema file: %s\n", path);
        fclose(input);
        return NULL;
    }

    const size_t bytes_read = fread(contents, 1, size, input);
    const int close_result = fclose(input);
    if (bytes_read != size || close_result != 0) {
        fprintf(stderr, "Failed to read schema file: %s\n", path);
        return NULL;
    }
    contents[size] = '\0';

    return cJSON_Parse(contents);
}

__attribute__((nonnull)) static cJSON *resolve_pointer(const cJSON *root, const char *reference) {
    if (reference[0] != '#' || reference[1] != '/')
        return NULL;
    const size_t reference_length = strlen(reference);
    _cleanup_free_ char *pointer = malloc(reference_length);
    if (pointer == NULL)
        return NULL;
    const size_t pointer_length = reference_length - 1;
    memcpy(pointer, reference + 1, pointer_length + 1);
    cJSON *target = (cJSON *)root;
    const char *token = pointer + 1;
    if (strchr(token, '~') != NULL)
        return NULL;
    while (true) {
        char *separator = strchr(token, '/');
        if (separator != NULL)
            *separator = '\0';
        if (cJSON_IsObject(target)) {
            target = cJSON_GetObjectItemCaseSensitive(target, token);
        } else if (cJSON_IsArray(target)) {
            if (!isdigit(token[0]) || (token[0] == '0' && token[1] != '\0'))
                return NULL;
            errno = 0;
            char *end = NULL;
            const uint64_t index = strtoul(token, &end, 10);
            if (end == token || *end != '\0' || errno == ERANGE || index > INT_MAX)
                return NULL;
            target = cJSON_GetArrayItem(target, (int)index);
        } else {
            return NULL;
        }

        if (target == NULL)
            return NULL;
        if (separator == NULL)
            return target;
        token = separator + 1;
    }
}

__attribute__((nonnull)) static bool validate_refs(const cJSON *root, const cJSON *value) {
    for (const cJSON *item = value->child; item != NULL; item = item->next) {
        if (item->string != NULL && strcmp(item->string, "$ref") == 0) {
            if (!cJSON_IsString(item) || item->valuestring == NULL) {
                fprintf(stderr, "Invalid '$ref' value\n");
                return false;
            }
            if (resolve_pointer(root, item->valuestring) == NULL) {
                fprintf(stderr, "Unresolved JSON Pointer in '$ref': %s\n", item->valuestring);
                return false;
            }
        }
        if (!validate_refs(root, item))
            return false;
    }
    return true;
}

typedef struct ref_stack {
    const cJSON *target;
    const struct ref_stack *parent;
} ref_stack;

static bool merge_ref_siblings(cJSON *target, const cJSON *reference) {
    for (const cJSON *item = reference->child; item != NULL; item = item->next) {
        if (item->string == NULL || strcmp(item->string, "$ref") == 0)
            continue;

        cJSON *copy = cJSON_Duplicate(item, true);
        if (copy == NULL)
            return false;

        const cJSON *existing = cJSON_GetObjectItemCaseSensitive(target, item->string);
        const cJSON_bool result = (existing != NULL ? cJSON_ReplaceItemInObjectCaseSensitive(target, item->string, copy)
                                                    : cJSON_AddItemToObject(target, item->string, copy));
        if (!result) {
            cJSON_Delete(copy);
            return false;
        }
    }
    return true;
}

static cJSON *expand_refs(const cJSON *root, cJSON *value, const ref_stack *stack) {
    if (cJSON_IsObject(value)) {
        const cJSON *reference = cJSON_GetObjectItemCaseSensitive(value, "$ref");
        if (reference != NULL) {
            const cJSON *target = resolve_pointer(root, reference->valuestring);
            for (const ref_stack *item = stack; item != NULL; item = item->parent) {
                if (item->target == target) {
                    fprintf(stderr, "Cyclic JSON Pointer in '$ref': %s\n", reference->valuestring);
                    return NULL;
                }
            }

            cJSON *expanded = cJSON_Duplicate(target, true);
            if (expanded == NULL)
                return NULL;
            if (cJSON_IsObject(value)) {
                if (!cJSON_IsObject(expanded)) {
                    for (const cJSON *item = value->child; item != NULL; item = item->next) {
                        if (item->string != NULL && strcmp(item->string, "$ref") != 0) {
                            fprintf(stderr, "Cannot merge '$ref' fields into a non-object target\n");
                            cJSON_Delete(expanded);
                            return NULL;
                        }
                    }
                } else if (!merge_ref_siblings(expanded, value)) {
                    cJSON_Delete(expanded);
                    return NULL;
                }
            }

            const ref_stack next = {.target = target, .parent = stack};
            cJSON *target_copy = expanded;
            expanded = expand_refs(root, target_copy, &next);
            if (expanded == NULL) {
                cJSON_Delete(target_copy);
                return NULL;
            }
            if (expanded != target_copy)
                cJSON_Delete(target_copy);
            return expanded;
        }
    }

    if (cJSON_IsObject(value) || cJSON_IsArray(value)) {
        cJSON *item = NULL;
        cJSON_ArrayForEach(item, value) {
            cJSON *expanded = expand_refs(root, item, stack);
            if (expanded == NULL)
                return NULL;
            if (expanded == item)
                continue;
            const cJSON_bool result =
                (cJSON_IsObject(value) ? cJSON_ReplaceItemInObjectCaseSensitive(value, item->string, expanded)
                                       : cJSON_ReplaceItemViaPointer(value, item, expanded));
            if (!result) {
                cJSON_Delete(expanded);
                return NULL;
            }
            item = expanded;
        }
    }
    return value;
}

static void remove_empty_fields(cJSON *value) {
    if (!cJSON_IsObject(value) && !cJSON_IsArray(value))
        return;

    cJSON *item = NULL;
    cJSON_ArrayForEach(item, value) remove_empty_fields(item);

    if (!cJSON_IsObject(value))
        return;

    item = value->child;
    while (item != NULL) {
        cJSON *next = item->next;
        if (cJSON_IsNull(item) || cJSON_IsFalse(item))
            cJSON_Delete(cJSON_DetachItemViaPointer(value, item));
        item = next;
    }
}

__attribute__((nonnull)) static int write_json_file(const char *path, const char *contents) {
    FILE *output = fopen(path, "w");
    if (!output) {
        fprintf(stderr, "Failed to open output file: %s\n", path);
        return -1;
    }

    const int write_result = fputs(contents, output);
    const int close_result = fclose(output);
    if (write_result < 0 || close_result != 0) {
        fprintf(stderr, "Failed to write output file: %s\n", path);
        return -1;
    }
    return 0;
}

int main(const int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <schema-file> <output-file>\n", argv[0]);
        return 1;
    }

    _cleanup_cjson_ cJSON *schema = read_json_file(argv[1]);
    if (schema == NULL) {
        fprintf(stderr, "Failed to read JSON schema file: %s\n", argv[1]);
        return -1;
    }

    {
        // info = schema.info
        cJSON *info = cJSON_GetObjectItem(schema, "info");
        // info.version = LPAC_VERSION
        cJSON_ReplaceItemInObject(info, "version", cJSON_CreateString(LPAC_VERSION));
    }
    cJSON *methods = NULL;
    if (strcmp(basename(argv[1]), "schema.server.json") == 0) {
        methods = rpc_schema_methods(METHOD_TYPE_SERVER);
    } else if (strcmp(basename(argv[1]), "schema.client.json") == 0) {
        methods = rpc_schema_methods(METHOD_TYPE_CLIENT);
    }
    if (methods == NULL) {
        fprintf(stderr, "Failed to generate JSON schema methods\n");
        return -1;
    }
    // schema.methods = rpc_schema_methods(METHOD_TYPE_SERVER | METHOD_TYPE_CLIENT)
    cJSON_ReplaceItemInObject(schema, "methods", methods);
    if (!validate_refs(schema, schema))
        return -1;

    cJSON *expanded_schema = expand_refs(schema, schema, NULL);
    if (expanded_schema == NULL) {
        fprintf(stderr, "Failed to expand JSON schema references\n");
        return -1;
    }
    if (expanded_schema != schema) {
        cJSON_Delete(schema);
        schema = expanded_schema;
    }
    remove_empty_fields(schema);
    cJSON_DeleteItemFromObjectCaseSensitive(schema, "components");

    _cleanup_cjson_free_ const char *generated_schema = cJSON_PrintUnformatted(schema);
    if (generated_schema == NULL) {
        fprintf(stderr, "Failed to generate JSON schema\n");
        return -1;
    }

    return write_json_file(argv[2], generated_schema) == 0 ? 0 : 1;
}
