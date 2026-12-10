#include "applet.h"

#include "euicc/tostr.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

inline char *normalize_notification_address(char *input) {
    while (isspace(*input)) // Remove leading whitespace
        input++;
    if (*input == '\0') // Remove trailing whitespace
        return input;
    // Check if the string is not empty after leading whitespace removal
    char *end = input + strlen(input) - 1;
    while (end >= input && isspace(*end)) {
        *end = '\0';
        end--;
    }
    return input;
}

inline cJSON *make_access_rule_list_obj(const struct es8p_metadata_access_rule *access_rule) {
    cJSON *rules = cJSON_CreateArray();
    if (rules == NULL || access_rule == NULL)
        return rules;
    const struct es8p_metadata_access_rule *r_ptr = access_rule;
    while (r_ptr) {
        // clang-format off
        cJSON *rule = cJSON_CreateObjectVa(
            JSON_TYPE_STR, "certificate_hash", r_ptr->certificateHash,
            JSON_TYPE_STR, "package_name", r_ptr->packageName,
            JSON_TYPE_END);
        // clang-format on
        cJSON_AddItemToArray(rules, rule);
        r_ptr = r_ptr->next;
    }
    return rules;
}

inline bool is_valid_matching_id(const char *token) {
    const size_t length = strlen(token);
    for (size_t index = 0; index < length; index++) {
        // It SHALL consist only of uppercase alphanumeric characters (0-9, A-Z) and the "-" in any combination.
        // from SGP.22 v2.2.2 (4.1.1 Matching ID)
        if (isalnum(token[index]) || token[index] == '-')
            continue;
        return false;
    }
    return true;
}

inline bool is_valid_imei(const char *imei) {
    const size_t n = strlen(imei);
    if (!(n == 8 || n == 15))
        return false; // Allow to accept TAC or IMEI
    int sum = 0;
    for (size_t index = 0; index < n; index++) {
        if (imei[index] < '0' || imei[index] > '9')
            return false;
        int digit = imei[index] - '0';
        if (index % 2 == 1) {
            digit *= 2;
            if (digit > 9)
                digit -= 9;
        }
        sum += digit;
    }
    if (n == 8)
        return true;
    return (sum % 10 == 0);
}

inline cJSON *make_pending_notification_obj(char *b64_PendingNotification) {
    _cleanup_(es10b_load_bound_profile_package_result_free) //
        struct es10b_load_bound_profile_package_result result = {0};
    _cleanup_es10b_notification_metadata_list_ //
        struct es10b_notification_metadata_list *metadata = malloc(sizeof(*metadata));
    if (metadata == NULL)
        return NULL;
    const int ret = es10b_ex_pending_notification_parse(b64_PendingNotification, &result, metadata);
    if (ret < 0)
        return NULL;
    cJSON *installation_result = NULL;
    if (metadata->profileManagementOperation == ES10B_PROFILE_MANAGEMENT_OPERATION_INSTALL) {
        cJSON *isdp_aid = NULL, *sima_response = NULL;
        if (result.aid_len > 0)
            isdp_aid = cJSON_CreateHexadecimalString(result.aid, (uint32_t)result.aid_len);
        if (result.sima_response_len > 0)
            sima_response = cJSON_CreateHexadecimalString(result.sima_response, (uint32_t)result.sima_response_len);
        // clang-format off
        installation_result = cJSON_CreateObjectVa(
            JSON_TYPE_STR, "error_reason", euicc_errorreason2str(result.errorReason),
            JSON_TYPE_STR, "bpp_command_id", euicc_bppcommandid2str(result.bppCommandId),
            JSON_TYPE_ANY, "isdp_aid", isdp_aid,
            JSON_TYPE_ANY, "sima_response", sima_response,
            JSON_TYPE_END);
        // clang-format on
    }
    // clang-format off
    return cJSON_CreateObjectVa(
        // PendingNotification object
        JSON_TYPE_I64, "sequence_number", (int64_t)result.seqNumber,
        JSON_TYPE_STR, "iccid", result.iccid,
        JSON_TYPE_STR, "profile_management_operation", euicc_profilemanagementoperation2str(metadata->profileManagementOperation),
        JSON_TYPE_STR, "notification_address", normalize_notification_address(metadata->notificationAddress),
        JSON_TYPE_STR, "pending_notification", b64_PendingNotification,
        // ProfileInstallationResult parsing result
        JSON_TYPE_ANY, "installation_result", installation_result,
        JSON_TYPE_END);
    // clang-format on
}

inline cJSON *make_last_http_status_obj(const struct euicc_ctx *ctx) {
    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, "message", ctx->http.status.message,
        JSON_TYPE_STR, "reason_code", ctx->http.status.reasonCode,
        JSON_TYPE_STR, "subject_code", ctx->http.status.subjectCode,
        JSON_TYPE_STR, "subject_identifier", ctx->http.status.subjectIdentifier,
        JSON_TYPE_END);
    // clang-format on
}

inline cJSON *make_operator_id(const struct es10b_operator_id *op_id) {
    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, "plmn", op_id->plmn,
        JSON_TYPE_STR, "gid1", op_id->gid1,
        JSON_TYPE_STR, "gid2", op_id->gid2,
        JSON_TYPE_END);
    // clang-format on
}