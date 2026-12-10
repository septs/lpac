#include "../rpc_core.h"
#include "../rpc_schema.h"
#include <string.h>

#ifdef LPAC_OPENRPC_DATA_SECTION
extern const char lpac_openrpc_server_document_start[];
extern const char lpac_openrpc_client_document_start[];
#endif

RPC_SPEC(rpc, discover) = {
    .description = "Return the OpenRPC document describing the available JSON-RPC methods.",
    .tags = {"builtin", "browse"},
    .result = "Specification",
    .params = {{.name = "type", .type = "SpecificationType", .required = true}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "Invalid type only accepts 'server' or 'client'"},
               {.code = ERR_NOT_IMPLEMENTED, .message = "The discover method is not implemented"}},
};

RPC_METHOD(rpc, discover) {
#ifdef LPAC_OPENRPC_DATA_SECTION
    const char *type = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    if (type == NULL)
        type = "server";
    if (strcmp(type, "server") == 0)
        return cJSON_CreateRaw(lpac_openrpc_server_document_start);
    if (strcmp(type, "client") == 0)
        return cJSON_CreateRaw(lpac_openrpc_client_document_start);
    return rpc_error(ERR_INVALID_ARGUMENT, "Invalid type only accepts 'server' or 'client'");
#else
    return rpc_error(ERR_NOT_IMPLEMENTED, "The discover method is not implemented");
#endif
}

RPC_SPEC(rpc, lpac_version) = {
    .description = "Return the LPAc version",
    .tags = {"builtin", "browse"},
    .result = "string",
};

RPC_METHOD(rpc, lpac_version) { return cJSON_CreateString(LPAC_VERSION); }