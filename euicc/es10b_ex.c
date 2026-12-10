#include "es10b_ex.h"

#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "base64.h"
#include "derutil.h"
#include "hexutil.h"

static int unpack_der_node(struct euicc_derutil_node *node, const uint8_t *buffer, const uint32_t buffer_len,
                           uint32_t *offset) {
    if (*offset >= buffer_len || euicc_derutil_unpack_first(node, buffer + *offset, buffer_len - *offset) < 0
        || node->self.length == 0 || node->self.length > buffer_len - *offset)
        return -1;
    *offset += node->self.length;
    return 0;
}

static int parse_der_unsigned_integer(const struct euicc_derutil_node *node, const uint32_t maximum, uint32_t *value) {
    if (node->length == 0 || node->length > 5 || (node->value[0] & 0x80) != 0
        || (node->length > 1 && node->value[0] == 0 && (node->value[1] & 0x80) == 0))
        return -1;

    uint64_t parsed = 0;
    for (uint32_t i = 0; i < node->length; i++)
        parsed = (parsed << 8) | node->value[i];
    if (parsed > maximum)
        return -1;
    *value = (uint32_t)parsed;
    return 0;
}

static void pe_status_free_all(struct es10b_pe_status *status) {
    while (status != NULL) {
        struct es10b_pe_status *next = status->next;
        free(status->identification);
        free(status->additionalInformation);
        free(status->offset);
        free(status);
        status = next;
    }
}

void es10b_ex_sima_response_free_all(struct es10b_sima_response *response) {
    while (response != NULL) {
        struct es10b_sima_response *next = response->next;
        pe_status_free_all(response->peStatus);
        free(response->statusMessage);
        free(response);
        response = next;
    }
}

static int parse_pe_status(const struct euicc_derutil_node *node, struct es10b_pe_status **status_out) {
    struct es10b_pe_status *status = calloc(1, sizeof(*status));
    if (status == NULL)
        return -1;

    uint32_t offset = 0;
    struct euicc_derutil_node field;
    while (offset < node->length) {
        if (unpack_der_node(&field, node->value, node->length, &offset) < 0)
            goto error;

        uint32_t value = 0;
        uint32_t maximum;
        switch (field.tag) {
        case 0x80:
            maximum = UINT16_MAX;
            break;
        case 0x81:
            maximum = 0x7FFF;
            break;
        case 0x82:
            maximum = UINT8_MAX;
            break;
        case 0x83:
            maximum = 0x7FFFFFFF;
            break;
        default:
            continue;
        }
        if (parse_der_unsigned_integer(&field, maximum, &value) < 0)
            goto error;
        switch (field.tag) {
        case 0x80:
            status->status = value;
            break;
        case 0x81: {
            if (status->identification != NULL)
                goto error;
            status->identification = malloc(sizeof(*status->identification));
            if (status->identification == NULL)
                goto error;
            *status->identification = (uint16_t)value;
            break;
        }
        case 0x82: {
            if (status->additionalInformation != NULL)
                goto error;
            status->additionalInformation = malloc(sizeof(*status->additionalInformation));
            if (status->additionalInformation == NULL)
                goto error;
            *status->additionalInformation = (uint8_t)value;
            break;
        }
        case 0x83:
            if (status->offset != NULL)
                goto error;
            status->offset = malloc(sizeof(*status->offset));
            if (status->offset == NULL)
                goto error;
            *status->offset = value;
            break;
        default:
            break;
        }
    }
    *status_out = status;
    return 0;

error:
    pe_status_free_all(status);
    return -1;
}

static int parse_pe_status_list(const struct euicc_derutil_node *node, struct es10b_pe_status **status_out) {
    uint32_t offset = 0;
    struct es10b_pe_status *head = NULL;
    struct es10b_pe_status **tail = &head;
    while (offset < node->length) {
        struct euicc_derutil_node item;
        struct es10b_pe_status *status = NULL;
        if (unpack_der_node(&item, node->value, node->length, &offset) < 0 || item.tag != 0x30
            || parse_pe_status(&item, &status) < 0) {
            pe_status_free_all(head);
            return -1;
        }
        *tail = status;
        tail = &status->next;
    }
    *status_out = head;
    return 0;
}

