#pragma once
#include "cjson-ext/cJSON_ex.h"
#include "euicc/es8p.h"
#include <stdbool.h>

char *normalize_notification_address(char *input) __attribute__((nonnull));

cJSON *make_access_rule_list_obj(const struct es8p_metadata_access_rule *access_rule);

bool is_valid_matching_id(const char *token);

bool is_valid_imei(const char *imei) __attribute__((nonnull));

cJSON *make_pending_notification_obj(char *b64_PendingNotification) __attribute__((nonnull));

cJSON *make_last_http_status_obj(const struct euicc_ctx *ctx) __attribute__((nonnull));

cJSON *make_operator_id(const struct es10b_operator_id *op_id) __attribute__((nonnull));