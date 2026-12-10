#include "applet.h"

#include "euicc/es10c.h"
#include "euicc/es10c_ex.h"
#include "euicc/tostr.h"
#include <stdbool.h>
#include <stdint.h>

RPC_SPEC(es10c, list_profile, {
    .summary = "List profiles installed on the eUICC",
    .description = "List installed eUICC profiles with their state, identity, ownership, and notification settings.",
    .tags = {"es10c"},
    .result = {.name = "profiles",
               .summary = "Installed eUICC profiles",
               .description = "Installed eUICC profiles and their available details.",
               .ref = "ProfileInfo[]"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to retrieve the profile list."}},
})

static cJSON *make_notification_config_info(const struct es10c_notification_configuration_info *configuration) {
    cJSON *events = cJSON_CreateArray();
    while (configuration != NULL) {
        // clang-format off
        cJSON *notification_event = cJSON_CreateObjectVa(
            JSON_TYPE_STR_ARR, "profile_management_operation", configuration->profileManagementOperation,
            JSON_TYPE_STR, "notification_address", configuration->notificationAddress,
            JSON_TYPE_END);
        // clang-format on
        cJSON_AddItemToArray(events, notification_event);
        configuration = configuration->next;
    }
    return events;
}

static cJSON *make_profile_info(struct es10c_profile_info_list *info) {
    cJSON *notification_config_info = make_notification_config_info(info->notificationConfigurationInfo);
    cJSON *profile_nickname = cJSON_CreateHexadecimalString(info->profileNickname, info->profileNicknameLen);
    cJSON *dp_oid = cJSON_CreateHexadecimalString(info->dpProprietaryData.dp_oid, info->dpProprietaryData.dp_oid_len);
    // clang-format off
    cJSON *dp_proprietary_data = cJSON_CreateObjectVa(
        JSON_TYPE_STR, "dp_oid", dp_oid,
        JSON_TYPE_END);
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, "iccid", info->iccid,
        JSON_TYPE_STR, "isdp_aid", info->isdpAid,
        JSON_TYPE_STR_REF, "profile_state", euicc_profilestate2str(info->profileState),
        JSON_TYPE_ANY, "profile_nickname", profile_nickname,
        JSON_TYPE_STR, "service_provider_name", info->serviceProviderName,
        JSON_TYPE_STR, "profile_name", info->profileName,
        JSON_TYPE_STR_REF, "icon_type", euicc_icontype2str(info->iconType),
        JSON_TYPE_STR, "icon", info->icon,
        JSON_TYPE_STR_REF, "profile_class", euicc_profileclass2str(info->profileClass),
        JSON_TYPE_ANY, "notification_configuration_info", notification_config_info,
        JSON_TYPE_ANY, "profile_owner", make_operator_id(&info->profileOwner),
        JSON_TYPE_ANY, "dp_proprietary_data", dp_proprietary_data,
        JSON_TYPE_STR_ARR, "ppr_ids", info->profilePolicyRules,
        JSON_TYPE_END);
    // clang-format on
}

