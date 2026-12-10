#include "applet.h"

#include <math.h>
#include <string.h>

#ifdef LPAC_OPENRPC_DATA_SECTION
extern const char lpac_openrpc_server_document_start[];
extern const char lpac_openrpc_client_document_start[];
#endif

RPC_SPEC(rpc, discover) = {
    .summary = "Retrieve the OpenRPC document",
    .description = "Return the OpenRPC document for either the 'server' or 'client' API.",
    .tags = {"builtin", "browse"},
    .result = {.name = "document",
               .summary = "OpenRPC API document",
               .description = "OpenRPC description of the selected JSON-RPC API.",
               .ref = "object"},
    .params = {{.name = "type",
                .ref = "string",
                .summary = "API document type",
                .description = "Document type: 'server' for host-callable methods or 'client' for callbacks; defaults "
                               "to 'server'."}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Invalid type only accepts 'server' or 'client'"},
               {.code = ERR_OPERATION_FAILED, .message = "The discover method is not implemented"}},
};

RPC_METHOD(rpc, discover) {
#ifdef LPAC_OPENRPC_DATA_SECTION
    const char *type = cJSON_GetArgumentString(0);
    if (type == NULL)
        type = "server";
    if (strcmp(type, "server") == 0)
        return cJSON_CreateRaw(lpac_openrpc_server_document_start);
    if (strcmp(type, "client") == 0)
        return cJSON_CreateRaw(lpac_openrpc_client_document_start);
    return rpc_error(ERR_INVALID_ARGUMENT, "Invalid type only accepts 'server' or 'client'");
#else
    return rpc_error(ERR_OPERATION_FAILED, "The discover method is not implemented");
#endif
}

RPC_SPEC(rpc, lpac_version) = {
    .summary = "Retrieve the LPAc version",
    .description = "Return the version string of this LPAc build.",
    .tags = {"builtin", "read"},
    .result = {.name = "lpac_version",
               .summary = "LPAc version string",
               .description = "Version string of this LPAc build.",
               .ref = "string"},
};

RPC_METHOD(rpc, lpac_version) { return cJSON_CreateString(LPAC_VERSION); }

RPC_SPEC(rpc, set_client_id_seed) = {
    .summary = "Set the client ID sequence seed",
    .description = "Set the initial state of the linear congruential generator (LCG) for client IDs.",
    .tags = {"builtin", "edit"},
    .params = {{.name = "seed",
                .ref = "integer",
                .summary = "Client ID generator seed",
                .description = "Initial LCG seed, from 0 to UINT32_MAX.",
                .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "The 'seed' MUST be an integer between 0 and UINT32_MAX"}},
};

RPC_METHOD(rpc, set_client_id_seed) {
    const double seed = cJSON_GetArgumentNumber(0);
    if (!isfinite(seed) || seed < 0 || seed > UINT32_MAX)
        return rpc_error(ERR_INVALID_ARGUMENT, "The 'seed' MUST be an integer between 0 and UINT32_MAX");
    ctx->lcg_state = (uint32_t)seed;
    return cJSON_CreateNull();
}
