#include "euicc/es10b.h"
#include "../rpc_core.h"
#include "../rpc_schema.h"
#include "cjson_ex.h"
#include "euicc/tostr.h"
#include "lpac/utils.h"
#include "utils.h"

#include <math.h>

RPC_SPEC(es10b, get_euicc_challenge_and_info) = {
    .description = "Retrieve the eUICC challenge and device information required for profile download.",
    .tags = {"es10b", "read"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to get euicc challenge and info"}},
};

RPC_METHOD(es10b, get_euicc_challenge_and_info) {
    if (es10b_get_euicc_challenge_and_info(ctx->euicc) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to get euicc challenge and info");
    return NULL;
}

RPC_SPEC(es10b, prepare_download) = {
    .description = "Prepare the eUICC to download a profile, optionally using the supplied confirmation code.",
    .tags = {"es10b", "edit"},
    .params = {{.name = "confirmation_code", .type = "ConfirmationCode"}},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to prerequisites not met"},
               {.code = ERR_OPERATION_FAILED, .message = "Confirmation code is required"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to prepare download"}},
};

RPC_METHOD(es10b, prepare_download) {
    const struct es10b_prepare_download_param *param = ctx->euicc->http._internal.prepare_download_param;
    if (param == NULL)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to prerequisites not met");
    const char *confirmationCode = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    if (is_confirmation_code_required(param->b64_smdpSigned2) && confirmationCode == NULL)
        return rpc_error(ERR_OPERATION_FAILED, "Confirmation code is required");
    if (es10b_prepare_download(ctx->euicc, confirmationCode) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to prepare download");
    return NULL;
}

RPC_SPEC(es10b, load_bound_profile_package) = {
    .description = "Load a bound profile package onto the eUICC and return the resulting profile information.",
    .tags = {"es10b", "add"},
    .result = "LoadBPPResult",
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to load bound profile package"}},
};

RPC_CALL(es10b, load_bound_profile_package_progress) = {
    .description = "Notify the load bound profile package to card progress",
    .tags = {"event"},
    .params = {{.name = "event", .type = "LoadBPPProgressEvent", .required = true}},
};

static void es10b_load_bpp_progress_event(const uint32_t loaded, const uint32_t total, void *userdata) {
    cJSON *event = cJSON_CreateObject();
    cJSON_AddNumberToObject(event, "loaded", loaded);
    cJSON_AddNumberToObject(event, "total", total);
    rpc_send_notify(userdata, method_es10b_load_bound_profile_package_progress, event);
}

RPC_METHOD(es10b, load_bound_profile_package) {
    struct es10b_load_bound_profile_package_result result = {0};
    if (es10b_load_bound_profile_package_with_progress(ctx->euicc, &result, es10b_load_bpp_progress_event, ctx) < 0) {
        free(result.iccid);
        return rpc_error(ERR_OPERATION_FAILED, "Failed to load bound profile package");
    }
    cJSON *response = cJSON_CreateObject();
    cJSON_AddNumberToObject(response, "sequence_number", (double)result.seqNumber);
    cJSON_AddStringOrNullToObject(response, "iccid", result.iccid);
    cJSON_AddStringToObject(response, "error_reason", euicc_errorreason2str(result.errorReason));
    cJSON_AddStringToObject(response, "bpp_command_id", euicc_bppcommandid2str(result.bppCommandId));
    free(result.iccid);
    return response;
}

RPC_SPEC(es10b, list_notification) = {
    .description = "List the pending notifications stored on the eUICC.",
    .tags = {"es10b", "browse"},
    .result = "NotificationList",
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to list of notification"}},
};

RPC_METHOD(es10b, list_notification) {
    _cleanup_es10b_notification_metadata_list_ struct es10b_notification_metadata_list *notifications = {0};
    if (es10b_list_notification(ctx->euicc, &notifications) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to list of notification");
    cJSON *notification_list = cJSON_CreateArray();
    const struct es10b_notification_metadata_list *r_ptr = notifications;
    while (r_ptr) {
        const char *operation = euicc_profilemanagementoperation2str(r_ptr->profileManagementOperation);
        const char *address = normalize_notification_address(r_ptr->notificationAddress);
        cJSON *metadata = cJSON_CreateObject();
        cJSON_AddNumberToObject(metadata, "sequence_number", (double)r_ptr->seqNumber);
        cJSON_AddStringOrNullToObject(metadata, "iccid", r_ptr->iccid);
        cJSON_AddStringOrNullToObject(metadata, "profile_management_operation", operation);
        cJSON_AddStringOrNullToObject(metadata, "notification_address", address);
        cJSON_AddItemToArray(notification_list, metadata);
        r_ptr = r_ptr->next;
    }
    return notification_list;
}

RPC_SPEC(es10b, retrieve_notification_from_list) = {
    .description = "Retrieve a pending notification from the eUICC by its sequence number.",
    .tags = {"es10b", "read"},
    .params = {{.name = "sequence_number", .type = "SequenceNumber", .required = true}},
    .result = "PendingNotification",
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Failed to sequence number is invalid"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to retrieve pending notifications"}},
};

RPC_METHOD(es10b, retrieve_notification_from_list) {
    const double sequence_number = cJSON_GetNumberValue(cJSON_GetArrayItem(arguments, 0));
    _cleanup_(es10b_pending_notification_free) struct es10b_pending_notification notification = {0};
    if (isnan(sequence_number) || sequence_number < 0)
        return rpc_error(ERR_INVALID_ARGUMENT, "Failed to sequence number is invalid");
    if (es10b_retrieve_notifications_list(ctx->euicc, &notification, (uint64_t)sequence_number) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve pending notifications");
    const char *address = normalize_notification_address(notification.notificationAddress);
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddNumberToObject(obj, "sequence_number", sequence_number);
    cJSON_AddStringToObject(obj, "notification_address", address);
    cJSON_AddStringToObject(obj, "pending_notification", notification.b64_PendingNotification);
    es10b_pending_notification_free(&notification);
    return obj;
}

RPC_SPEC(es10b, remove_notification_from_list) = {
    .description = "Remove a pending notification from the eUICC by its sequence number.",
    .tags = {"es10b", "delete"},
    .params = {{.name = "sequence_number", .type = "SequenceNumber", .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Failed to sequence number is invalid"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to remove pending notifications"}},
};

RPC_METHOD(es10b, remove_notification_from_list) {
    const double sequence_number = cJSON_GetNumberValue(cJSON_GetArrayItem(arguments, 0));
    if (isnan(sequence_number) || sequence_number < 0)
        return rpc_error(ERR_INVALID_ARGUMENT, "Failed to sequence number is invalid");
    if (es10b_remove_notification_from_list(ctx->euicc, (uint64_t)sequence_number) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to remove pending notifications");
    return NULL;
}

RPC_SPEC(es10b, authenticate_server) = {
    .description = "Authenticate the server using the supplied matching ID and IMEI, when available.",
    .tags = {"es10b", "edit"},
    .params = {{.name = "matching_id", .type = "string"}, {.name = "imei", .type = "string"}},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to authenticate server"}},
};

RPC_METHOD(es10b, authenticate_server) {
    const char *matching_id = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    const char *imei = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 1));
    if (es10b_authenticate_server(ctx->euicc, matching_id, imei) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to authenticate server");
    return NULL;
}

RPC_SPEC(es10b, cancel_session) = {
    .description = "Cancel the current eUICC session for the specified reason.",
    .tags = {"es10b", "delete"},
    .params = {{.name = "reason", .type = "CancelSessionReason", .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Invalid cancel session reason"},
               {.code = ERR_INVALID_ARGUMENT, .message = "The cancel session reason is undefined"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to cancel session"}},
};

RPC_METHOD(es10b, cancel_session) {
    const char *reason_string = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    if (reason_string == NULL)
        return rpc_error(ERR_INVALID_ARGUMENT, "Invalid cancel session reason");
    enum es10b_cancel_session_reason reason;
    if (strcmp(reason_string, "end_user_rejection") == 0)
        reason = ES10B_CANCEL_SESSION_REASON_ENDUSERREJECTION;
    else if (strcmp(reason_string, "postponed") == 0)
        reason = ES10B_CANCEL_SESSION_REASON_POSTPONED;
    else if (strcmp(reason_string, "timeout") == 0)
        reason = ES10B_CANCEL_SESSION_REASON_TIMEOUT;
    else if (strcmp(reason_string, "ppr_not_allowed") == 0)
        reason = ES10B_CANCEL_SESSION_REASON_PPRNOTALLOWED;
    else if (strcmp(reason_string, "metadata_mismatch") == 0)
        reason = ES10B_CANCEL_SESSION_REASON_METADATAMISMATCH;
    else if (strcmp(reason_string, "load_bpp_execution_error") == 0)
        reason = ES10B_CANCEL_SESSION_REASON_LOADBPPEXECUTIONERROR;
    else
        return rpc_error(ERR_INVALID_ARGUMENT, "The cancel session reason is undefined");
    if (es10b_cancel_session(ctx->euicc, reason) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to cancel session");
    return NULL;
}

RPC_SPEC(es10b, get_rat) = {
    .description = "Retrieve the eUICC's Rule Authorization Table (RAT).",
    .tags = {"es10b", "browse"},
    .result = "RATList",
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to retrieve rule authorization table"}},
};

RPC_METHOD(es10b, get_rat) {
    _cleanup_es10b_rat_list_ struct es10b_rat *rat_list = NULL;
    if (es10b_get_rat(ctx->euicc, &rat_list) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve rule authorization table");
    cJSON *j_rat_list = cJSON_CreateArray();
    while (rat_list) {
        cJSON *j_rat = cJSON_CreateObject();
        cJSON_AddItemToObject(j_rat, "ppr_ids", cJSON_ToStringArray(rat_list->pprIds));
        if (rat_list->allowedOperators) {
            cJSON *j_allowed_operators = cJSON_CreateArray();
            const struct es10b_operation_id *r_ptr = rat_list->allowedOperators;
            while (r_ptr) {
                cJSON *j_operator = cJSON_CreateObject();
                cJSON_AddStringOrNullToObject(j_operator, "plmn", r_ptr->plmn);
                cJSON_AddStringOrNullToObject(j_operator, "gid1", r_ptr->gid1);
                cJSON_AddStringOrNullToObject(j_operator, "gid2", r_ptr->gid2);
                cJSON_AddItemToArray(j_allowed_operators, j_operator);
                r_ptr = r_ptr->next;
            }
            cJSON_AddItemToObject(j_rat, "allowed_operators", j_allowed_operators);
        }
        cJSON_AddItemToObject(j_rat, "ppr_flags", cJSON_ToStringArray(rat_list->pprFlags));
        cJSON_AddItemToArray(j_rat_list, j_rat);
        rat_list = rat_list->next;
    }
    return j_rat_list;
}
