#include "../rpc_core.h"
#include "../rpc_schema.h"
#include "cjson_ex.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

RPC_SPEC(euicc, init) = {
    .description = "Initialize the eUICC.",
    .tags = {"euicc", "edit"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to initialize EUICC"}},
};

RPC_METHOD(euicc, init) {
    if (euicc_init(ctx->euicc) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to initialize EUICC");
    return NULL;
}

RPC_SPEC(euicc, finalize) = {
    .description = "Finalize the eUICC.",
    .tags = {"euicc", "edit"},
};

RPC_METHOD(euicc, finalize) {
    euicc_fini(ctx->euicc);
    euicc_http_cleanup(ctx->euicc);
    return NULL;
}

RPC_SPEC(euicc, setup_es10x_mss) = {
    .description = "Set the maximum segment size (MSS), in bytes, used for ES10x APDU exchanges.",
    .tags = {"es10a", "es10b", "es10c", "edit"},
    .params = {{.name = "mtu", .type = "MaximumSegmentSize", .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Failed to expected an integer."},
               {.code = ERR_INVALID_ARGUMENT, .message = "Failed to expected a value between 6 and 253."}},
};

RPC_METHOD(euicc, setup_es10x_mss) {
    const double mss = cJSON_GetNumberValue(cJSON_GetObjectItem(arguments, 0));
    if (isnan(mss))
        return rpc_error(ERR_INVALID_ARGUMENT, "Failed to expected an integer.");
    if (mss < 6 || mss > 253)
        return rpc_error(ERR_INVALID_ARGUMENT, "Failed to expected a value between 6 and 253.");
    ctx->euicc->es10x_mss = (uint8_t)mss;
    return NULL;
}

RPC_SPEC(euicc, select_isd_r_applet_id) = {
    .description = "Set the ISD-R applet's application identifier (AID) using a hexadecimal string.",
    .tags = {"euicc", "edit"},
    .params = {{.name = "applet_id", .type = "string", .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Failed to expected a hexadecimal string."},
               {.code = ERR_INVALID_ARGUMENT, .message = "Failed to expected a valid applet id."}},
};

RPC_METHOD(euicc, select_isd_r_applet_id) {
    const cJSON *item = cJSON_GetArrayItem(arguments, 0);
    uint8_t *aid = NULL;
    uint32_t aid_len = 0;
    if (cJSON_GetHexadecimalString(item, &aid, &aid_len) < 0)
        return rpc_error(ERR_INVALID_ARGUMENT, "Failed to expected a hexadecimal string.");
    if (aid_len < 1 || aid_len > 16) {
        free(aid);
        return rpc_error(ERR_INVALID_ARGUMENT, "Failed to expected a valid applet id.");
    }
    ctx->euicc->aid = aid;
    ctx->euicc->aid_len = (uint8_t)aid_len;
    return NULL;
}

RPC_SPEC(euicc, get_last_http_status) = {
    .description = "Get last http status from the SM-DP+/SM-DS server",
    .tags = {"euicc", "read"},
    .result = "HTTPStatus",
};

RPC_METHOD(euicc, get_last_http_status) {
    const struct euicc_ctx *euicc = ctx->euicc;
    cJSON *status = cJSON_CreateObject();
    const char *message = euicc->http.status.message;
    const char *reasonCode = euicc->http.status.reasonCode;
    const char *subjectCode = euicc->http.status.subjectCode;
    const char *subjectIdentifier = euicc->http.status.subjectIdentifier;
    if (strlen(message) == 0 || strcmp(message, "0.0.0") == 0)
        message = NULL;
    if (strlen(reasonCode) == 0 || strcmp(reasonCode, "0.0.0") == 0)
        reasonCode = NULL;
    if (strlen(subjectCode) == 0 || strcmp(subjectCode, "unknown") == 0)
        subjectCode = NULL;
    if (strlen(subjectIdentifier) == 0 || strcmp(subjectIdentifier, "unknown") == 0)
        subjectIdentifier = NULL;
    cJSON_AddStringOrNullToObject(status, "message", message);
    cJSON_AddStringOrNullToObject(status, "reason_code", reasonCode);
    cJSON_AddStringOrNullToObject(status, "subject_code", subjectCode);
    cJSON_AddStringOrNullToObject(status, "subject_identifier", subjectIdentifier);
    return status;
}