static int parse_euicc_response(const struct euicc_derutil_node *node, struct es10b_sima_response **response_out) {
    struct es10b_sima_response *response = calloc(1, sizeof(*response));
    if (response == NULL)
        return -1;

    bool has_statuses = false;
    bool has_aborted = false;
    bool has_status_message = false;
    uint32_t offset = 0;
    struct euicc_derutil_node field;
    while (offset < node->length) {
        if (unpack_der_node(&field, node->value, node->length, &offset) < 0)
            goto error;
        switch (field.tag) {
        case 0xA0:
            if (has_statuses || parse_pe_status_list(&field, &response->peStatus) < 0)
                goto error;
            has_statuses = true;
            break;
        case 0x81:
            if (has_aborted || field.length != 0)
                goto error;
            response->profileInstallationAborted = true;
            has_aborted = true;
            break;
        case 0x82:
            if (has_status_message || field.length < 2 || field.length > 64
                || memchr(field.value, '\0', field.length) != NULL)
                goto error;
            response->statusMessage = malloc((size_t)field.length + 1);
            if (response->statusMessage == NULL)
                goto error;
            memcpy(response->statusMessage, field.value, field.length);
            response->statusMessage[field.length] = '\0';
            has_status_message = true;
            break;
        default:
            break;
        }
    }
    if (!has_statuses)
        goto error;
    *response_out = response;
    return 0;

error:
    es10b_ex_sima_response_free_all(response);
    return -1;
}

static int parse_sima_response_bytes(const uint8_t *simaResponse, const uint32_t simaResponseLength,
                                     struct es10b_sima_response **response) {
    if (response == NULL)
        return -1;
    *response = NULL;
    if (simaResponse == NULL || simaResponseLength == 0)
        return -1;

    uint32_t offset = 0;
    struct es10b_sima_response **tail = response;
    while (offset < simaResponseLength) {
        struct euicc_derutil_node node;
        struct es10b_sima_response *item = NULL;
        if (unpack_der_node(&node, simaResponse, simaResponseLength, &offset) < 0 || node.tag != 0x30
            || parse_euicc_response(&node, &item) < 0) {
            es10b_ex_sima_response_free_all(*response);
            *response = NULL;
            return -1;
        }
        *tail = item;
        tail = &item->next;
    }
    return *response != NULL ? 0 : -1;
}

int es10b_ex_sima_response_parse_bin(const uint8_t *sima_response, const size_t sima_response_length,
                                     struct es10b_sima_response **response) {
    if (response == NULL)
        return -1;
    *response = NULL;
    if (sima_response_length > UINT32_MAX)
        return -1;
    return parse_sima_response_bytes(sima_response, (uint32_t)sima_response_length, response);
}

int es10b_ex_sima_response_parse(const char *simaResponse, struct es10b_sima_response **response) {
    if (response == NULL)
        return -1;
    *response = NULL;
    if (simaResponse == NULL)
        return -1;

    const size_t hex_length = strlen(simaResponse);
    if (hex_length == 0 || (hex_length % 2) != 0 || hex_length > (size_t)INT_MAX * 2)
        return -1;

    const uint32_t sima_response_length = (uint32_t)(hex_length / 2);
    uint8_t *sima_response = malloc(sima_response_length);
    if (sima_response == NULL)
        return -1;

    int fret = -1;
    if (euicc_hexutil_hex2bin(sima_response, sima_response_length, simaResponse) == (int)sima_response_length)
        fret = parse_sima_response_bytes(sima_response, sima_response_length, response);
    free(sima_response);
    return fret;
}

