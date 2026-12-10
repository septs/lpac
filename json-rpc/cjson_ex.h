#pragma once
#include "cjson/cJSON.h"
#include <stdint.h>

#define cJSON_GetObjectString(item, name) cJSON_GetStringValue(cJSON_GetObjectItem(item, name))
#define cJSON_GetArgument(index) cJSON_GetArrayItem(arguments, index)
#define cJSON_GetArgumentString(index) cJSON_GetStringValue(cJSON_GetArgument(index))
#define cJSON_GetArgumentNumber(index) cJSON_GetNumberValue(cJSON_GetArgument(index))
#define cJSON_GetArgumentBool(index) cJSON_IsTrue(cJSON_GetArgument(index))

cJSON *cJSON_ToStringArray(const char **values);

cJSON *cJSON_CreateHexadecimalString(const uint8_t *bin, uint32_t bin_len) __attribute__((nonnull));

cJSON *cJSON_CreateBase64String(const uint8_t *bin, int32_t bin_len) __attribute__((nonnull));

int cJSON_GetHexadecimalString(const cJSON *item, uint8_t **output, uint32_t *output_len) __attribute__((nonnull));

int cJSON_GetBase64String(const cJSON *item, uint8_t **output, uint32_t *output_len) __attribute__((nonnull));

typedef enum {
    JSON_TYPE_END = 0,
    JSON_TYPE_STR, // char *
    JSON_TYPE_SAR, // char **
    JSON_TYPE_I64, // int64_t
    JSON_TYPE_I32, // int32_t
    JSON_TYPE_FLG, // bool
    JSON_TYPE_ANY, // any
} JSONType;

cJSON *cJSON_CreateObjectVa(JSONType first_type, ...);