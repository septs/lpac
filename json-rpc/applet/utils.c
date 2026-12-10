#include "utils.h"

#include "ctype.h"
#include "euicc/base64.h"
#include "euicc/derutil.h"
#include "lpac/utils.h"
#include <stdlib.h>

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

inline cJSON *make_access_rule_list_obj(const struct es8p_metadata_access_rule *rules) {
    _cleanup_cjson_ cJSON *j_rules = cJSON_CreateArray();
    const struct es8p_metadata_access_rule *r_ptr = rules;
    if (!j_rules)
        return NULL;
    while (r_ptr) {
        cJSON *j_rule = cJSON_CreateObject();
        if (!j_rule)
            return NULL;
        cJSON_AddStringOrNullToObject(j_rule, "certificate_hash", r_ptr->certificateHash);
        cJSON_AddStringOrNullToObject(j_rule, "package_name", r_ptr->packageName);
        cJSON_AddItemToArray(j_rules, j_rule);
        r_ptr = r_ptr->next;
    }
    return cJSON_Duplicate(j_rules, true);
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