#include "driver.h"

#include "cjson_ex.h"
#include "euicc/interface.h"
#include "lpac/utils.h"
#include "rpc_core.h"
#include "rpc_schema.h"

#include <math.h>
#include <stdlib.h>

// region managed apdu utility functions

/** GlobalPlatform Card Specification, Clause 11.1.4 Class Byte Coding */
static uint8_t set_channel_to_cla(const uint8_t cla, const uint8_t channel) {
    if (channel < 4) // b7 = 0 indicates the first interindustry class byte coding
        return (cla & 0x9C) | channel;
    if (channel < 20) // b7 = 1 indicates the further interindustry class byte coding
        return (cla & 0xB0) | 0x40 | (channel - 4);
    return cla;
}

static int __attribute__((nonnull)) apdu_interface_transmit(struct euicc_ctx *ctx, uint8_t **rx, uint32_t *rx_len,
                                                            const uint8_t *tx, uint32_t tx_len);

static bool __attribute__((nonnull)) is_ok(const uint8_t *rx, const uint32_t rx_len) {
    // SW = 9000; processed normally with no errors
    return rx_len >= 2 && rx[rx_len - 2] == 0x90 && rx[rx_len - 1] == 0x00;
}

/** GlobalPlatform Card Specification, Clause 11.7 MANAGE CHANNEL Command */
static bool __attribute__((nonnull)) logical_channel_open(struct euicc_ctx *ctx, uint8_t *channel) {
    const uint8_t tx[] = {0x00, 0x70, 0x00, 0x00, 0x01};
    _cleanup_free_ uint8_t *rx = NULL;
    uint32_t rx_len = 0;
    apdu_interface_transmit(ctx, &rx, &rx_len, tx, sizeof(tx));
    if (rx_len == 3 && is_ok(rx, rx_len)) {
        *channel = rx[0];
        return true;
    }
    return false;
}

/** GlobalPlatform Card Specification, Clause 11.7 MANAGE CHANNEL Command */
static bool __attribute__((nonnull)) logical_channel_close(struct euicc_ctx *ctx, const uint8_t channel) {
    const uint8_t tx[] = {0x00, 0x70, 0x80, channel, 0x00};
    _cleanup_free_ uint8_t *rx = NULL;
    uint32_t rx_len = 0;
    apdu_interface_transmit(ctx, &rx, &rx_len, tx, sizeof(tx));
    return is_ok(rx, rx_len);
}

/** GlobalPlatform Card Specification, Clause 11.9 SELECT Command */
static bool __attribute__((nonnull)) select_applet_id(struct euicc_ctx *ctx, const uint8_t channel, const uint8_t *aid,
                                                      const uint32_t aid_len) {
    uint8_t tx[16 + 5] = {set_channel_to_cla(0x00, channel), 0xA4, 0x04, 0x00, (uint8_t)aid_len};
    memcpy(tx + 5, aid, aid_len);
    _cleanup_free_ uint8_t *rx = NULL;
    uint32_t rx_len = 0;
    apdu_interface_transmit(ctx, &rx, &rx_len, tx, 5 + aid_len);
    if (rx_len < 2)
        return false;
    return is_ok(rx, rx_len) || rx[rx_len - 2] == 0x61;
}

// endregion

// region apdu interface

bool rpc_apdu_managed = false;

RPC_CALL(apdu_interface, connect, {
    .summary = "Connect to the APDU reader",
    .description = "Open the host's APDU reader connection; if no error, the connection is established.",
    .tags = {"apdu"},
});

static int apdu_interface_connect(struct euicc_ctx *ctx) {
    if (rpc_apdu_managed)
        return 0;
    _cleanup_cjson_ cJSON *result = rpc_call(ctx->userdata, method_apdu_interface_connect, NULL);
    return rpc_is_error_object(result) ? -1 : 0;
}

RPC_CALL(apdu_interface, disconnect, {
    .summary = "Disconnect from the APDU reader",
    .description = "Close the current APDU reader connection",
    .tags = {"apdu"},
});

