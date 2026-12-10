#pragma once
#include "cjson-ext/cJSON_ex.h"
#include "euicc/es8p.h"
#include <stdbool.h>
#include <stdint.h>

char *normalize_notification_address(char *input) __attribute__((nonnull));

bool set_server_address(const rpc_ctx *ctx, const char *server_address) __attribute__((nonnull));

cJSON *make_access_rule_list_obj(const struct es8p_metadata_access_rule *access_rule);

bool get_notification_sequence_number(double reference, uint64_t *sequence_number) __attribute__((nonnull));

bool is_confirmation_code_required(const char *b64_smdpSigned2) __attribute__((nonnull));

bool is_valid_imei(const char *imei) __attribute__((nonnull));

cJSON *make_pending_notification_obj(char *b64_PendingNotification) __attribute__((nonnull));