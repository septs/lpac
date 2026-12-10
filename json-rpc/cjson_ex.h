#pragma once
#include "cjson/cJSON.h"
#include <stdint.h>

cJSON *cJSON_ToStringArray(const char **elements) __attribute__((nonnull));

cJSON *cJSON_CreateHexadecimalString(const uint8_t *bin, uint32_t bin_len) __attribute__((nonnull));

int cJSON_GetHexadecimalString(const cJSON *item, uint8_t **output, uint32_t *output_len) __attribute__((nonnull));
