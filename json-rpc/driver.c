#include "driver.h"

#include "cjson_ex.h"
#include "euicc/interface.h"
#include "lpac/utils.h"
#include "rpc_core.h"
#include "rpc_schema.h"

#include <math.h>
#include <stdlib.h>

// region apdu interface

RPC_CALL(apdu_interface, connect) = {
    .summary = "Connect to the APDU reader",
    .description = "Open the host's APDU reader connection and report its status code.",
    .tags = {"apdu"},
    .result = {.name = "Result",
               .summary = "APDU connection status code",
               .description = "APDU reader status; negative values indicate errors.",
               .ref = "integer"},
};

static int apdu_interface_connect(struct euicc_ctx *ctx) {
    _cleanup_cjson_ cJSON *result = NULL;
    _cleanup_cjson_ cJSON *error = NULL;
    rpc_call(ctx->userdata, method_apdu_interface_connect, NULL, &result, &error);
    if (!cJSON_IsNumber(result) || error != NULL)
        return -1;
    return (int)cJSON_GetNumberValue(result);
}

RPC_CALL(apdu_interface, disconnect) = {
    .summary = "Disconnect from the APDU reader",
    .description = "Close the current APDU reader connection.",
    .tags = {"apdu"},
};

static void apdu_interface_disconnect(struct euicc_ctx *ctx) {
    rpc_call(ctx->userdata, method_apdu_interface_disconnect, NULL, NULL, NULL);
}

RPC_CALL(apdu_interface, logic_channel_open) = {
    .summary = "Open an APDU logical channel",
    .description = "Open an APDU logical channel and return its number.",
    .tags = {"apdu"},
    .params = {{.name = "applet_id",
                .ref = "HexadecimalEncoded",
                .summary = "Applet AID to select",
                .description = "Hexadecimal AID of the applet to select on this channel.",
                .required = true}},
    .result = {.name = "channel",
               .summary = "APDU logical-channel number",
               .description = "Opened logical-channel number; negative values indicate errors.",
               .ref = "integer"},
};

static int apdu_interface_logic_channel_open(struct euicc_ctx *ctx, const uint8_t *aid, const uint8_t aid_len) {
    _cleanup_cjson_ cJSON *applet_id = cJSON_CreateHexadecimalString(aid, aid_len);
    _cleanup_cjson_ cJSON *result = NULL;
    rpc_call(ctx->userdata, method_apdu_interface_logic_channel_open, applet_id, &result, NULL);
    const double channel = cJSON_GetNumberValue(result);
    if (!isfinite(channel) || channel < 0 || channel > 20)
        return -1; // invalid channel number
    return (int)channel;
}

RPC_CALL(apdu_interface, logic_channel_close) = {
    .summary = "Close an APDU logical channel",
    .description = "Close the specified logical channel on the APDU reader.",
    .tags = {"apdu"},
    .params = {{.name = "channel",
                .ref = "integer",
                .summary = "Logical-channel number to close",
                .description = "Channel number to close; it **MUST** be from 1 through 20.",
                .required = true}},
};

static void apdu_interface_logic_channel_close(struct euicc_ctx *ctx, const uint8_t channel) {
    _cleanup_cjson_ cJSON *request = cJSON_CreateNumber(channel);
    rpc_call(ctx->userdata, method_apdu_interface_logic_channel_close, request, NULL, NULL);
}

RPC_CALL(apdu_interface, transmit) = {
    .summary = "Transmit an APDU command",
    .description = "Send a command APDU to the reader and return its response.",
    .tags = {"apdu"},
    .params = {{.name = "apdu_command",
                .ref = "HexadecimalEncoded",
                .summary = "Command APDU",
                .description = "Command APDU encoded as hexadecimal.",
                .required = true}},
    .result = {.name = "apdu_response",
               .summary = "Response APDU",
               .description = "Response APDU encoded as hexadecimal.",
               .ref = "HexadecimalEncoded"},
};

static int apdu_interface_transmit(struct euicc_ctx *ctx, uint8_t **rx, uint32_t *rx_len, const uint8_t *tx,
                                   const uint32_t tx_len) {
    _cleanup_cjson_ cJSON *params = cJSON_CreateHexadecimalString(tx, tx_len);
    _cleanup_cjson_ cJSON *result = NULL;
    _cleanup_cjson_ cJSON *error = NULL;
    rpc_call(ctx->userdata, method_apdu_interface_transmit, params, &result, &error);
    if (error != NULL)
        return -1;
    return cJSON_GetHexadecimalString(result, rx, rx_len);
}

struct euicc_apdu_interface rpc_apdu_interface = {
    /** apdu_interface.connect() -> void */
    .connect = apdu_interface_connect,
    /** apdu_interface.disconnect() -> void */
    .disconnect = apdu_interface_disconnect,
    /** apdu_interface.logic_channel_open(aid_bytes) -> channel */
    .logic_channel_open = apdu_interface_logic_channel_open,
    /** apdu_interface.logic_channel_close(channel) -> void */
    .logic_channel_close = apdu_interface_logic_channel_close,
    /** apdu_interface.transmit(apdu_command_bytes) -> apdu_response_bytes */
    .transmit = apdu_interface_transmit,
};

// endregion

// region http interface

RPC_CALL(http_interface, transmit) = {
    .summary = "Send an HTTP request",
    .description = "Forward an HTTP request through the host interface and return its response.",
    .tags = {"http"},
    .params = {{.name = "request",
                .summary = "HTTP request",
                .description = "Request URL, method, headers, and hexadecimal-encoded body.",
                .ref = "HTTPRequest",
                .required = true}},
    .result = {.name = "response",
               .summary = "HTTP response",
               .description = "HTTP status and response body returned by the host.",
               .ref = "HTTPResponse"},
};

static int http_interface_transmit(struct euicc_ctx *ctx, const char *url, uint32_t *rcode, uint8_t **rx,
                                   uint32_t *rx_len, const uint8_t *tx, uint32_t tx_len, const char **headers) {
    // clang-format off
    _cleanup_cjson_ cJSON *request = cJSON_CreateObjectVa(
        JSON_TYPE_STR, "url", url,
        JSON_TYPE_STR, "method", "POST",
        JSON_TYPE_SAR, "headers", headers,
        JSON_TYPE_ANY, "body", cJSON_CreateHexadecimalString(tx, tx_len),
        JSON_TYPE_END);
    // clang-format on
    _cleanup_cjson_ cJSON *result = NULL;
    _cleanup_cjson_ cJSON *error = NULL;
    rpc_call(ctx->userdata, method_http_interface_transmit, request, &result, &error);
    if (!cJSON_IsObject(result) || error != NULL)
        return -1;
    *rcode = (uint32_t)cJSON_GetNumberValue(cJSON_GetObjectItem(result, "status"));
    return cJSON_GetHexadecimalString(cJSON_GetObjectItem(result, "body"), rx, rx_len);
}

struct euicc_http_interface rpc_http_interface = {
    /** http_interface.transmit({ url, method, body, headers }) -> ({ status, body }) */
    .transmit = http_interface_transmit,
};

// endregion