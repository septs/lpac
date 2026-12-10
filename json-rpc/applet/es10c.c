#include "euicc/es10c.h"

#include "../rpc_core.h"
#include "../rpc_schema.h"
#include "cjson_ex.h"
#include "euicc/es10c_ex.h"
#include "euicc/tostr.h"
#include "lpac/utils.h"

RPC_SPEC(es10c, list_profile) = {
    .description = "List the profiles installed on the eUICC and their details.",
    .tags = {"es10c", "browse"},
    .result = "ProfileList",
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to retrieve the profile list."}},
};

RPC_METHOD(es10c, list_profile) {
    _cleanup_es10c_profile_info_list_ struct es10c_profile_info_list *profiles = NULL;
    if (es10c_get_profiles_info(ctx->euicc, &profiles) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve the profile list.");
    cJSON *profile_list = cJSON_CreateArray();
    const struct es10c_profile_info_list *r_ptr = profiles;
    while (r_ptr) {
        cJSON *profile = cJSON_CreateObject();
        cJSON_AddStringOrNullToObject(profile, "iccid", r_ptr->iccid);
        cJSON_AddStringOrNullToObject(profile, "isdp_aid", r_ptr->isdpAid);
        cJSON_AddStringOrNullToObject(profile, "profile_state", euicc_profilestate2str(r_ptr->profileState));
        cJSON_AddStringOrNullToObject(profile, "profile_nickname", r_ptr->profileNickname);
        cJSON_AddStringOrNullToObject(profile, "service_provider_name", r_ptr->serviceProviderName);
        cJSON_AddStringOrNullToObject(profile, "profile_name", r_ptr->profileName);
        cJSON_AddStringOrNullToObject(profile, "icon_type", euicc_icontype2str(r_ptr->iconType));
        cJSON_AddStringOrNullToObject(profile, "icon", r_ptr->icon);
        cJSON_AddStringOrNullToObject(profile, "profile_class", euicc_profileclass2str(r_ptr->profileClass));
        cJSON_AddItemToArray(profile_list, profile);
        r_ptr = r_ptr->next;
    }
    return profile_list;
}

RPC_SPEC(es10c, enable_profile) = {
    .description = "Enable the specified eUICC profile and apply the requested refresh behavior.",
    .tags = {"es10c", "edit"},
    .params = {{.name = "iccid/isdp_aid", .type = "string", .required = true},
               {.name = "refresh_flag", .type = "RefreshFlag"}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Invalid ICCID or ISD-P AID"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to enable the profile."}},
};

RPC_METHOD(es10c, enable_profile) {
    const char *identity = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    const bool refresh = cJSON_IsTrue(cJSON_GetArrayItem(arguments, 1));
    if (identity == NULL)
        return rpc_error(ERR_INVALID_ARGUMENT, "Invalid ICCID or ISD-P AID");
    if (es10c_enable_profile(ctx->euicc, identity, refresh) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to enable the profile.");
    return NULL;
}

RPC_SPEC(es10c, disable_profile) = {
    .description = "Disable the specified eUICC profile and apply the requested refresh behavior.",
    .tags = {"es10c", "edit"},
    .params = {{.name = "iccid/isdp_aid", .type = "string", .required = true},
               {.name = "refresh_flag", .type = "RefreshFlag"}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Invalid ICCID or ISD-P AID"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to disable the profile."}},
};