static void apdu_interface_disconnect(struct euicc_ctx *ctx) {
    if (rpc_apdu_managed)
        return;
    rpc_call(ctx->userdata, method_apdu_interface_disconnect, NULL);
}

RPC_CALL(apdu_interface, logic_channel_open, {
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
});

static int apdu_interface_logic_channel_open(struct euicc_ctx *ctx, const uint8_t *aid, const uint8_t aid_len) {
    if (rpc_apdu_managed) {
        uint8_t channel = 0;
        if (!logical_channel_open(ctx, &channel))
            return -1;
        if (select_applet_id(ctx, channel, aid, aid_len))
            return channel;
        logical_channel_close(ctx, channel);
        return -1;
    }
    _cleanup_cjson_ cJSON *applet_id = cJSON_CreateHexadecimalString(aid, aid_len);
    _cleanup_cjson_ cJSON *result = rpc_call(ctx->userdata, method_apdu_interface_logic_channel_open, applet_id);
    const int32_t channel_number = cJSON_GetInt32Value(result, -1);
    if (channel_number < 1 || channel_number > 20)
        return -1; // invalid channel number
    return channel_number;
}

RPC_CALL(apdu_interface, logic_channel_close, {
    .summary = "Close an APDU logical channel",
    .description = "Close the specified logical channel on the APDU reader.",
    .tags = {"apdu"},
    .params = {{.name = "channel",
                .ref = "integer",
                .summary = "Logical-channel number to close",
                .description = "Channel number to close; it **MUST** be from 1 through 20.",
                .required = true}},
});

static void apdu_interface_logic_channel_close(struct euicc_ctx *ctx, const uint8_t channel) {
    if (rpc_apdu_managed) {
        logical_channel_close(ctx, channel);
        return;
    }
    _cleanup_cjson_ cJSON *request = cJSON_CreateNumber(channel);
    rpc_call(ctx->userdata, method_apdu_interface_logic_channel_close, request);
}

RPC_CALL(apdu_interface, transmit, {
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
});

static int apdu_interface_transmit(struct euicc_ctx *ctx, uint8_t **rx, uint32_t *rx_len, const uint8_t *tx,
                                   const uint32_t tx_len) {
    _cleanup_cjson_ cJSON *params = cJSON_CreateHexadecimalString(tx, tx_len);
    _cleanup_cjson_ cJSON *result = rpc_call(ctx->userdata, method_apdu_interface_transmit, params);
    if (rpc_is_error_object(result))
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

// region setup terminal capabilities

bool setup_terminal_capabilities(struct euicc_ctx *ctx) {
    if (ctx == NULL || ctx->apdu.interface == NULL)
        return false;
    const uint8_t tx[] = {
        0x80, 0xAA, 0x00, 0x00, 0x0A, // APDU Header
        0xA9, 0x08,                   // Terminal capabilities
        0x81, 0x00,                   // Extended logical channels terminal support
        0x82, 0x01, 0x01,             // UICC-CLF interface according to ETSI TS 102 613
        0x83, 0x01, 0x07              // LUId + LPDd + LDSd
    };
    uint8_t *rx = NULL;
    uint32_t rx_len = 0;
    apdu_interface_transmit(ctx, &rx, &rx_len, tx, sizeof(tx));
    return is_ok(rx, rx_len);
}

// endregion

// region http interface

RPC_CALL(http_interface, transmit, {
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
});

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
    _cleanup_cjson_ cJSON *result = rpc_call(ctx->userdata, method_http_interface_transmit, request);
    if (rpc_is_error_object(result))
        return -1;
    const cJSON *statusCode = cJSON_GetObjectItem(result, "status");
    const cJSON *responseBody = cJSON_GetObjectItem(result, "body");
    if (!(cJSON_IsNumber(statusCode) && cJSON_IsString(responseBody)))
        return -1;
    *rcode = (uint32_t)cJSON_GetInt32Value(statusCode, 500);
    return cJSON_GetHexadecimalString(responseBody, rx, rx_len);
}

struct euicc_http_interface rpc_http_interface = {
    /** http_interface.transmit({ url, method, body, headers }) -> ({ status, body }) */
    .transmit = http_interface_transmit,
};

// endregion