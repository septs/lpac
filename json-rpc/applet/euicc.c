#include "applet.h"
#include "euicc/hexutil.h"

RPC_SPEC(euicc, init, {
    .summary = "Initialize the eUICC context",
    .description = "Initialize the eUICC context before card operations.",
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to initialize EUICC"}},
})

RPC_METHOD(euicc, init) {
    if (ctx->euicc->apdu._internal.logic_channel != 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to initialize EUICC");
    if (euicc_init(ctx->euicc) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to initialize EUICC");
    return NULL;
}

RPC_SPEC(euicc, finalize, {
    .summary = "Finalize the eUICC context",
    .description = "Release eUICC resources and clear the active RPC context.",
})

RPC_METHOD(euicc, finalize) {
    rpc_cleanup(ctx);
    return NULL;
}

RPC_SPEC(euicc, set_es10x_mss, {
    .summary = "Set the ES10x APDU maximum segment size",
    .description = "Set the maximum segment size, in bytes, for ES10x APDU exchanges.",
    .tags = {"es10a", "es10b", "es10c"},
    .params = {{.name = "mss",
                .ref = "integer",
                .summary = "APDU maximum segment size",
                .description = "APDU segment size in bytes; it must be an integer from 6 to 253.",
                .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "The MSS MUST be an integer"},
               {.code = ERR_OUT_OF_RANGE, .message = "The MSS MUST be between 6 and 253"}},
})

RPC_METHOD(euicc, set_es10x_mss) {
    const int32_t es10x_mss = cJSON_GetArgumentInt32(0, -1);
    if (es10x_mss < 0)
        return rpc_error(ERR_INVALID_ARGUMENT, "The MSS MUST be an integer");
    if (es10x_mss < 6 || es10x_mss > 253)
        return rpc_error(ERR_OUT_OF_RANGE, "The MSS MUST be between 6 and 253");
    ctx->euicc->es10x_mss = (uint8_t)es10x_mss;
    return NULL;
}

RPC_SPEC(euicc, select_isd_r_applet_id, {
    .summary = "Set the ISD-R applet identifier",
    .description = "Set the ISD-R applet AID from a hexadecimal string.",
    .params = {{.name = "applet_id",
                .ref = "HexadecimalEncoded",
                .summary = "ISD-R applet AID",
                .description = "ISD-R applet AID in hexadecimal; it **MUST** encode 1 to 16 bytes.",
                .required = true}},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "The 'applet_id' MUST be a hexadecimal string"},
               {.code = ERR_OUT_OF_RANGE, .message = "The 'applet_id' MUST be between 1 and 16 bytes long"}},
})

RPC_METHOD(euicc, select_isd_r_applet_id) {
    const cJSON *item = cJSON_GetArgument(0);
    _cleanup_free_ uint8_t *aid = NULL;
    uint32_t aid_len = 0;
    if (cJSON_GetHexadecimalString(item, &aid, &aid_len) < 0)
        return rpc_error(ERR_INVALID_FORMAT, "The 'applet_id' MUST be a hexadecimal string");
    if (euicc_set_isd_r_applet_id(ctx->euicc, aid, aid_len) < 0)
        return rpc_error(ERR_OUT_OF_RANGE, "The 'applet_id' MUST be between 1 and 16 bytes long");
    return NULL;
}

RPC_SPEC(euicc, set_default_tac, {
    .summary = "Set default TAC",
    .description = "The default TAC (Type Allocation Code) to be set for the eUICC.",
    .params = {{.name = "tac",
                .ref = "string",
                .summary = "Type Allocation Code",
                .description = "The TAC (Type Allocation Code) is an 8-digit decimal number",
                .required = true}},
    .errors = {{.code = ERR_OUT_OF_RANGE, .message = "The 'tac' MUST be 8-digit decimal number"}},
})

RPC_METHOD(euicc, set_default_tac) {
    const char *user_tac = cJSON_GetArgumentString(0);
    uint8_t tac[4];
    const int length = euicc_hexutil_gsmbcd2bin(tac, sizeof(tac), user_tac, 0);
    if (length != sizeof(tac))
        return rpc_error(ERR_OUT_OF_RANGE, "The 'tac' MUST be 8-digit decimal number");
    memcpy(ctx->euicc->default_tac, tac, sizeof(tac));
    return NULL;
}

RPC_SPEC(euicc, get_last_http_status, {
    .summary = "Retrieve the last provisioning server status",
    .description = "Return the latest HTTP status details from an SM-DP+ or SM-DS server.",
    .result = {.name = "last_http_status",
               .summary = "Last provisioning server HTTP status",
               .description =
                   "HTTP message, reason code, subject code, and subject identifier from the latest response.",
               .ref = "LastHTTPStatus"},
})

RPC_METHOD(euicc, get_last_http_status) { return make_last_http_status_obj(ctx->euicc); }