RPC_METHOD(es10c, disable_profile) {
    const char *identity = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    const bool refresh = cJSON_IsTrue(cJSON_GetArrayItem(arguments, 1));
    if (identity == NULL)
        return rpc_error(ERR_INVALID_ARGUMENT, "Invalid ICCID or ISD-P AID");
    if (es10c_disable_profile(ctx->euicc, identity, refresh) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to disable the profile.");
    return NULL;
}

RPC_SPEC(es10c, delete_profile) = {
    .description = "Delete the specified profile from the eUICC.",
    .tags = {"es10c", "delete"},
    .params = {{.name = "iccid/isdp_aid", .type = "string", .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Invalid ICCID or ISD-P AID"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to delete the profile."}},
};

RPC_METHOD(es10c, delete_profile) {
    const char *identity = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    if (identity == NULL)
        return rpc_error(ERR_INVALID_ARGUMENT, "Invalid ICCID or ISD-P AID");
    if (es10c_delete_profile(ctx->euicc, identity) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to delete the profile.");
    return NULL;
}

RPC_SPEC(es10c, euicc_memory_reset) = {
    .description = "Reset the eUICC's memory.",
    .tags = {"es10c", "delete"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to reset eUICC memory."}},
};

RPC_METHOD(es10c, euicc_memory_reset) {
    if (es10c_euicc_memory_reset(ctx->euicc) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to reset eUICC memory.");
    return NULL;
};

RPC_SPEC(es10c, get_eid) = {
    .description = "Return the eUICC's unique identifier (EID).",
    .tags = {"es10c", "read"},
    .result = "EID",
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to retrieve the EID."}},
};

RPC_METHOD(es10c, get_eid) {
    _cleanup_free_ char *eid = NULL;
    if (es10c_get_eid(ctx->euicc, &eid) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve the EID.");
    return cJSON_CreateString(eid);
};

RPC_SPEC(es10c, set_nickname) = {
    .description = "Set the nickname of the profile identified by ICCID.",
    .tags = {"es10c", "edit"},
    .params = {{.name = "iccid", .type = "string", .required = true},
               {.name = "nickname", .type = "string", .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Invalid ICCID"},
               {.code = ERR_INVALID_ARGUMENT, .message = "Invalid Nickname"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to set the profile nickname."}},
};

RPC_METHOD(es10c, set_nickname) {
    const char *iccid = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    const char *nickname = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 1));
    if (iccid == NULL)
        return rpc_error(ERR_INVALID_ARGUMENT, "Invalid ICCID");
    if (nickname == NULL)
        return rpc_error(ERR_INVALID_ARGUMENT, "Invalid Nickname");
    if (es10c_set_nickname(ctx->euicc, iccid, nickname) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to set the profile nickname.");
    return NULL;
}

RPC_SPEC(es10c_ex, get_euiccinfo2) = {
    .description = "Retrieve the EuiccInfo2.",
    .tags = {"es10c", "read"},
    .result = "EuiccInfo2",
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to get the EuiccInfo2."}},
};

RPC_METHOD(es10c_ex, get_euiccinfo2) {
    struct es10c_ex_euiccinfo2 info = {0};
    if (es10c_ex_get_euiccinfo2(ctx->euicc, &info) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to get the EuiccInfo2.");
    cJSON *report = cJSON_CreateObject();
    cJSON_AddStringOrNullToObject(report, "profile_version", info.profileVersion);
    cJSON_AddStringOrNullToObject(report, "svn", info.svn);
    cJSON_AddStringOrNullToObject(report, "euicc_firmware_version", info.euiccFirmwareVer);
    {
        cJSON *card_resource = cJSON_CreateObject();
        cJSON_AddNumberToObject(card_resource, "installed_application", info.extCardResource.installedApplication);
        cJSON_AddNumberToObject(card_resource, "free_nvram", info.extCardResource.freeNonVolatileMemory);
        cJSON_AddNumberToObject(card_resource, "free_ram", info.extCardResource.freeVolatileMemory);
        cJSON_AddItemToObject(report, "ext_card_resource", card_resource);
    }
    cJSON_AddItemToObject(report, "uicc_capability", cJSON_ToStringArray(info.uiccCapability));
    cJSON_AddStringOrNullToObject(report, "ts102241_version", info.ts102241Version);
    cJSON_AddStringOrNullToObject(report, "global_platform_version", info.globalplatformVersion);
    cJSON_AddItemToObject(report, "rsp_capability", cJSON_ToStringArray(info.rspCapability));
    cJSON_AddItemToObject(report, "euicc_ci_public_key_id_list_for_verification",
                          cJSON_ToStringArray((const char **)info.euiccCiPKIdListForVerification));
    cJSON_AddItemToObject(report, "euicc_ci_public_key_id_list_for_signing",
                          cJSON_ToStringArray((const char **)info.euiccCiPKIdListForSigning));
    cJSON_AddStringOrNullToObject(report, "euicc_category", info.euiccCategory);
    cJSON_AddItemToObject(report, "forbidden_profile_policy_rules",
                          cJSON_ToStringArray(info.forbiddenProfilePolicyRules));
    cJSON_AddStringOrNullToObject(report, "protected_profile_version", info.ppVersion);
    cJSON_AddStringOrNullToObject(report, "sas_accreditation_number", info.sasAcreditationNumber);
    {
        cJSON *data_object = cJSON_CreateObject();
        cJSON_AddStringOrNullToObject(data_object, "platform_label", info.certificationDataObject.platformLabel);
        cJSON_AddStringOrNullToObject(data_object, "discovery_base_url", info.certificationDataObject.discoveryBaseURL);
        cJSON_AddItemToObject(report, "certification_data_object", data_object);
    }
    return report;
}
