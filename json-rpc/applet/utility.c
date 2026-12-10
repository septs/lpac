#include "applet.h"

#include "euicc/tostr.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
// https://stackoverflow.com/a/58244503
static char *strsep(char **stringp, const char *__delim) {
    char *rv = *stringp;
    if (!rv)
        return rv;
    *stringp += strcspn(*stringp, __delim);
    if (**stringp)
        *(*stringp)++ = '\0';
    else
        *stringp = 0;
    return rv;
}
#endif

RPC_SPEC(utility, parse_activation_code, {
    .summary = "Parse an eSIM activation code",
    .description =
        "Parse an eSIM activation code into its SM-DP+ address, matching ID, OID, and confirmation-code flag.",
    .tags = {"utility"},
    .params = {{.name = "activation_code",
                .ref = "string",
                .summary = "eSIM activation code",
                .description = "Activation code prefixed with 'LPA:1$' or '1$'.",
                .required = true}},
    .result = {.name = "parsed_activation_code",
               .summary = "Parsed activation-code fields",
               .description = "Parsed activation-code fields, including server address and matching ID.",
               .ref = "ParsedActivationCode"},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "The activation code MUST starts with 'LPA:1$' or '1$'"}},
})

RPC_METHOD(utility, parse_activation_code) {
    char *activation_code = cJSON_GetArgumentString(0);
    if (activation_code == NULL)
        return rpc_error(ERR_INVALID_FORMAT, "The activation code MUST starts with 'LPA:1$' or '1$'");
    if (strncasecmp(activation_code, "LPA:", 4) == 0)
        activation_code += 4; // skip uri schema
    // SGP.22 v2.2.2; Page 111
    // Section: 4.1 (Activation Code)
    const char *token, *server_address = NULL, *matching_id = NULL, *oid = NULL;
    bool confirmation_code_required = false;
    int index = 0;
    while ((token = strsep(&activation_code, "$")) != NULL) {
        if (index > 5)
            break;
        switch (index) {
        case 0: // Activation Code Format
            if (strcmp(token, "1") != 0)
                return rpc_error(ERR_INVALID_FORMAT, "The activation code MUST starts with 'LPA:1$' or '1$'");
            break;
        case 1: // SM-DP+ Address
            server_address = token;
            break;
        case 2: // AC_Token or Matching ID
            matching_id = token;
            break;
        case 3: // SM-DP+ OID
            oid = token;
            break;
        case 4: // Confirmation Code Required flag
            confirmation_code_required = strcmp(token, "1") == 0;
            break;
        default:
            break;
        }
        index++;
    }
    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, "server_address", server_address,
        JSON_TYPE_STR, "matching_id", matching_id,
        JSON_TYPE_STR, "oid", oid,
        JSON_TYPE_FLG, "confirmation_code_required", confirmation_code_required,
        JSON_TYPE_END);
    // clang-format on
}

RPC_SPEC(utility, parse_sima_response, {
    .summary = "Parse a SIMA response",
    .description = "Decode a hexadecimal SIMA response into profile-element statuses and installation outcome.",
    .tags = {"utility"},
    .params = {{.name = "simaResponse",
                .ref = "HexadecimalEncoded",
                .summary = "Hexadecimal SIMA response",
                .description = "SIMA response encoded as hexadecimal.",
                .required = true}},
    .result = {.name = "parsed_sima_response",
               .summary = "Parsed SIMA response records",
               .description = "Parsed SIMA records and profile-element statuses.",
               .ref = "EuiccResponse"},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "The 'simaResponse' is not a valid hexadecimal string"},
               {.code = ERR_PARSE_FAILED, .message = "Failed to parse SIMA response"}},
})

RPC_METHOD(utility, parse_sima_response) {
    uint8_t *sima_response_bin;
    uint32_t sima_response_len;
    if (cJSON_GetHexadecimalString(cJSON_GetArgument(0), &sima_response_bin, &sima_response_len) < 0)
        return rpc_error(ERR_INVALID_FORMAT, "The 'simaResponse' is not a valid hexadecimal string");
    _cleanup_es10b_sima_response_ struct es10b_sima_response *sima_response = NULL;
    if (es10b_ex_sima_response_parse_bin(sima_response_bin, sima_response_len, &sima_response) < 0)
        return rpc_error(ERR_PARSE_FAILED, "Failed to parse SIMA response");
    cJSON *records = cJSON_CreateArray();
    for (const struct es10b_sima_response *response = sima_response; response != NULL; response = response->next) {
        cJSON *statuses = cJSON_CreateArray();
        for (const struct es10b_pe_status *status = response->peStatus; status != NULL; status = status->next) {
            cJSON *identification = NULL;
            cJSON *additionalInformation = NULL;
            cJSON *offset = NULL;
            if (status->identification)
                identification = cJSON_CreateNumber(*status->identification);
            if (status->additionalInformation)
                additionalInformation = cJSON_CreateNumber(*status->additionalInformation);
            if (status->offset)
                offset = cJSON_CreateNumber(*status->offset);
            // clang-format off
            cJSON *status_obj = cJSON_CreateObjectVa(
                JSON_TYPE_I32, "status", status->status,
                JSON_TYPE_STR, "status_name", pe_status2str((enum es10b_pe_status_code)status->status),
                JSON_TYPE_ANY, "identification", identification,
                JSON_TYPE_ANY, "additional_information", additionalInformation,
                JSON_TYPE_ANY, "offset", offset,
                JSON_TYPE_END);
            // clang-format on
            cJSON_AddItemToArray(statuses, status_obj);
        }
        // clang-format off
        cJSON *response_obj = cJSON_CreateObjectVa(
            JSON_TYPE_ANY, "pe_status", statuses,
            JSON_TYPE_FLG, "profile_installation_aborted", response->profileInstallationAborted,
            JSON_TYPE_STR, "status_message", response->statusMessage,
            JSON_TYPE_END);
        // clang-format on
        cJSON_AddItemToArray(records, response_obj);
    }
    return records;
}

