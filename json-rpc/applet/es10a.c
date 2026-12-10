#include "euicc/es10a.h"

#include "../rpc_core.h"
#include "../rpc_schema.h"
#include "lpac/utils.h"

RPC_SPEC(es10a, get_euicc_configured_addresses) = {
    .description = "Retrieve the eUICC's configured Root SM-DS and default SM-DP+ addresses.",
    .tags = {"es10a", "read"},
    .result = "EuiccConfiguredAddresses",
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to retrieve the configured addresses."}},
};

RPC_METHOD(es10a, get_euicc_configured_addresses) {
    _cleanup_(es10a_euicc_configured_addresses_free) struct es10a_euicc_configured_addresses addresses = {0};
    if (es10a_get_euicc_configured_addresses(ctx->euicc, &addresses) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to retrieve the configured addresses");
    cJSON *response = cJSON_CreateObject();
    cJSON_AddStringOrNullToObject(response, "default_dp_address", addresses.defaultDpAddress);
    cJSON_AddStringOrNullToObject(response, "root_ds_address", addresses.rootDsAddress);
    return response;
}

RPC_SPEC(es10a, set_default_dp_address) = {
    .description = "Set the eUICC's default SM-DP+ address.",
    .tags = {"es10a", "edit"},
    .params = {{.name = "address", .type = "ServerAddress"}},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to set the default SM-DP+ address."}},
};

RPC_METHOD(es10a, set_default_dp_address) {
    const char *address = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    if (es10a_set_default_dp_address(ctx->euicc, address) < 0)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to set the default SM-DP+ address.");
    return NULL;
}