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
    .description = "Connect to Reader",
    .tags = {"apdu"},
    .result = "Result",
};

static int apdu_interface_connect(struct euicc_ctx *ctx) {
    _cleanup_cjson_ cJSON *result = NULL;
    rpc_send_request(ctx->userdata, method_apdu_interface_connect, NULL, &result, NULL);
    if (!cJSON_IsNumber(result))
        return -1;
    return (int)cJSON_GetNumberValue(result);
}

RPC_CALL(apdu_interface, disconnect) = {
    .description = "Disconnect from Reader",
    .tags = {"apdu"},
};

static void apdu_interface_disconnect(struct euicc_ctx *ctx) {
    rpc_send_request(ctx->userdata, method_apdu_interface_disconnect, NULL, NULL, NULL);
}

RPC_CALL(apdu_interface, logic_channel_open) = {
    .description = "Open logic channel",
    .tags = {"apdu"},
    .params = {{.name = "applet_id", .type = "AppletID", .required = true}},
    .result = "Channel",
};

static int apdu_interface_logic_channel_open(struct euicc_ctx *ctx, const uint8_t *aid, const uint8_t aid_len) {
    _cleanup_cjson_ cJSON *applet_id = cJSON_CreateHexadecimalString(aid, aid_len);
    _cleanup_cjson_ cJSON *result = NULL;
    rpc_send_request(ctx->userdata, method_apdu_interface_logic_channel_open, applet_id, &result, NULL);
    const double channel = cJSON_GetNumberValue(result);
    if (isnan(channel) || channel < 0 || channel > 20)
        return -1; // invalid channel number
    return (int)channel;
}

RPC_CALL(apdu_interface, logic_channel_close) = {
    .description = "Close logic channel",
    .tags = {"apdu"},
    .params = {{.name = "channel", .type = "Channel", .required = true}},
};

static void apdu_interface_logic_channel_close(struct euicc_ctx *ctx, const uint8_t channel) {
    _cleanup_cjson_ cJSON *request = cJSON_CreateNumber(channel);
    rpc_send_request(ctx->userdata, method_apdu_interface_logic_channel_close, request, NULL, NULL);
}

RPC_CALL(apdu_interface, transmit) = {
    .description = "Transmit APDU command",
    .tags = {"apdu"},
    .params = {{.name = "apdu_command", .type = "HexadecimalEncoded", .required = true}},
    .result = "HexadecimalEncoded",
};

static int apdu_interface_transmit(struct euicc_ctx *ctx, uint8_t **rx, uint32_t *rx_len, const uint8_t *tx,
                                   const uint32_t tx_len) {
    _cleanup_cjson_ cJSON *params = cJSON_CreateHexadecimalString(tx, tx_len);
    _cleanup_cjson_ cJSON *result = NULL;
    rpc_send_request(ctx->userdata, method_apdu_interface_transmit, params, &result, NULL);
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
    .description = "Send HTTP Request",
    .tags = {"http"},
    .params = {{.name = "request", .type = "HTTPRequest", .required = true}},
    .result = "HTTPResponse",
};

static cJSON *make_http_request(const char *url, const uint8_t *tx, const uint32_t tx_len, const char **headers) {
    cJSON *request = cJSON_CreateObject();
    cJSON_AddStringToObject(request, "url", url);
    cJSON_AddStringToObject(request, "method", "POST");
    cJSON_AddItemToObject(request, "headers", cJSON_ToStringArray(headers));
    cJSON_AddItemToObject(request, "body", cJSON_CreateHexadecimalString(tx, tx_len));
    return request;
}

static int http_interface_transmit(struct euicc_ctx *ctx, const char *url, uint32_t *rcode, uint8_t **rx,
                                   uint32_t *rx_len, const uint8_t *tx, uint32_t tx_len, const char **headers) {
    _cleanup_cjson_ cJSON *request = make_http_request(url, tx, tx_len, headers);
    _cleanup_cjson_ cJSON *result = NULL;
    rpc_send_request(ctx->userdata, method_http_interface_transmit, request, &result, NULL);
    if (!cJSON_IsObject(result))
        return -1;
    *rcode = (uint32_t)cJSON_GetNumberValue(cJSON_GetObjectItem(result, "status"));
    _cleanup_free_ const cJSON *data = cJSON_GetObjectItem(result, "body");
    return cJSON_GetHexadecimalString(data, rx, rx_len);
}

struct euicc_http_interface rpc_http_interface = {
    /** http_interface.transmit({ url, method, body, headers }) -> ({ status, body }) */
    .transmit = http_interface_transmit,
};

// endregion