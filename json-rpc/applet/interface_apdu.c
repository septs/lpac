#include "applet.h"
#include "driver.h"

RPC_SPEC(apdu_interface, set_mode, {
    .summary = "Set the APDU driver mode",
    .description = "Select managed APDU exchange or unmanaged APDU exchange.",
    .tags = {"driver"},
    .params = {{.name = "mode",
                .ref = "string",
                .summary = "APDU driver mode",
                .description = "The mode only accepts 'managed' or 'unmanaged'.",
                .required = true}},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "The 'mode' only accepts 'managed' or 'unmanaged'."}},
})

RPC_METHOD(apdu_interface, set_mode) {
    const char *mode = cJSON_GetArgumentString(0);
    if (mode == NULL || *mode == '\0')
        goto err;
    if (strcmp(mode, "managed") == 0 || strcmp(mode, "unmanaged") == 0) {
        rpc_apdu_managed = strcmp(mode, "managed") == 0;
        return NULL;
    }
err:
    return rpc_error(ERR_INVALID_FORMAT, "The 'mode' only accepts 'managed' or 'unmanaged'.");
}

RPC_SPEC(apdu_interface, setup_terminal_capabilities, {
    .summary = "Setup Terminal capabilities",
    .description = "See **ETSI TS 102 221** (Clause 11.1.19); **SGP.22** (Clause 3.4.2)",
    .tags = {"apdu-interface", "workaround"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to setup terminal capabilities"}},
})

RPC_METHOD(apdu_interface, setup_terminal_capabilities) {
    if (!setup_terminal_capabilities(ctx->euicc))
        return rpc_error(ERR_OPERATION_FAILED, "Failed to setup terminal capabilities");
    return NULL;
}
