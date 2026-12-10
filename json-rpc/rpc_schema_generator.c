#include "rpc_schema.h"

#include "lpac/utils.h"

#include <libgen.h>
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

static int write_json_file(__attribute__((nonnull)) const char *path, __attribute__((nonnull)) const char *contents) {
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

    _cleanup_cjson_free_ const char *generated_schema = cJSON_PrintUnformatted(schema);
    if (generated_schema == NULL) {
        fprintf(stderr, "Failed to generate JSON schema\n");
        return -1;
    }

    return write_json_file(argv[2], generated_schema) == 0 ? 0 : 1;
}
