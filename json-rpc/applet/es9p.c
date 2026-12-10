#include "applet.h"

#include "euicc/es9p.h"
#include "euicc/tostr.h"

static cJSON *rpc_rsp_error(const rpc_ctx *ctx, const char *message) {
    const cJSON *data = make_last_http_status_obj(ctx->euicc);
    return rpc_error_with_data(ERR_RSP_EXEC_FAILED, message, data);
}

RPC_SPEC(es9p, initiate_authentication, {
    .summary = "Start remote provisioning authentication",
    .description = "Start remote-provisioning authentication with the specified SM-DP+ or SM-DS server.",
    .tags = {"es9p", "download", "discovery"},
    .params = {{.name = "server_address",
                .ref = "string",
                .summary = "SM-DP+ or SM-DS server address",
                .description = "Destination SM-DP+ server address for authentication.",
                .required = true}},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "The 'server_address' member MUST NOT be null or empty"},
               {.code = ERR_INTERNAL_ERROR, .message = "Unable to retain the SM-DP+ or SM-DS server address"},
               {.code = ERR_RSP_EXEC_FAILED, .message = "Failed to initialize authentication"}},
});

RPC_METHOD(es9p, initiate_authentication) {
    const char *server_address = cJSON_GetArgumentString(0);
    if (server_address == NULL || *server_address == '\0')
        return rpc_error(ERR_INVALID_FORMAT, "The 'server_address' member MUST NOT be null or empty");
    if (euicc_set_http_server_address(ctx->euicc, server_address) < 0)
        return rpc_error(ERR_INTERNAL_ERROR, "Unable to retain the SM-DP+ or SM-DS server address");
    if (es9p_initiate_authentication(ctx->euicc) < 0)
        return rpc_rsp_error(ctx, "Failed to initialize authentication");
    return NULL;
}

RPC_SPEC(es9p, authenticate_client, {
    .summary = "Authenticate the eUICC with the SM-DP+",
    .description = "Authenticate the eUICC with the SM-DP+ and return the offered profile's metadata.",
    .tags = {"es9p", "download", "discovery"},
    .result = {.name = "profile_metadata",
               .summary = "Offered profile metadata",
               .description = "Metadata describing the profile offered by the SM-DP+ server.",
               .ref = "ProfileMetadata"},
    .errors = {{.code = ERR_RSP_EXEC_FAILED, .message = "Failed to authenticate client"},
               {.code = ERR_INVALID_STATE, .message = "Profile metadata is unavailable"},
               {.code = ERR_PARSE_FAILED, .message = "Failed to parse SM-DP+ signed2"},
               {.code = ERR_PARSE_FAILED, .message = "Failed to parse profile metadata"}},
});

RPC_METHOD(es9p, authenticate_client) {
    if (es9p_authenticate_client(ctx->euicc) < 0)
        return rpc_rsp_error(ctx, "Failed to authenticate client");
    const struct es10b_prepare_download_param *param = ctx->euicc->http._internal.prepare_download_param;
    if (param == NULL || param->b64_profileMetadata == NULL)
        return rpc_error(ERR_INVALID_STATE, "Profile metadata is unavailable");
    _cleanup_(es8p_metadata_free) struct es8p_metadata *profile_metadata = NULL;
    bool cc_required = false;
    if (es10b_ex_parse_smdp_signed2(param->b64_smdpSigned2, &cc_required, NULL, NULL) < 0)
        return rpc_error(ERR_PARSE_FAILED, "Failed to parse SM-DP+ signed2");
    if (es8p_metadata_parse(&profile_metadata, param->b64_profileMetadata) != 0)
        return rpc_error(ERR_PARSE_FAILED, "Failed to parse profile metadata");
    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, "iccid", profile_metadata->iccid,
        JSON_TYPE_STR, "service_provider_name", profile_metadata->serviceProviderName,
        JSON_TYPE_STR, "profile_name", profile_metadata->profileName,
        JSON_TYPE_STR, "icon_type", euicc_icontype2str(profile_metadata->iconType),
        JSON_TYPE_STR, "icon", profile_metadata->icon,
        JSON_TYPE_STR, "profile_class", euicc_profileclass2str(profile_metadata->profileClass),
        JSON_TYPE_FLG, "confirmation_code_required", cc_required,
        JSON_TYPE_ANY, "access_rules", make_access_rule_list_obj(profile_metadata->accessRules),
        JSON_TYPE_END);
    // clang-format on
}