static int parse_notification_metadata(const struct euicc_derutil_node *n_notificationMetadata,
                                       struct es10b_load_bound_profile_package_result *result,
                                       struct es10b_notification_metadata_list *metadata) {
    bool has_sequence_number = false;
    bool has_profile_management_operation = false;
    bool has_notification_address = false;
    struct euicc_derutil_node field;

    field.self.ptr = n_notificationMetadata->value;
    field.self.length = 0;
    while (euicc_derutil_unpack_next(&field, &field, n_notificationMetadata->value, n_notificationMetadata->length)
           == 0) {
        switch (field.tag) {
        case 0x80:
            if (field.length == 0)
                return -1;
            metadata->seqNumber = euicc_derutil_convert_bin2long(field.value, field.length);
            has_sequence_number = true;
            break;
        case 0x81:
            if (field.length < 2)
                return -1;
            switch (field.value[1]) {
            case ES10B_PROFILE_MANAGEMENT_OPERATION_INSTALL:
            case ES10B_PROFILE_MANAGEMENT_OPERATION_ENABLE:
            case ES10B_PROFILE_MANAGEMENT_OPERATION_DISABLE:
            case ES10B_PROFILE_MANAGEMENT_OPERATION_DELETE:
                metadata->profileManagementOperation = (enum es10b_profile_management_operation)field.value[1];
                break;
            default:
                metadata->profileManagementOperation = ES10B_PROFILE_MANAGEMENT_OPERATION_UNDEFINED;
                break;
            }
            has_profile_management_operation = true;
            break;
        case 0x0C:
            metadata->notificationAddress = malloc(field.length + 1);
            if (metadata->notificationAddress == NULL)
                return -1;
            memcpy(metadata->notificationAddress, field.value, field.length);
            metadata->notificationAddress[field.length] = '\0';
            has_notification_address = true;
            break;
        case 0x5A: {
            const uint32_t output_len = field.length * 2 + 1;
            metadata->iccid = malloc(output_len);
            if (metadata->iccid == NULL)
                return -1;
            const int ret = euicc_hexutil_bin2gsmbcd(metadata->iccid, output_len, field.value, field.length);
            if (ret < 0)
                return -1;
            break;
        }
        default:
            break;
        }
    }

    if (!has_sequence_number || !has_profile_management_operation || !has_notification_address) {
        return -1;
    }

    result->seqNumber = metadata->seqNumber;
    if (metadata->iccid == NULL)
        return 0;
    const size_t iccid_length = strlen(metadata->iccid);
    result->iccid = malloc(iccid_length + 1);
    if (!result->iccid)
        return -1;
    memcpy(result->iccid, metadata->iccid, iccid_length + 1);
    return 0;
}

static int parse_profile_success_result(const struct euicc_derutil_node *success_result,
                                        struct es10b_load_bound_profile_package_result *result,
                                        const uint8_t **sima_response_data_out, uint32_t *sima_response_length_out) {
    const uint8_t *aid_value = NULL;
    uint32_t aid_length = 0;
    const uint8_t *sima_response_value = NULL;
    uint32_t sima_response_length = 0;
    bool has_aid = false;
    bool has_sima_response = false;
    uint32_t offset = 0;
    struct euicc_derutil_node field;

    while (offset < success_result->length) {
        if (unpack_der_node(&field, success_result->value, success_result->length, &offset) < 0)
            return -1;
        if (field.tag == 0x4F) {
            if (has_aid || field.length < 5 || field.length > 16)
                return -1;
            aid_value = field.value;
            aid_length = field.length;
            has_aid = true;
        } else if (field.tag == 0x04 || field.tag == 0x81) {
            if (has_sima_response)
                return -1;
            sima_response_value = field.value;
            sima_response_length = field.length;
            has_sima_response = true;
        }
    }
    if (!has_aid || !has_sima_response)
        return -1;

    if (sima_response_length == 0)
        return -1;

    memcpy(result->aid, aid_value, aid_length);
    result->aid_len = aid_length;
    *sima_response_data_out = sima_response_value;
    *sima_response_length_out = sima_response_length;
    return 0;
}