RPC_METHOD(es10c, list_profile) {
    _cleanup_es10c_profile_info_list_ struct es10c_profile_info_list *profile_info_list = NULL;
    if (es10c_get_profiles_info(ctx->euicc, &profile_info_list) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve the profile list.");
    cJSON *profiles = cJSON_CreateArray();
    while (profile_info_list != NULL) {
        struct es10c_profile_info_list *profile_info = profile_info_list;
        profile_info_list = profile_info->next;
        profile_info->next = NULL;
        cJSON_AddItemToArray(profiles, make_profile_info(profile_info));
        es10c_profile_info_list_free_all(profile_info);
    }
    return profiles;
}

RPC_SPEC(es10c, enable_profile, {
    .summary = "Enable an eUICC profile",
    .description = "Enable the profile identified by ICCID or ISD-P AID; optionally request a modem refresh.",
    .tags = {"es10c"},
    .params = {{.name = "identity",
                .ref = "string",
                .summary = "Profile ICCID or ISD-P AID",
                .description = "ICCID or ISD-P AID of the profile to enable.",
                .required = true},
               {.name = "refresh_flag",
                .ref = "boolean",
                .summary = "Request modem refresh",
                .description = "Whether to request a modem REFRESH."}},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "Invalid ICCID or ISD-P AID"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to enable the profile."}},
})

RPC_METHOD(es10c, enable_profile) {
    const char *identity = cJSON_GetArgumentString(0);
    const bool refresh = cJSON_GetArgumentBool(1);
    if (identity == NULL)
        return rpc_error(ERR_INVALID_FORMAT, "Invalid ICCID or ISD-P AID");
    if (es10c_enable_profile(ctx->euicc, identity, refresh) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to enable the profile.");
    return NULL;
}

RPC_SPEC(es10c, disable_profile, {
    .summary = "Disable an eUICC profile",
    .description = "Disable the profile identified by ICCID or ISD-P AID; optionally request a modem refresh.",
    .tags = {"es10c"},
    .params = {{.name = "identity",
                .ref = "string",
                .summary = "Profile ICCID or ISD-P AID",
                .description = "ICCID or ISD-P AID of the profile to disable.",
                .required = true},
               {.name = "refresh_flag",
                .ref = "boolean",
                .summary = "Request modem refresh",
                .description = "Whether to request a modem REFRESH."}},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "Invalid ICCID or ISD-P AID"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to disable the profile."}},
})

RPC_METHOD(es10c, disable_profile) {
    const char *identity = cJSON_GetArgumentString(0);
    const bool refresh = cJSON_GetArgumentBool(1);
    if (identity == NULL)
        return rpc_error(ERR_INVALID_FORMAT, "Invalid ICCID or ISD-P AID");
    if (es10c_disable_profile(ctx->euicc, identity, refresh) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to disable the profile.");
    return NULL;
}

RPC_SPEC(es10c, delete_profile, {
    .summary = "Delete an eUICC profile",
    .description = "Delete the eUICC profile identified by ICCID or ISD-P AID.",
    .tags = {"es10c"},
    .params = {{.name = "iccid/isdp_aid",
                .ref = "string",
                .summary = "Profile ICCID or ISD-P AID",
                .description = "ICCID or ISD-P AID of the profile to delete.",
                .required = true}},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "Invalid ICCID or ISD-P AID"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to delete the profile."}},
})

RPC_METHOD(es10c, delete_profile) {
    const char *identity = cJSON_GetArgumentString(0);
    if (identity == NULL)
        return rpc_error(ERR_INVALID_FORMAT, "Invalid ICCID or ISD-P AID");
    if (es10c_delete_profile(ctx->euicc, identity) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to delete the profile.");
    return NULL;
}

RPC_SPEC(es10c, euicc_memory_reset, {
    .summary = "Reset eUICC memory",
    .description = "Reset eUICC memory and remove stored profile data.",
    .tags = {"es10c"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to reset eUICC memory."}},
})

RPC_METHOD(es10c, euicc_memory_reset) {
    if (es10c_euicc_memory_reset(ctx->euicc) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to reset eUICC memory.");
    return NULL;
}

RPC_SPEC(es10c, get_eid, {
    .summary = "Retrieve the eUICC identifier",
    .description = "Return the eUICC's unique identifier (EID).",
    .tags = {"es10c"},
    .result = {.name = "eid",
               .summary = "eUICC identifier",
               .description = "Unique eUICC identifier (EID).",
               .ref = "string"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to retrieve the EID."}},
})

RPC_METHOD(es10c, get_eid) {
    _cleanup_free_ char *eid = NULL;
    if (es10c_get_eid(ctx->euicc, &eid) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve the EID.");
    return cJSON_CreateString(eid);
}

RPC_SPEC(es10c, set_nickname, {
    .summary = "Set an eUICC profile nickname",
    .description = "Set a UTF-8 nickname for the profile identified by ICCID.",
    .tags = {"es10c"},
    .params = {{.name = "iccid", .ref = "string", .summary = "Profile ICCID", .required = true},
               {.name = "nickname",
                .ref = "HexadecimalEncoded",
                .summary = "New profile nickname",
                .description = "The nickname **MUST** be hexadecimal-encoded UTF-8 string of no more than 64 bytes.",
                .required = true}},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "The 'iccid' MUST be a valid ICCID."},
               {.code = ERR_INVALID_VALUE,
                .message = "The 'nickname' MUST be a hexadecimal-encoded UTF-8 string of no more than 64 bytes."},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to set the profile nickname."}},
})

RPC_METHOD(es10c, set_nickname) {
    const char *iccid = cJSON_GetArgumentString(0);
    _cleanup_free_ uint8_t *nickname = NULL;
    uint32_t nickname_len = 0;
    if (iccid == NULL)
        return rpc_error(ERR_INVALID_FORMAT, "The 'iccid' MUST be a valid ICCID.");
    if (cJSON_GetHexadecimalString(cJSON_GetArgument(1), &nickname, &nickname_len) < 0)
        return rpc_error(ERR_INVALID_VALUE,
                         "The 'nickname' MUST be a hexadecimal-encoded UTF-8 string of no more than 64 bytes.");
    if (es10c_set_nickname_with_bytes(ctx->euicc, iccid, nickname, nickname_len) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to set the profile nickname.");
    return NULL;
}

RPC_SPEC(es10c_ex, get_euiccinfo2, {
    .summary = "Retrieve eUICC information",
    .description =
        "Return 'EuiccInfo2' data with the eUICC's versions, capabilities, resources, and certification details.",
    .tags = {"es10c"},
    .result = {.name = "euicc_info",
               .summary = "eUICC information",
               .description = "Information fields returned by the eUICC in its 'EuiccInfo2' response.",
               .ref = "EuiccInfo2"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to get the EuiccInfo2."}},
})

RPC_METHOD(es10c_ex, get_euiccinfo2) {
    _cleanup_(es10c_ex_euiccinfo2_free) struct es10c_ex_euiccinfo2 info = {0};
    if (es10c_ex_get_euiccinfo2(ctx->euicc, &info) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to get the EuiccInfo2.");
    // clang-format off
    cJSON *ext_card_resource = cJSON_CreateObjectVa(
        JSON_TYPE_I32, "installed_application", info.extCardResource.installedApplication,
        JSON_TYPE_I32, "free_nvram", info.extCardResource.freeNonVolatileMemory,
        JSON_TYPE_I32, "free_ram", info.extCardResource.freeVolatileMemory,
        JSON_TYPE_END);
    cJSON *certification_data_object = cJSON_CreateObjectVa(
        JSON_TYPE_STR, "platform_label", info.certificationDataObject.platformLabel,
        JSON_TYPE_STR, "discovery_base_url", info.certificationDataObject.discoveryBaseURL,
        JSON_TYPE_END);
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, "profile_version", info.profileVersion,
        JSON_TYPE_STR, "sgp22_version", info.svn,
        JSON_TYPE_STR, "euicc_firmware_version", info.euiccFirmwareVer,
        JSON_TYPE_ANY, "ext_card_resource", ext_card_resource,
        JSON_TYPE_STR_ARR, "uicc_capability", info.uiccCapability,
        JSON_TYPE_STR, "ts102241_version", info.ts102241Version,
        JSON_TYPE_STR, "global_platform_version", info.globalplatformVersion,
        JSON_TYPE_STR_ARR, "rsp_capability", info.rspCapability,
        JSON_TYPE_STR_ARR, "euicc_ci_pk_id_list_for_verification", info.euiccCiPKIdListForVerification,
        JSON_TYPE_STR_ARR, "euicc_ci_pk_id_list_for_signing", info.euiccCiPKIdListForSigning,
        JSON_TYPE_STR, "euicc_category", info.euiccCategory,
        JSON_TYPE_STR_ARR, "forbidden_profile_policy_rules", info.forbiddenProfilePolicyRules,
        JSON_TYPE_STR, "protected_profile_version", info.ppVersion,
        JSON_TYPE_STR, "sas_accreditation_number", info.sasAcreditationNumber,
        JSON_TYPE_ANY, "certification_data_object", certification_data_object,
        JSON_TYPE_END);
    // clang-format on
}
