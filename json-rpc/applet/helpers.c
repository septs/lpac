#include "applet.h"

#include "euicc/base64.h"
#include "euicc/derutil.h"
#include "euicc/tostr.h"
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

inline char *normalize_notification_address(char *input) {
    // Remove leading whitespace
    while (isspace((unsigned char)*input))
        input++;
    // Remove trailing whitespace
    if (*input == '\0')
        return input;
    // Check if the string is not empty after leading whitespace removal
    char *end = input + strlen(input) - 1;
    while (end >= input && isspace((unsigned char)*end)) {
        *end = '\0';
        end--;
    }
    return input;
}

bool set_server_address(const rpc_ctx *ctx, const char *server_address) {
    const char *copied = strdup(server_address);
    if (copied == NULL)
        return false;
    if (ctx->euicc->http.server_address != NULL)
        free((char *)ctx->euicc->http.server_address);
    ctx->euicc->http.server_address = copied;
    return true;
}

inline cJSON *make_access_rule_list_obj(const struct es8p_metadata_access_rule *access_rule) {
    _cleanup_cjson_ cJSON *rules = cJSON_CreateArray();
    if (rules == NULL || access_rule == NULL)
        return cJSON_CreateArray();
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
    return cJSON_Duplicate(rules, true);
}

inline bool get_notification_sequence_number(const double reference, uint64_t *sequence_number) {
    // The IEEE-754 double-precision floating-point format has a 53-bit significand.
    // Notification sequence numbers increase by one per operation, so exceeding the
    // exact integer range would require at least 2^53 operations. Under current
    // project conditions, the on-chip flash will fail long before then.
    double sequence;
    const bool ok = isfinite(reference) &&             // exclude not is number and positive/negative infinity
                    reference > 0 &&                   // exclude negative numbers
                    modf(reference, &sequence) == 0.0; // exclude fractional
    if (ok)
        *sequence_number = (uint64_t)sequence;
    return ok;
}

inline bool is_confirmation_code_required(const char *b64_smdpSigned2) {
    struct euicc_derutil_node n_smdpSigned2, n_transactionId, n_ccRequiredFlag;
    memset(&n_smdpSigned2, 0, sizeof(n_smdpSigned2));
    memset(&n_transactionId, 0, sizeof(n_transactionId));
    memset(&n_ccRequiredFlag, 0, sizeof(n_ccRequiredFlag));
    _cleanup_free_ uint8_t *smdpSigned2 = malloc((size_t)euicc_base64_decode_len(b64_smdpSigned2));
    if (smdpSigned2 == NULL)
        return false;
    const int smdpSigned2_len = euicc_base64_decode(smdpSigned2, b64_smdpSigned2);
    if (smdpSigned2_len < 0)
        return false;
    if (euicc_derutil_unpack_find_tag(&n_smdpSigned2, 0x30, smdpSigned2, (uint32_t)smdpSigned2_len) < 0)
        return false;
    if (euicc_derutil_unpack_find_tag(&n_transactionId, 0x80, n_smdpSigned2.value, n_smdpSigned2.length) < 0)
        return false;
    if (euicc_derutil_unpack_find_tag(&n_ccRequiredFlag, 0x01, n_smdpSigned2.value, n_smdpSigned2.length) < 0)
        return false;
    return (bool)euicc_derutil_convert_bin2long(n_ccRequiredFlag.value, n_ccRequiredFlag.length);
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