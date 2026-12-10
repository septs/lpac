#include "applet.h"

#include "euicc/es10b.h"
#include "euicc/tostr.h"

RPC_SPEC(es10b, get_euicc_challenge_and_info, {
    .summary = "Retrieve the eUICC challenge and device information",
    .description = "Fetch the eUICC challenge and device information required for profile downloads.",
    .tags = {"es10b", "download"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to get euicc challenge and info"}},
});

RPC_METHOD(es10b, get_euicc_challenge_and_info) {
    if (es10b_get_euicc_challenge_and_info(ctx->euicc) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to get euicc challenge and info");
    return NULL;
}

RPC_SPEC(es10b, prepare_download, {
    .summary = "Prepare the eUICC for profile download",
    .description = "Prepare the eUICC to download a profile, supplying a code if the SM-DP+ requires one.",
    .tags = {"es10b", "download"},
    .params = {{.name = "confirmation_code",
                .ref = "string",
                .summary = "Profile download confirmation code",
                .description = "Profile download confirmation code; required if requested by the SM-DP+."}},
    .errors = {{.code = ERR_INVALID_STATE, .message = "Download prerequisites MUST be met"},
               {.code = ERR_PARSE_FAILED, .message = "Failed to parse SM-DP+ signed2"},
               {.code = ERR_MISSING_ARGUMENT, .message = "A confirmation code MUST be provided"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to prepare download"}},
});

RPC_METHOD(es10b, prepare_download) {
    const struct es10b_prepare_download_param *param = ctx->euicc->http._internal.prepare_download_param;
    if (param == NULL)
        return rpc_error(ERR_INVALID_STATE, "Download prerequisites MUST be met");
    const char *confirmation_code = cJSON_GetArgumentString(0);
    bool is_confirmation_code_required = false;
    if (es10b_ex_parse_smdp_signed2(param->b64_smdpSigned2, &is_confirmation_code_required, NULL, NULL) < 0)
        return rpc_error(ERR_PARSE_FAILED, "Failed to parse SM-DP+ signed2");
    if (is_confirmation_code_required && confirmation_code == NULL)
        return rpc_error(ERR_MISSING_ARGUMENT, "A confirmation code MUST be provided");
    if (es10b_prepare_download(ctx->euicc, confirmation_code) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to prepare download");
    return NULL;
}

RPC_SPEC(es10b, load_bound_profile_package, {
    .summary = "Install a bound profile package on the eUICC",
    .description = "Install the downloaded bound profile package and return its pending notification.",
    .tags = {"es10b", "download"},
    .result = {.name = "pending_notification",
               .summary = "Profile installation notification",
               .description = "Notification created after installing the bound profile package.",
               .ref = "PendingNotification"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to load bound profile package"},
               {.code = ERR_PARSE_FAILED, .message = "The pending notification parsing failed"}},
});

RPC_CALL(es10b, load_bound_profile_package_progress, {
    .summary = "Report bound profile package loading progress",
    .description = "Notify the client of bound profile package loading progress.",
    .tags = {"event"},
    .params = {{.name = "event",
                .ref = "LoadBPPProgressEvent",
                .summary = "Profile package loading progress",
                .description = "Progress event with loaded bytes and total package size.",
                .required = true}},
});

static void es10b_load_bpp_progress_event(const uint32_t loaded, const uint32_t total, void *userdata) {
    // clang-format off
    _cleanup_cjson_ cJSON *event = cJSON_CreateObjectVa(
        JSON_TYPE_I32, "loaded", loaded,
        JSON_TYPE_I32, "total", total,
        JSON_TYPE_END);
    // clang-format on
    rpc_notify(userdata, method_es10b_load_bound_profile_package_progress, event);
}

RPC_METHOD(es10b, load_bound_profile_package) {
    _cleanup_free_ char *b64_PendingNotification = NULL;
    const int ret = es10b_load_bound_profile_package_with_progress(ctx->euicc, &b64_PendingNotification,
                                                                   es10b_load_bpp_progress_event, ctx);
    if (ret < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to load bound profile package");
    cJSON *response = make_pending_notification_obj(b64_PendingNotification);
    if (response == NULL)
        return rpc_error(ERR_PARSE_FAILED, "The pending notification parsing failed");
    return response;
}

RPC_SPEC(es10b, list_notification, {
    .summary = "List pending eUICC notifications",
    .description = "Return metadata for all notifications currently stored on the eUICC.",
    .tags = {"es10b"},
    .result = {.name = "notifications",
               .summary = "Pending eUICC notifications",
               .description = "Notification metadata stored on the eUICC.",
               .ref = "Notification[]"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to list of notification"}},
});

RPC_METHOD(es10b, list_notification) {
    _cleanup_es10b_notification_metadata_list_ struct es10b_notification_metadata_list *metadata_list = {0};
    if (es10b_list_notification(ctx->euicc, &metadata_list) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to list of notification");
    cJSON *notifications = cJSON_CreateArray();
    const struct es10b_notification_metadata_list *r_ptr = metadata_list;
    while (r_ptr) {
        // clang-format off
        cJSON *notification = cJSON_CreateObjectVa(
            JSON_TYPE_I64, "sequence_number", (int64_t)r_ptr->seqNumber,
            JSON_TYPE_STR, "iccid", r_ptr->iccid,
            JSON_TYPE_STR, "profile_management_operation", euicc_profilemanagementoperation2str(r_ptr->profileManagementOperation),
            JSON_TYPE_STR, "notification_address", normalize_notification_address(r_ptr->notificationAddress),
            JSON_TYPE_END);
        // clang-format on
        cJSON_AddItemToArray(notifications, notification);
        r_ptr = r_ptr->next;
    }
    return notifications;
}

RPC_SPEC(es10b, retrieve_notification_from_list, {
    .summary = "Retrieve a pending eUICC notification",
    .description = "Return the pending notification with the given sequence number.",
    .tags = {"es10b"},
    .params = {{.name = "sequence_number",
                .ref = "integer",
                .summary = "Pending notification sequence number",
                .description = "Pending notification sequence number; it MUST be a positive integer.",
                .required = true}},
    .result = {.name = "pending_notification",
               .summary = "Pending eUICC notification",
               .description = "Pending notification matching the requested sequence number.",
               .ref = "PendingNotification"},
    .errors = {{.code = ERR_OUT_OF_RANGE, .message = "The sequence number MUST be a positive integer"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to retrieve pending notifications"},
               {.code = ERR_PARSE_FAILED, .message = "The pending notification parsing failed"}},
});

RPC_METHOD(es10b, retrieve_notification_from_list) {
    const int32_t sequence_number = cJSON_GetArgumentInt32(0, -1);
    if (sequence_number < 0)
        return rpc_error(ERR_OUT_OF_RANGE, "The sequence number MUST be a positive integer");
    _cleanup_(es10b_pending_notification_free) struct es10b_pending_notification notification = {0};
    if (es10b_retrieve_notifications_list(ctx->euicc, &notification, (uint64_t)sequence_number) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve pending notifications");
    cJSON *response = make_pending_notification_obj(notification.b64_PendingNotification);
    if (response == NULL)
        return rpc_error(ERR_PARSE_FAILED, "The pending notification parsing failed");
    return response;
}

RPC_SPEC(es10b, remove_notification_from_list, {
    .summary = "Remove a pending eUICC notification",
    .description = "Delete the pending notification with the given sequence number from the eUICC.",
    .tags = {"es10b"},
    .params = {{.name = "sequence_number",
                .ref = "integer",
                .summary = "Pending notification sequence number",
                .description = "Pending notification sequence number; it MUST be a positive integer.",
                .required = true}},
    .errors = {{.code = ERR_OUT_OF_RANGE, .message = "The sequence number MUST be a positive integer"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to remove pending notifications"}},
});

RPC_METHOD(es10b, remove_notification_from_list) {
    const int32_t sequence_number = cJSON_GetArgumentInt32(0, -1);
    if (sequence_number < 0)
        return rpc_error(ERR_OUT_OF_RANGE, "The sequence number MUST be a positive integer");
    if (es10b_remove_notification_from_list(ctx->euicc, (uint64_t)sequence_number) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to remove pending notifications");
    return NULL;
}

RPC_SPEC(es10b, authenticate_server, {
    .summary = "Authenticate the SM-DP+ server",
    .description = "Authenticate the SM-DP+ using the matching ID and, optionally, the device IMEI.",
    .tags = {"es10b", "download"},
    .params = {{.name = "matching_id", .ref = "string", .summary = "Profile matching ID"},
               {.name = "imei", .ref = "string", .summary = "Device IMEI"}},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "Invalid IMEI"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to authenticate server"}},
});

RPC_METHOD(es10b, authenticate_server) {
    const char *matching_id = cJSON_GetArgumentString(0);
    const char *imei = cJSON_GetArgumentString(1);
    if (imei != NULL && !is_valid_imei(imei))
        return rpc_error(ERR_INVALID_FORMAT, "Invalid IMEI");
    if (es10b_authenticate_server(ctx->euicc, matching_id, imei) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to authenticate server");
    return NULL;
}

RPC_SPEC(es10b, cancel_session, {
    .summary = "Cancel the current eUICC session",
    .description = "Cancel the active eUICC session for the specified reason.",
    .tags = {"es10b", "download"},
    .params = {{.name = "reason",
                .ref = "CancelSessionReason",
                .summary = "Session cancellation reason",
                .description = "The cancel reason for the session.",
                .required = true}},
    .errors = {{.code = ERR_INVALID_VALUE, .message = "The 'reason' MUST be a predefined value"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to cancel session"}},
});

static enum es10b_cancel_session_reason parse_cancel_session_reason(const char *name) {
    if (name == NULL)
        return ES10B_CANCEL_SESSION_REASON_UNDEFINED;
    const char *names[] = {
        "end_user_rejection", "postponed",         "timeout",
        "ppr_not_allowed",    "metadata_mismatch", "load_bpp_execution_error",
    };
    const enum es10b_cancel_session_reason values[] = {
        ES10B_CANCEL_SESSION_REASON_ENDUSERREJECTION, ES10B_CANCEL_SESSION_REASON_POSTPONED,
        ES10B_CANCEL_SESSION_REASON_TIMEOUT,          ES10B_CANCEL_SESSION_REASON_PPRNOTALLOWED,
        ES10B_CANCEL_SESSION_REASON_METADATAMISMATCH, ES10B_CANCEL_SESSION_REASON_LOADBPPEXECUTIONERROR,
    };
    const size_t length = sizeof(names) / sizeof(names[0]);
    for (size_t index = 0; index < length; ++index)
        if (strcmp(name, names[index]) == 0)
            return values[index];
    return ES10B_CANCEL_SESSION_REASON_UNDEFINED;
}

RPC_METHOD(es10b, cancel_session) {
    const char *name = cJSON_GetArgumentString(0);
    const enum es10b_cancel_session_reason reason = parse_cancel_session_reason(name);
    if (reason == ES10B_CANCEL_SESSION_REASON_UNDEFINED)
        return rpc_error(ERR_INVALID_VALUE, "The 'reason' MUST be a predefined value");
    if (es10b_cancel_session(ctx->euicc, reason) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to cancel session");
    return NULL;
}

RPC_SPEC(es10b, get_rat, {
    .summary = "Retrieve the eUICC Rule Authorization Table",
    .description = "Return the eUICC's Rule Authorization Table (RAT), including policy rules and permitted operators.",
    .tags = {"es10b"},
    .result = {.name = "rat_list",
               .summary = "Rule Authorization Table entries",
               .description = "RAT entries containing policy rules and permitted operators.",
               .ref = "RuleAuthorizationTable[]"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to retrieve rule authorization table"}},
});

RPC_METHOD(es10b, get_rat) {
    _cleanup_es10b_rat_list_ struct es10b_rat *rat_list = NULL;
    if (es10b_get_rat(ctx->euicc, &rat_list) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve rule authorization table");
    cJSON *rules = cJSON_CreateArray();
    const struct es10b_rat *rat = rat_list;
    while (rat) {
        cJSON *allowed_operators = NULL;
        if (rat->allowedOperators) {
            allowed_operators = cJSON_CreateArray();
            const struct es10b_operator_id *r_ptr = rat->allowedOperators;
            while (r_ptr != NULL) {
                cJSON_AddItemToArray(allowed_operators, make_operator_id(r_ptr));
                r_ptr = r_ptr->next;
            }
        }
        // clang-format off
        cJSON *j_rat = cJSON_CreateObjectVa(
            JSON_TYPE_SAR, "ppr_ids", rat->pprIds,
            JSON_TYPE_ANY, "allowed_operators", allowed_operators,
            JSON_TYPE_SAR, "ppr_flags", rat->pprFlags,
            JSON_TYPE_END);
        // clang-format on
        cJSON_AddItemToArray(rules, j_rat);
        rat = rat->next;
    }
    return rules;
}
