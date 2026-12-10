#include "../driver.h"
#include "../rpc_core.h"
#include "../rpc_schema.h"
#include "driver/euicc-driver-loader.h"

#include <string.h>

static const char *rpc_duplex = "duplex-rpc";

RPC_SPEC(euicc, list_apdu_driver) = {
    .description = "List the available APDU driver names.",
    .tags = {"euicc", "driver", "browse"},
    .result = "DriverList",
};

RPC_METHOD(euicc, list_apdu_driver) {
    cJSON *names = cJSON_CreateArray();
    cJSON_AddItemToArray(names, cJSON_CreateString(rpc_duplex));
    euicc_driver_interface_add_to_list(names, DRIVER_APDU);
    return names;
}

RPC_SPEC(euicc, setup_apdu_driver) = {
    .description = "Configure the APDU driver to use the specified driver implementation.",
    .tags = {"euicc", "driver", "edit"},
    .params = {{.name = "apdu_driver", .type = "string", .required = true}},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to initialize the APDU driver."}},
};

RPC_METHOD(euicc, setup_apdu_driver) {
    const char *apdu_driver = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    if (apdu_driver == NULL || strcmp(apdu_driver, rpc_duplex) == 0) {
        ctx->euicc->apdu.interface = &rpc_apdu_interface;
        return NULL;
    }
    if (euicc_driver_init_http(apdu_driver) != EUICC_DRIVER_INIT_SUCCESS) {
        return rpc_error(ERR_OPERATION_FAILED, "Failed to initialize the APDU driver.");
    }
    ctx->euicc->apdu.interface = &euicc_driver_interface_apdu;
    return NULL;
}

RPC_SPEC(euicc, list_http_driver) = {
    .description = "List the available HTTP driver names.",
    .tags = {"euicc", "driver", "browse"},
    .result = "DriverList",
};

RPC_METHOD(euicc, list_http_driver) {
    cJSON *names = cJSON_CreateArray();
    cJSON_AddItemToArray(names, cJSON_CreateString(rpc_duplex));
    euicc_driver_interface_add_to_list(names, DRIVER_HTTP);
    return names;
}

RPC_SPEC(euicc, setup_http_driver) = {
    .description = "Configure the HTTP driver to use the specified driver implementation.",
    .tags = {"euicc", "driver", "edit"},
    .params = {{.name = "http_driver", .type = "string", .required = true}},
    .errors = {{.code = ERR_OPERATION_FAILED, .message = "Failed to initialize the HTTP driver."}},
};

RPC_METHOD(euicc, setup_http_driver) {
    const char *http_driver = cJSON_GetStringValue(cJSON_GetArrayItem(arguments, 0));
    if (http_driver == NULL || strcmp(http_driver, rpc_duplex) == 0) {
        ctx->euicc->http.interface = &rpc_http_interface;
        return NULL;
    }
    if (euicc_driver_init_http(http_driver) != EUICC_DRIVER_INIT_SUCCESS) {
        return rpc_error(ERR_OPERATION_FAILED, "Failed to initialize the HTTP driver.");
    }
    ctx->euicc->http.interface = &euicc_driver_interface_http;
    return NULL;
}