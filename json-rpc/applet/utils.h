#pragma once
#include "cjson-ext/cJSON_ex.h"
#include "euicc/es8p.h"
#include <stdbool.h>

char *normalize_notification_address(char *input) __attribute__((nonnull));

cJSON *make_access_rule_list_obj(const struct es8p_metadata_access_rule *rules) __attribute__((nonnull));

bool is_confirmation_code_required(const char *b64_smdpSigned2) __attribute__((nonnull));