static int parse_profile_installation_result(const struct euicc_derutil_node *n_ProfileInstallationResult,
                                             struct es10b_load_bound_profile_package_result *result,
                                             struct es10b_notification_metadata_list *metadata, bool *is_error_result,
                                             const uint8_t **sima_response_data, uint32_t *sima_response_length) {
    int fret = -1;
    struct euicc_derutil_node n_ProfileInstallationResultData, n_notificationMetadata;
    struct euicc_derutil_node n_finalResult, tmpnode;

    int unpack_result =
        euicc_derutil_unpack_find_tag(&n_ProfileInstallationResultData, 0xBF27, n_ProfileInstallationResult->value,
                                      n_ProfileInstallationResult->length);
    if (unpack_result < 0)
        return -1;

    unpack_result = euicc_derutil_unpack_find_tag(
        &n_notificationMetadata, 0xBF2F, n_ProfileInstallationResultData.value, n_ProfileInstallationResultData.length);
    if (unpack_result < 0)
        return -1;

    unpack_result = euicc_derutil_unpack_find_tag(&tmpnode, 0xA2, n_ProfileInstallationResultData.value,
                                                  n_ProfileInstallationResultData.length);
    if (unpack_result < 0)
        return -1;

    unpack_result = euicc_derutil_unpack_first(&n_finalResult, tmpnode.value, tmpnode.length);
    if (unpack_result < 0)
        return -1;

    unpack_result = parse_notification_metadata(&n_notificationMetadata, result, metadata);
    if (unpack_result < 0)
        return -1;

    switch (n_finalResult.tag) {
    case 0xA0: // SuccessResult
        fret = parse_profile_success_result(&n_finalResult, result, sima_response_data, sima_response_length);
        break;
    case 0xA1: { // ErrorResult
        bool has_bpp_command_id = false;
        bool has_error_reason = false;
        uint32_t offset = 0;

        while (offset < n_finalResult.length) {
            if (unpack_der_node(&tmpnode, n_finalResult.value, n_finalResult.length, &offset) < 0)
                return -1;

            long tmpint;
            switch (tmpnode.tag) {
            case 0x80:
                if (has_bpp_command_id || tmpnode.length == 0)
                    return -1;
                has_bpp_command_id = true;
                tmpint = euicc_derutil_convert_bin2long(tmpnode.value, tmpnode.length);
                switch (tmpint) {
                case ES10B_BPP_COMMAND_ID_INITIALISE_SECURE_CHANNEL:
                case ES10B_BPP_COMMAND_ID_CONFIGURE_ISDP:
                case ES10B_BPP_COMMAND_ID_STORE_METADATA:
                case ES10B_BPP_COMMAND_ID_STORE_METADATA2:
                case ES10B_BPP_COMMAND_ID_REPLACE_SESSION_KEYS:
                case ES10B_BPP_COMMAND_ID_LOAD_PROFILE_ELEMENTS:
                    result->bppCommandId = tmpint;
                    break;
                default:
                    result->bppCommandId = ES10B_BPP_COMMAND_ID_UNDEFINED;
                    break;
                }
                break;
            case 0x81:
                if (has_error_reason || tmpnode.length == 0)
                    return -1;
                has_error_reason = true;
                tmpint = euicc_derutil_convert_bin2long(tmpnode.value, tmpnode.length);
                switch (tmpint) {
                case ES10B_ERROR_REASON_INCORRECT_INPUT_VALUES:
                case ES10B_ERROR_REASON_INVALID_SIGNATURE:
                case ES10B_ERROR_REASON_INVALID_TRANSACTION_ID:
                case ES10B_ERROR_REASON_UNSUPPORTED_CRT_VALUES:
                case ES10B_ERROR_REASON_UNSUPPORTED_REMOTE_OPERATION_TYPE:
                case ES10B_ERROR_REASON_UNSUPPORTED_PROFILE_CLASS:
                case ES10B_ERROR_REASON_SCP03T_STRUCTURE_ERROR:
                case ES10B_ERROR_REASON_SCP03T_SECURITY_ERROR:
                case ES10B_ERROR_REASON_INSTALL_FAILED_DUE_TO_ICCID_ALREADY_EXISTS_ON_EUICC:
                case ES10B_ERROR_REASON_INSTALL_FAILED_DUE_TO_INSUFFICIENT_MEMORY_FOR_PROFILE:
                case ES10B_ERROR_REASON_INSTALL_FAILED_DUE_TO_INTERRUPTION:
                case ES10B_ERROR_REASON_INSTALL_FAILED_DUE_TO_PE_PROCESSING_ERROR:
                case ES10B_ERROR_REASON_INSTALL_FAILED_DUE_TO_DATA_MISMATCH:
                case ES10B_ERROR_REASON_TEST_PROFILE_INSTALL_FAILED_DUE_TO_INVALID_NAA_KEY:
                case ES10B_ERROR_REASON_PPR_NOT_ALLOWED:
                case ES10B_ERROR_REASON_INSTALL_FAILED_DUE_TO_UNKNOWN_ERROR:
                    result->errorReason = tmpint;
                    break;
                default:
                    result->errorReason = ES10B_ERROR_REASON_UNDEFINED;
                    break;
                }
                break;
            case 0x04:
            case 0x82:
                if (*sima_response_data != NULL || tmpnode.length == 0)
                    return -1;
                *sima_response_data = tmpnode.value;
                *sima_response_length = tmpnode.length;
                break;
            default:
                break;
            }
        }
        if (!has_bpp_command_id || !has_error_reason)
            return -1;
        *is_error_result = true;
        fret = 0;
        break;
    }
    default:
        break;
    }

    return fret;
}

