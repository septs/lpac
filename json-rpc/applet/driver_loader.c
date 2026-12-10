#include "applet.h"

#include "driver.h"
#include "driver/euicc-driver-loader.h"
#include <string.h>

#define RPC_DRV LPAC_BUILD_RPC_DRIVER_NAME

static enum euicc_driver_type parse_driver_type(const char *type) {
    if (type == NULL)
        return DRIVER_UNDEFINED;
    if (strcmp(type, "apdu") == 0)
        return DRIVER_APDU;
    if (strcmp(type, "http") == 0)
        return DRIVER_HTTP;
    return DRIVER_UNDEFINED;
}

RPC_SPEC(driver_loader, list_driver, {
    .summary = "List available APDU/HTTP drivers",
    .description = "List APDU driver implementations available to this process.",
    .tags = {"driver"},
    .params = {{.name = "driver_type",
                .ref = "string",
                .summary = "The driver type",
                .description = "The driver type only accepts 'apdu' or 'http'",
                .required = true}},
    .result = {.name = "driver_names",
               .summary = "Available APDU/HTTP driver names",
               .description = "Names of available APDU/HTTP driver implementations.",
               .ref = "string[]"},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "The 'type' MUST be a 'apdu' or 'http'"}},
});

RPC_METHOD(driver_loader, list_driver) {
    const enum euicc_driver_type driver_type = parse_driver_type(cJSON_GetArgumentString(0));
    if (driver_type == DRIVER_UNDEFINED)
        return rpc_error(ERR_INVALID_ARGUMENT, "The 'type' MUST be a 'apdu' or 'http'");
    cJSON *names = cJSON_CreateArray();
    cJSON_AddItemToArray(names, cJSON_CreateString(RPC_DRV));
    euicc_driver_interface_add_to_list(names, driver_type);
    return names;
}

RPC_SPEC(driver_loader, set_driver, {
    .summary = "Configure the APDU/HTTP driver",
    .description = "Select the APDU/HTTP driver for eUICC communication; '" RPC_DRV "' selects the JSON-RPC interface.",
    .tags = {"driver"},
    .params = {{.name = "driver_type",
                .ref = "string",
                .summary = "The driver type",
                .description = "The driver type only accepts 'apdu' or 'http'",
                .required = true},
               {.name = "driver_name",
                .ref = "string",
                .summary = "APDU/HTTP driver name",
                .description = "Driver name, or '" RPC_DRV "' for the JSON-RPC interface.",
                .required = true}},
    .errors = {{.code = ERR_INVALID_FORMAT, .message = "The 'driver_type' MUST be a 'apdu' or 'http'"},
               {.code = ERR_INVALID_VALUE, .message = "The 'driver_name' MUST be a string"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to initialize the APDU/HTTP driver."}},
});

RPC_METHOD(driver_loader, set_driver) {
    const enum euicc_driver_type driver_type = parse_driver_type(cJSON_GetArgumentString(0));
    const char *driver_name = cJSON_GetArgumentString(1);
    if (driver_type == DRIVER_UNDEFINED)
        goto err;
    if (driver_name == NULL)
        return rpc_error(ERR_INVALID_VALUE, "The 'driver_name' MUST be a string");
    if (driver_type == DRIVER_APDU) {
        if (strcmp(driver_name, RPC_DRV) == 0) {
            ctx->euicc->apdu.interface = &rpc_apdu_interface;
        } else if (euicc_driver_init_apdu(driver_name) == EUICC_DRIVER_INIT_SUCCESS) {
            ctx->euicc->apdu.interface = &euicc_driver_interface_apdu;
        } else {
            return rpc_error(ERR_OPERATION_FAILED, "Failed to initialize the APDU driver.");
        }
        return NULL;
    }
    if (driver_type == DRIVER_HTTP) {
        if (strcmp(driver_name, RPC_DRV) == 0) {
            ctx->euicc->http.interface = &rpc_http_interface;
        } else if (euicc_driver_init_http(driver_name) == EUICC_DRIVER_INIT_SUCCESS) {
            ctx->euicc->http.interface = &euicc_driver_interface_http;
        } else {
            return rpc_error(ERR_OPERATION_FAILED, "Failed to initialize the HTTP driver.");
        }
        return NULL;
    }
err:
    return rpc_error(ERR_INVALID_ARGUMENT, "The 'driver_type' MUST be a 'apdu' or 'http'");
}

RPC_SPEC(driver_loader, set_environ, {
    .summary = "Configure the environment",
    .description = "Set the environment variables for the process.",
    .tags = {"driver"},
    .params = {{.name = "environment",
                .summary = "Environment variables",
                .description = "Environment variables to set.",
                .ref = "object"}},
    .errors = {{.code = ERR_INVALID_ARGUMENT, .message = "The 'environ' MUST be an object with string values"},
               {.code = ERR_INVALID_FORMAT, .message = "The 'environ' MUST be an object with 'LPAC_' prefixed keys"},
               {.code = ERR_OPERATION_FAILED, .message = "Failed to set environment variable"}},
});

RPC_METHOD(driver_loader, set_environ) {
    const cJSON *environment = cJSON_GetArgument(0);
    cJSON *item;
    cJSON_ArrayForEach(item, environment) {
        if (!cJSON_IsString(item) || item->string == NULL || item->valuestring == NULL)
            return rpc_error(ERR_INVALID_ARGUMENT, "The 'environ' MUST be an object with value strings");
        if (strncmp(item->string, "LPAC_", 5) != 0)
            return rpc_error(ERR_INVALID_FORMAT, "The 'environ' MUST be an object with 'LPAC_' prefixed keys");
    }
    cJSON_ArrayForEach(item, environment) {
        const char *name = item->string;
        const char *value = item->valuestring;
        int ret;
#ifdef _WIN32
        ret = _putenv_s(name, value);
#else
        ret = setenv(name, value, /* overwrite = */ true);
#endif
        if (ret != 0)
            return rpc_error(ERR_OPERATION_FAILED, "Failed to set environment variable");
    }
    return NULL;
}
