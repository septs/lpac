#include "applet.h"

#include "driver.h"
#include "driver/euicc-driver-loader.h"
#include <string.h>

#define RPC_DRV LPAC_BUILD_RPC_DRIVER_NAME

static int put_environment(const cJSON *environment) {
    if (environment == NULL || cJSON_IsNull(environment))
        return 0;
    if (!cJSON_IsObject(environment))
        return -1;
    cJSON *item;
    cJSON_ArrayForEach(item, environment) {
        if (!cJSON_IsString(item))
            return -1;
        if (item->string == NULL || item->valuestring == NULL)
            return -1;
    }
    cJSON_ArrayForEach(item, environment) {
        const char *name = item->string;
        const char *value = item->valuestring;
#ifdef _WIN32
        _putenv_s(name, value);
#else
        setenv(name, value, /* overwrite = */ true);
#endif
    }
    return 0;
}

RPC_SPEC(euicc, list_apdu_driver) = {
    .summary = "List available APDU drivers",
    .description = "List APDU driver implementations available to this process.",
    .tags = {"euicc", "driver", "browse"},
    .result = {.name = "apdu_driver_names",
               .summary = "Available APDU driver names",
               .description = "Names of available APDU driver implementations.",
               .ref = "string[]"},
};

RPC_METHOD(euicc, list_apdu_driver) {
    cJSON *names = cJSON_CreateArray();
    cJSON_AddItemToArray(names, cJSON_CreateString(RPC_DRV));
    euicc_driver_interface_add_to_list(names, DRIVER_APDU);
    return names;
}

RPC_SPEC(euicc, set_apdu_driver) = {
    .summary = "Configure the APDU driver",
    .description = "Select the APDU driver for eUICC communication; '" RPC_DRV "' selects the JSON-RPC interface.",
    .tags = {"euicc", "driver", "edit"},
    .params = {{.name = "name",
                .ref = "string",
                .summary = "APDU driver name",
                .description = "Driver name, or '" RPC_DRV "' for the JSON-RPC interface.",
                .required = true},
               {.name = "environ",
                .ref = "object",
                .summary = "Driver environment variables",
                .description = "**OPTIONAL** object of environment-variable names and string values.",
                .required = false}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "The 'environ' MUST be an object with string values."},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to initialize the APDU driver."}},
};

RPC_METHOD(euicc, set_apdu_driver) {
    const char *name = cJSON_GetArgumentString(0);
    const cJSON *environment = cJSON_GetArgument(1);
    if (name == NULL || strcmp(name, RPC_DRV) == 0) {
        ctx->euicc->apdu.interface = &rpc_apdu_interface;
        return NULL;
    }
    if (put_environment(environment) < 0)
        return rpc_error(ERR_INVALID_ARGUMENT, "The 'environ' MUST be an object with string values.");
    if (euicc_driver_init_http(name) != EUICC_DRIVER_INIT_SUCCESS)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to initialize the APDU driver.");
    ctx->euicc->apdu.interface = &euicc_driver_interface_apdu;
    return NULL;
}

RPC_SPEC(euicc, list_http_driver) = {
    .summary = "List available HTTP drivers",
    .description = "List HTTP driver implementations available to this process.",
    .tags = {"euicc", "driver", "browse"},
    .result = {.name = "http_driver_names",
               .summary = "Available HTTP driver names",
               .description = "Names of available HTTP driver implementations.",
               .ref = "string[]"},
};

RPC_METHOD(euicc, list_http_driver) {
    cJSON *names = cJSON_CreateArray();
    cJSON_AddItemToArray(names, cJSON_CreateString(RPC_DRV));
    euicc_driver_interface_add_to_list(names, DRIVER_HTTP);
    return names;
}

RPC_SPEC(euicc, set_http_driver) = {
    .summary = "Configure the HTTP driver",
    .description = "Select the HTTP driver for provisioning; '" RPC_DRV "' selects the JSON-RPC interface.",
    .tags = {"euicc", "driver", "edit"},
    .params = {{.name = "name",
                .ref = "string",
                .summary = "HTTP driver name",
                .description = "Driver name, or '" RPC_DRV "' for the JSON-RPC interface.",
                .required = true},
               {.name = "environ",
                .ref = "object",
                .summary = "Driver environment variables",
                .description = "**OPTIONAL** object of environment-variable names and string values.",
                .required = false}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "The 'environ' MUST be an object with string values."},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to initialize the HTTP driver."}},
};

RPC_METHOD(euicc, set_http_driver) {
    const char *name = cJSON_GetArgumentString(0);
    const cJSON *environment = cJSON_GetArgument(1);
    if (name == NULL || strcmp(name, RPC_DRV) == 0) {
        ctx->euicc->http.interface = &rpc_http_interface;
        return NULL;
    }
    if (put_environment(environment) < 0)
        return rpc_error(ERR_INVALID_ARGUMENT, "The 'environ' MUST be an object with string values.");
    if (euicc_driver_init_http(name) != EUICC_DRIVER_INIT_SUCCESS)
        return rpc_error(ERR_OPERATION_FAILED, "Failed to initialize the HTTP driver.");
    ctx->euicc->http.interface = &euicc_driver_interface_http;
    return NULL;
}
