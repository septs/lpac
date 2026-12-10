#include "euicc/es9p.h"

#include "../rpc_core.h"
#include "../rpc_schema.h"
#include "cjson_ex.h"
#include "euicc/es8p.h"
#include "euicc/tostr.h"
#include "lpac/utils.h"
#include "utils.h"

RPC_SPEC(es9p, initiate_authentication) = {
    .description = "Initiate the eSIM remote provisioning authentication sequence with the SM-DP+ server.",
    .tags = {"es9p", "edit"},
    .params = {{.name = "address", .type = "ServerAddress", .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Invalid SM-DP+ server address"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to initialize authentication"}},
};

RPC_METHOD(es9p, initiate_authentication) {
    const char *address = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    if (address == NULL)
        return rpc_error(ERR_INVALID_ARGUMENT, "Invalid SM-DP+ server address");
    ctx->euicc->http.server_address = address;
    if (es9p_initiate_authentication(ctx->euicc) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to initialize authentication");
    return NULL;
}

RPC_SPEC(es9p, authenticate_client) = {
    .description = "Authenticate the eUICC with the SM-DP+ server and return the profile metadata.",
    .tags = {"es9p", "read"},
    .result = "ProfileMetadata",
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to authenticate client"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to parse profile metadata"}},
};

RPC_METHOD(es9p, authenticate_client) {
    if (es9p_authenticate_client(ctx->euicc) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to authenticate client");
    const struct es10b_prepare_download_param *param = ctx->euicc->http._internal.prepare_download_param;
    if (param->b64_profileMetadata == NULL)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to authenticate client");
    _cleanup_(es8p_metadata_free) struct es8p_metadata *profile_metadata = NULL;
    if (es8p_metadata_parse(&profile_metadata, param->b64_profileMetadata) != 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to parse profile metadata");
    cJSON *metadata = cJSON_CreateObject();
    if (metadata == NULL)
        return NULL;
    cJSON_AddStringOrNullToObject(metadata, "iccid", profile_metadata->iccid);
    cJSON_AddStringOrNullToObject(metadata, "service_provider_name", profile_metadata->serviceProviderName);
    cJSON_AddStringOrNullToObject(metadata, "profile_name", profile_metadata->profileName);
    cJSON_AddStringOrNullToObject(metadata, "icon_type", euicc_icontype2str(profile_metadata->iconType));
    cJSON_AddStringOrNullToObject(metadata, "icon", profile_metadata->icon);
    cJSON_AddStringOrNullToObject(metadata, "profile_class", euicc_profileclass2str(profile_metadata->profileClass));
    cJSON_AddBoolToObject(metadata, "confirmation_code_required",
                          is_confirmation_code_required(param->b64_smdpSigned2));
    cJSON_AddItemToObject(metadata, "access_rules", make_access_rule_list_obj(profile_metadata->accessRules));
    return metadata;
}

RPC_SPEC(es9p, get_bound_profile_package) = {
    .description = "Download the bound profile package from the SM-DP+ server.",
    .tags = {"es9p", "read"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to download bound profile package"}},
};

RPC_METHOD(es9p, get_bound_profile_package) {
    if (es9p_get_bound_profile_package(ctx->euicc) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to download bound profile package");
    return NULL;
}

RPC_SPEC(es9p, handle_notification) = {
    .description = "Forward the pending notification to the SM-DP+ server for processing.",
    .tags = {"es9p", "edit"},
    .params = {{.name = "pending_notification", .type = "PendingNotification", .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Invalid `pending_notification`"},
               {.code = ERR_INVALID_ARGUMENT, .message = "Invalid `pending_notification.notification_address`"},
               {.code = ERR_INVALID_ARGUMENT, .message = "Invalid `pending_notification.pending_notification`"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to handle notification"}},
};

RPC_METHOD(es9p, handle_notification) {
    const cJSON *pending_notification = cJSON_GetArrayItem(arguments, 0);
    if (!cJSON_IsObject(pending_notification))
        return rpc_error(ERR_INVALID_ARGUMENT, "Invalid pending_notification");
    const char *server_address =
        cJSON_GetStringValue(cJSON_GetObjectItem(pending_notification, "notification_address"));
    const char *b64_PendingNotification =
        cJSON_GetStringValue(cJSON_GetObjectItem(pending_notification, "pending_notification"));
    if (server_address == NULL)
        return rpc_error(ERR_INVALID_ARGUMENT, "Invalid pending_notification.notification_address");
    if (b64_PendingNotification == NULL)
        return rpc_error(ERR_INVALID_ARGUMENT, "Invalid pending_notification.pending_notification");
    ctx->euicc->http.server_address = server_address;
    if (es9p_handle_notification(ctx->euicc, b64_PendingNotification) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to handle notification");
    return NULL;
}

RPC_SPEC(es9p, cancel_session) = {
    .description = "Cancel the current remote provisioning session with the SM-DP+ server.",
    .tags = {"es9p", "delete"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to cancel session"}},
};

RPC_METHOD(es9p, cancel_session) {
    if (es9p_cancel_session(ctx->euicc) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to cancel session");
    return NULL;
}

RPC_SPEC(es11, authenticate_client) = {
    .description = "Authenticate the client and return the discovered SM-DP+ addresses.",
    .tags = {"es11", "browse"},
    .result = "DiscoveredAddresses",
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to discover eSIM profiles."}},
};

RPC_METHOD(es11, authenticate_client) {
    _cleanup_es11_smdp_list_ char **addresses = NULL;
    if (es11_authenticate_client(ctx->euicc, &addresses) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to discover eSIM profiles.");
    return cJSON_ToStringArray((const char **)addresses);
}