static int parse_other_signed_notification(const struct euicc_derutil_node *n_OtherSignedNotification,
                                           struct es10b_load_bound_profile_package_result *result,
                                           struct es10b_notification_metadata_list *metadata) {
    struct euicc_derutil_node n_notificationMetadata;

    const int unpack_result = euicc_derutil_unpack_find_tag(
        &n_notificationMetadata, 0xBF2F, n_OtherSignedNotification->value, n_OtherSignedNotification->length);

    if (unpack_result < 0)
        return -1;

    return parse_notification_metadata(&n_notificationMetadata, result, metadata);
}

int es10b_ex_pending_notification_parse(char *b64_PendingNotification,
                                        struct es10b_load_bound_profile_package_result *result,
                                        struct es10b_notification_metadata_list *metadata) {
    int fret = -1;
    int response_length;
    int unpack_result;
    bool is_error_result = false;
    const uint8_t *sima_response_data = NULL;
    uint32_t sima_response_length = 0;
    struct euicc_derutil_node n_PendingNotification, tmpnode;

    if (!result || !metadata || !b64_PendingNotification) {
        return -1;
    }

    result->seqNumber = 0;
    result->iccid = NULL;
    memset(result->aid, 0, sizeof(result->aid));
    result->aid_len = 0;
    result->sima_response = NULL;
    result->sima_response_len = 0;
    result->bppCommandId = ES10B_BPP_COMMAND_ID_UNDEFINED;
    result->errorReason = ES10B_ERROR_REASON_UNDEFINED;
    metadata->seqNumber = 0;
    metadata->profileManagementOperation = ES10B_PROFILE_MANAGEMENT_OPERATION_NULL;
    metadata->notificationAddress = NULL;
    metadata->iccid = NULL;
    metadata->next = NULL;

    uint8_t *response = malloc(euicc_base64_decode_len(b64_PendingNotification));
    if (!response) {
        goto exit;
    }
    response_length = euicc_base64_decode(response, b64_PendingNotification);
    if (response_length < 0) {
        goto exit;
    }

    unpack_result = euicc_derutil_unpack_find_alias_tags(&n_PendingNotification, (uint16_t[]){0xBF37, 0x30}, 2,
                                                         response, response_length);
    if (unpack_result < 0) {
        unpack_result = euicc_derutil_unpack_find_tag(&tmpnode, 0xBF2B, response, response_length);
        if (unpack_result < 0)
            goto exit;
        unpack_result = euicc_derutil_unpack_find_tag(&tmpnode, 0xA0, tmpnode.value, tmpnode.length);
        if (unpack_result < 0)
            goto exit;
        unpack_result = euicc_derutil_unpack_find_alias_tags(&n_PendingNotification, (uint16_t[]){0xBF37, 0x30}, 2,
                                                             tmpnode.value, tmpnode.length);
        if (unpack_result < 0)
            goto exit;
    }

    switch (n_PendingNotification.tag) {
    case 0xBF37:
        fret = parse_profile_installation_result(&n_PendingNotification, result, metadata, &is_error_result,
                                                 &sima_response_data, &sima_response_length);
        break;
    case 0x30:
        fret = parse_other_signed_notification(&n_PendingNotification, result, metadata);
        break;
    default:
        break;
    }

exit:
    if (fret == 0 && sima_response_data != NULL) {
        memmove(response, sima_response_data, sima_response_length);
        result->sima_response = response;
        result->sima_response_len = sima_response_length;
        response = NULL;
    }
    free(response);
    if (fret < 0 && !is_error_result) {
        free(metadata->notificationAddress);
        metadata->notificationAddress = NULL;
        free(metadata->iccid);
        metadata->iccid = NULL;
        free(result->iccid);
        result->iccid = NULL;
        memset(result->aid, 0, sizeof(result->aid));
        result->aid_len = 0;
        free(result->sima_response);
        result->sima_response = NULL;
        result->sima_response_len = 0;
    }
    return fret;
}

