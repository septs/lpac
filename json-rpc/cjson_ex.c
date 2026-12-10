#include "cjson_ex.h"

#include "euicc/base64.h"
#include "euicc/hexutil.h"
#include "lpac/utils.h"

#include <math.h>
#include <stdarg.h>

cJSON *cJSON_ToStringArray(const char **values) {
    if (values == NULL)
        return cJSON_CreateArray();
    int n = 0;
    while (values[n] != NULL)
        n++;
    return cJSON_CreateStringArray(values, n);
}

cJSON *cJSON_CreateHexadecimalString(const uint8_t *restrict bin, const uint32_t bin_len) {
    const uint32_t output_len = bin_len * 2U + 1U;
    _cleanup_free_ char *output = malloc(output_len);
    if (output == NULL)
        return NULL;
    if (euicc_hexutil_bin2hex(output, output_len, bin, bin_len) < 0)
        return NULL;
    return cJSON_CreateString(output);
}

cJSON *cJSON_CreateBase64String(const uint8_t *restrict bin, const int32_t bin_len) {
    const uint32_t size = (uint32_t)euicc_base64_encode_len(bin_len + 1);
    _cleanup_free_ char *encoded = malloc(size);
    if (euicc_base64_encode(encoded, bin, bin_len) < 0)
        return NULL;
    return cJSON_CreateString(encoded);
}

int cJSON_GetHexadecimalString(const cJSON *restrict item, uint8_t **restrict output, uint32_t *restrict output_len) {
    if (!cJSON_IsString(item) || item->valuestring == NULL)
        return -1;
    const uint32_t input_len = (uint32_t)strlen(item->valuestring);
    *output_len = input_len / 2;
    *output = malloc(*output_len);
    if (*output != NULL)
        return euicc_hexutil_hex2bin_r(*output, *output_len, item->valuestring, input_len);
    *output = NULL;
    *output_len = 0;
    return -1;
}

int cJSON_GetBase64String(const cJSON *restrict item, uint8_t **restrict output, uint32_t *restrict output_len) {
    if (!cJSON_IsString(item) || item->valuestring == NULL)
        return -1;
    *output = NULL;
    *output_len = 0;
    const int allocation_len = euicc_base64_decode_len(item->valuestring);
    if (allocation_len <= 0)
        return -1;
    *output = malloc((size_t)allocation_len);
    if (*output == NULL)
        return -1;
    const int decoded_len = euicc_base64_decode(*output, item->valuestring);
    if (decoded_len < 0) {
        free(*output);
        *output = NULL;
        return -1;
    }
    *output_len = (uint32_t)decoded_len;
    return 0;
}

int32_t cJSON_GetInt32Value(const cJSON *item, const int32_t default_value) {
    const double value = cJSON_GetNumberValue(item);
    double integer;
    if (!isfinite(value) || modf(value, &integer) != 0.0)
        return default_value;
    if (integer < INT32_MIN || integer > INT32_MAX)
        return default_value;
    return (int32_t)integer;
}

cJSON *cJSON_CreateObjectVa(JSONType first_type, ...) {
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL)
        return NULL;
    va_list args;
    va_start(args, first_type);
    JSONType type = first_type;
    while (type != JSON_TYPE_END) {
        const char *name = va_arg(args, const char *);
        cJSON *item = NULL;
        switch (type) {
        case JSON_TYPE_STR:       // string
        case JSON_TYPE_STR_REF: { // static string
            const char *value = va_arg(args, const char *);
            if (value != NULL)
                item = type == JSON_TYPE_STR_REF ? cJSON_CreateStringReference(value) : cJSON_CreateString(value);
            break;
        }
        case JSON_TYPE_STR_ARR: // string-array
            item = cJSON_ToStringArray(va_arg(args, const char **));
            break;
        case JSON_TYPE_I64: // int64
            item = cJSON_CreateNumber((double)va_arg(args, int64_t));
            break;
        case JSON_TYPE_I32: // int32
            item = cJSON_CreateNumber(va_arg(args, int32_t));
            break;
        case JSON_TYPE_FLG: // boolean
        case JSON_TYPE_IFT: // if true
            // bool promotes to int in va_arg
            item = cJSON_CreateBool(va_arg(args, int));
            if (type == JSON_TYPE_IFT && cJSON_IsFalse(item))
                goto next;
            break;
        case JSON_TYPE_ANY: // any
            item = va_arg(args, cJSON *);
            break;
        default:
            break;
        }
        if (item == NULL)
            cJSON_AddNullToObject(obj, name);
        else
            cJSON_AddItemToObjectCS(obj, name, item);
    next:
        type = va_arg(args, JSONType);
    }
    va_end(args);
    return obj;
}