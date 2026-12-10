#include "cjson_ex.h"
#include "euicc/hexutil.h"
#include "lpac/utils.h"

inline cJSON *cJSON_ToStringArray(const char **elements) {
    _cleanup_cjson_ cJSON *items = cJSON_CreateArray();
    if (items == NULL)
        return NULL;
    for (int i = 0; elements[i] != NULL; i++)
        if (!cJSON_AddItemToArray(items, cJSON_CreateString(elements[i])))
            return NULL;
    return cJSON_Duplicate(items, true);
}

inline cJSON *cJSON_CreateHexadecimalString(const uint8_t *bin, const uint32_t bin_len) {
    if (bin_len > UINT16_MAX)
        return NULL;
    const uint32_t output_len = bin_len * 2U + 1U;
    _cleanup_free_ char *output = malloc(output_len);
    if (output == NULL || euicc_hexutil_bin2hex(output, output_len, bin, bin_len) < 0)
        return NULL;
    return cJSON_CreateString(output);
}

inline int cJSON_GetHexadecimalString(const cJSON *item, uint8_t **output, uint32_t *output_len) {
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