RPC_SPEC(utility, parse_atr, {
    .summary = "Parse a card ATR",
    .description = "Parse a card ATR and detect eUICC-related functions and Logical Subsystem (LSI) support.",
    .tags = {"utility"},
    .params = {{.name = "atr",
                .ref = "HexadecimalEncoded",
                .summary = "Hexadecimal card ATR",
                .description = "Card Answer-to-Reset (ATR) encoded as hexadecimal.",
                .required = true}},
    .result = {.name = "parsed_atr",
               .summary = "Parsed ATR capabilities",
               .description = "Detected eUICC-related functions and Logical Subsystem (LSI) support.",
               .ref = "AnswerToReset"},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "The 'atr' MUST be valid hexadecimal-encoded"},
               {.code = ERR_OUT_OF_RANGE, .message = "The 'atr' MUST be between 2 and 33 bytes"}},
})

RPC_METHOD(utility, parse_atr) {
    _cleanup_free_ uint8_t *atr = NULL;
    uint32_t atr_len;
    if (cJSON_GetHexadecimalString(cJSON_GetArgument(0), &atr, &atr_len) < 0)
        return rpc_error(ERR_INVALID_FORMAT, "The 'atr' MUST be valid hexadecimal-encoded");
    if (atr_len < 2 || atr_len > 33)
        return rpc_error(ERR_OUT_OF_RANGE, "The 'atr' MUST be between 2 and 33 bytes");
    bool has_euicc = false;
    bool has_mep = false;
    for (size_t index = 1, pn = 1; index < atr_len;) {
        const uint8_t interface_bytes = atr[index];
        for (uint16_t interface_byte = 0x10; interface_byte <= 0x80; interface_byte <<= 1) {
            if ((interface_bytes & interface_byte) == 0)
                continue;
            if (++index == atr_len)
                break;
            if (interface_byte == 0x20 && pn > 2 && (interface_bytes & 0x0F) == 15) {
                const uint8_t tb = atr[index];
                has_euicc |= (tb & 0x82) == 0x82;
                has_mep |= (tb & 0x81) == 0x81;
            }
            pn += interface_byte == 0x80;
        }
        if (index == atr_len || (interface_bytes & 0x80) == 0)
            break;
    }

    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_FLG, "euicc_related_functions", has_euicc,
        JSON_TYPE_FLG, "lsis", has_mep,
        JSON_TYPE_END);
    // clang-format on
}

RPC_SPEC(utility, is_valid_matching_id, {
    .summary = "Validate Matching ID format",
    .description = "The Matching ID to validate",
    .tags = {"utility"},
    .params = {{.name = "matching_id",
                .ref = "string",
                .summary = "The Matching ID to validate",
                .description = "The Matching ID format to validate",
                .required = true}},
    .result = {.name = "result",
               .summary = "Indicates if the Matching ID is valid",
               .description = "Check if the Matching ID format is valid",
               .ref = "boolean"},
})

RPC_METHOD(utility, is_valid_matching_id) {
    const char *matching_id = cJSON_GetArgumentString(0);
    const bool result = is_valid_matching_id(matching_id);
    return cJSON_CreateBool(result);
}

RPC_SPEC(utility, is_valid_imei, {
    .summary = "Validate IMEI format",
    .description = "The International Mobile Equipment Identity (IMEI) to validate.",
    .tags = {"utility"},
    .params = {{.name = "imei",
                .ref = "string",
                .summary = "The IMEI to validate",
                .description = "The IMEI format to validate",
                .required = true}},
    .result = {.name = "result",
               .summary = "Indicates if the IMEI is valid",
               .description = "Check if the IMEI format is valid",
               .ref = "boolean"},
})

RPC_METHOD(utility, is_valid_imei) {
    const char *imei = cJSON_GetArgumentString(0);
    const bool result = is_valid_imei(imei);
    return cJSON_CreateBool(result);
}