__attribute__((nonnull(1, 2))) int es10b_ex_parse_smdp_signed2(const char *b64_smdpSigned2,
                                                               bool *is_confirmation_code_required,
                                                               uint8_t **transaction_id, size_t *transaction_id_len) {
    if ((transaction_id == NULL) != (transaction_id_len == NULL))
        return -1;

    *is_confirmation_code_required = false;
    if (transaction_id != NULL) {
        *transaction_id = NULL;
        *transaction_id_len = 0;
    }

    struct euicc_derutil_node n_smdpSigned2, n_transactionId, n_ccRequiredFlag;
    memset(&n_smdpSigned2, 0, sizeof(n_smdpSigned2));
    memset(&n_transactionId, 0, sizeof(n_transactionId));
    memset(&n_ccRequiredFlag, 0, sizeof(n_ccRequiredFlag));
    int fret = 0;
    uint8_t *smdpSigned2 = malloc((size_t)euicc_base64_decode_len(b64_smdpSigned2));
    if (smdpSigned2 == NULL) {
        fret = -1;
        goto exit;
    }
    const int smdpSigned2_len = euicc_base64_decode(smdpSigned2, b64_smdpSigned2);
    if (smdpSigned2_len < 0) {
        fret = -1;
        goto exit;
    }
    if (euicc_derutil_unpack_find_tag(&n_smdpSigned2, 0x30, smdpSigned2, (uint32_t)smdpSigned2_len) < 0) {
        fret = -1;
        goto exit;
    }
    if (euicc_derutil_unpack_find_tag(&n_transactionId, 0x80, n_smdpSigned2.value, n_smdpSigned2.length) < 0) {
        fret = -1;
        goto exit;
    }
    if (euicc_derutil_unpack_find_tag(&n_ccRequiredFlag, 0x01, n_smdpSigned2.value, n_smdpSigned2.length) < 0) {
        fret = -1;
        goto exit;
    }
    *is_confirmation_code_required =
        (bool)euicc_derutil_convert_bin2long(n_ccRequiredFlag.value, n_ccRequiredFlag.length);
    if (transaction_id != NULL) {
        *transaction_id = malloc(n_transactionId.length);
        if (*transaction_id == NULL) {
            fret = -1;
            goto exit;
        }
        memcpy(*transaction_id, n_transactionId.value, n_transactionId.length);
        *transaction_id_len = n_transactionId.length;
    }
exit:
    free(smdpSigned2);
    return fret;
}
