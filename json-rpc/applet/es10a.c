#include "applet.h"

#include "euicc/es10a.h"

RPC_SPEC(es10a, get_euicc_configured_addresses) = {
    .summary = "Retrieve the eUICC's configured addresses",
    .description = "List the Root SM-DS and default SM-DP+ addresses configured on the eUICC.",
    .tags = {"es10a", "read"},
    .result = {.name = "configured_addresses",
               .summary = "Configured eUICC addresses",
               .description = "Configured Root SM-DS and default SM-DP+ addresses for the eUICC.",
               .ref = "EuiccConfiguredAddresses"},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to retrieve the configured addresses"}},
};

RPC_METHOD(es10a, get_euicc_configured_addresses) {
    _cleanup_(es10a_euicc_configured_addresses_free) struct es10a_euicc_configured_addresses addresses = {0};
    if (es10a_get_euicc_configured_addresses(ctx->euicc, &addresses) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve the configured addresses");
    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, "default_dp_address", addresses.defaultDpAddress,
        JSON_TYPE_STR, "root_ds_address", addresses.rootDsAddress,
        JSON_TYPE_END);
    // clang-format on
}

RPC_SPEC(es10a, set_default_dp_address) = {
    .summary = "Set the default SM-DP+ address",
    .description = "Set the SM-DP+ address used by default on the eUICC.",
    .tags = {"es10a", "edit"},
    .params = {{.name = "address",
                .ref = "string",
                .summary = "Default SM-DP+ address",
                .description = "SM-DP+ address to use as the eUICC default."}},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to set the default SM-DP+ address."}},
};

RPC_METHOD(es10a, set_default_dp_address) {
    const char *address = cJSON_GetArgumentString(0);
    if (es10a_set_default_dp_address(ctx->euicc, address) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to set the default SM-DP+ address.");
    return NULL;
}