RPC_SPEC(es9p, get_bound_profile_package, {
    .summary = "Download a bound profile package",
    .description = "Retrieve the bound profile package from the SM-DP+ for installation on the eUICC.",
    .tags = {"es9p", "download"},
    .errors = {{.code = ERR_RSP_EXEC_FAILED, .message = "Failed to download bound profile package"}},
});

RPC_METHOD(es9p, get_bound_profile_package) {
    if (es9p_get_bound_profile_package(ctx->euicc) < 0)
        return rpc_rsp_error(ctx, "Failed to download bound profile package");
    return NULL;
}

RPC_SPEC(es9p, handle_notification, {
    .summary = "Forward a pending notification",
    .description = "Send the pending notification to its server for processing.",
    .tags = {"es9p", "notification"},
    .params = {{.name = "notification_address",
                .ref = "string",
                .summary = "Notification Address",
                .description = "The notification server address to forward the notification to.",
                .required = true},
               {.name = "b64_PendingNotification",
                .ref = "string",
                .summary = "Base64 Encoded Notification Payload",
                .description = "The base64-encoded notification payload to forward.",
                .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "The 'notification_address' MUST NOT be null or empty"},
               {.code = ERR_INVALID_VALUE, .message = "The 'b64_PendingNotification' MUST NOT be null or empty"},
               {.code = ERR_INTERNAL_ERROR, .message = "Unable to retain the notification server address"},
               {.code = ERR_RSP_EXEC_FAILED, .message = "Failed to handle notification"}},
});

RPC_METHOD(es9p, handle_notification) {
    const char *notification_address = cJSON_GetArgumentString(0);
    const char *b64_PendingNotification = cJSON_GetArgumentString(1);
    if (notification_address == NULL || *notification_address == '\0')
        return rpc_error(ERR_INVALID_ARGUMENT, "The 'notification_address' MUST NOT be null or empty");
    if (b64_PendingNotification == NULL || *b64_PendingNotification == '\0')
        return rpc_error(ERR_INVALID_VALUE, "The 'b64_PendingNotification' MUST NOT be null or empty");
    if (euicc_set_http_server_address(ctx->euicc, notification_address) < 0)
        return rpc_error(ERR_INTERNAL_ERROR, "Unable to retain the notification server address");
    if (es9p_handle_notification(ctx->euicc, b64_PendingNotification) < 0)
        return rpc_rsp_error(ctx, "Failed to handle notification");
    return NULL;
}

RPC_SPEC(es9p, cancel_session, {
    .summary = "Cancel the remote provisioning session",
    .description = "Cancel the active remote-provisioning session with the SM-DP+.",
    .tags = {"es9p", "download"},
    .errors = {{.code = ERR_RSP_EXEC_FAILED, .message = "Failed to cancel session"}},
});

RPC_METHOD(es9p, cancel_session) {
    if (es9p_cancel_session(ctx->euicc) < 0)
        return rpc_rsp_error(ctx, "Failed to cancel session");
    return NULL;
}

RPC_SPEC(es11, authenticate_client, {
    .summary = "Discover SM-DP+ servers through SM-DS",
    .description = "Authenticate with SM-DS and return discovered SM-DP+ server addresses.",
    .tags = {"es11", "discovery"},
    .result = {.name = "server_addresses",
               .summary = "Discovered SM-DP+ server addresses",
               .description = "SM-DP+ server addresses discovered through SM-DS.",
               .ref = "string[]"},
    .errors = {{.code = ERR_RSP_EXEC_FAILED, .message = "Failed to discover eSIM profiles."}},
});

RPC_METHOD(es11, authenticate_client) {
    _cleanup_es11_smdp_list_ char **addresses = NULL;
    if (es11_authenticate_client(ctx->euicc, &addresses) < 0)
        return rpc_rsp_error(ctx, "Failed to discover eSIM profiles.");
    return cJSON_ToStringArray((const char **)addresses);
}
