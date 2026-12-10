#pragma once

#include <stdbool.h>

#include "es10b.h"

enum es10b_pe_status_code {
    ES10B_PE_STATUS_OK = 0,
    ES10B_PE_STATUS_PE_NOT_SUPPORTED = 1,
    ES10B_PE_STATUS_MEMORY_FAILURE = 2,
    ES10B_PE_STATUS_BAD_VALUES = 3,
    ES10B_PE_STATUS_NOT_ENOUGH_MEMORY = 4,
    ES10B_PE_STATUS_INVALID_REQUEST_FORMAT = 5,
    ES10B_PE_STATUS_INVALID_PARAMETER = 6,
    ES10B_PE_STATUS_RUNTIME_NOT_SUPPORTED = 7,
    ES10B_PE_STATUS_LIB_NOT_SUPPORTED = 8,
    ES10B_PE_STATUS_TEMPLATE_NOT_SUPPORTED = 9,
    ES10B_PE_STATUS_FEATURE_NOT_SUPPORTED = 10,
    ES10B_PE_STATUS_PIN_CODE_MISSING = 11,
    ES10B_PE_STATUS_UNSUPPORTED_PROFILE_VERSION = 31,
};

struct es10b_pe_status {
    uint32_t status;
    uint16_t *identification;
    uint8_t *additionalInformation;
    uint32_t *offset;
    struct es10b_pe_status *next;
};

struct es10b_sima_response {
    struct es10b_pe_status *peStatus;
    bool profileInstallationAborted;
    char *statusMessage;
    struct es10b_sima_response *next;
};

int es10b_ex_pending_notification_parse(char *b64_PendingNotification,
                                        struct es10b_load_bound_profile_package_result *result,
                                        struct es10b_notification_metadata_list *metadata);

int es10b_ex_sima_response_parse(const char *simaResponse, struct es10b_sima_response **response);
int es10b_ex_sima_response_parse_bin(const uint8_t *sima_response, size_t sima_response_length,
                                     struct es10b_sima_response **response);

void es10b_ex_sima_response_free_all(struct es10b_sima_response *response);

int es10b_ex_parse_smdp_signed2(const char *b64_smdpSigned2, bool *is_confirmation_code_required,
                                uint8_t **transaction_id, size_t *transaction_id_len);