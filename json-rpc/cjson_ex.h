#pragma once
#include "cjson/cJSON.h"
#include <stdint.h>

#define cJSON_GetObjectString(item, name) cJSON_GetStringValue(cJSON_GetObjectItem(item, name))
#define cJSON_GetArgument(index) cJSON_GetArrayItem(arguments, index)
#define cJSON_GetArgumentString(index) cJSON_GetStringValue(cJSON_GetArgument(index))
#define cJSON_GetArgumentNumber(index) cJSON_GetNumberValue(cJSON_GetArgument(index))
#define cJSON_GetArgumentInt32(index, default_value) cJSON_GetInt32Value(cJSON_GetArgument(index), default_value)
#define cJSON_GetArgumentBool(index) cJSON_IsTrue(cJSON_GetArgument(index))

cJSON *cJSON_ToStringArray(const char **values);

cJSON *cJSON_CreateHexadecimalString(const uint8_t *restrict bin, uint32_t bin_len) __attribute__((nonnull));

cJSON *cJSON_CreateBase64String(const uint8_t *restrict bin, int32_t bin_len) __attribute__((nonnull));

int cJSON_GetHexadecimalString(const cJSON *restrict item, uint8_t **restrict output, uint32_t *restrict output_len)
    __attribute__((nonnull));

int cJSON_GetBase64String(const cJSON *restrict item, uint8_t **restrict output, uint32_t *restrict output_len)
    __attribute__((nonnull));

int32_t cJSON_GetInt32Value(const cJSON *item, int32_t default_value);

typedef enum {
    JSON_TYPE_END = 0,
    JSON_TYPE_STR,     // char *
    JSON_TYPE_STR_REF, // const char * with static lifetime
    JSON_TYPE_SAR,     // char **
    JSON_TYPE_I64,     // int64_t
    JSON_TYPE_I32,     // int32_t
    JSON_TYPE_FLG,     // bool
    JSON_TYPE_IFT,     // if true
    JSON_TYPE_ANY,     // any
} JSONType;

cJSON *cJSON_CreateObjectVa(JSONType first_type, ...);