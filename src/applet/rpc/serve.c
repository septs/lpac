#include "applet.h"
#include "lpac/utils.h"
#include "main.h"

#include <driver.h>
#include <rpc_core.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static bool stdio_input_closed;

static ssize_t read_stdin_line(char **line, size_t *capacity) {
    if (isatty(fileno(stdin))) {
        if (fputs("> ", stderr) == EOF || fflush(stderr) == EOF)
            return -1;
    }
    return getline(line, capacity, stdin);
}

static int write_message(const cJSON *message) {
    _cleanup_cjson_free_ char *formatted = cJSON_PrintUnformatted(message);
    if (!formatted)
        return -1;
    const int ret = fprintf(stdout, "%s\n", formatted);
    return ret == EOF || fflush(stdout) == EOF ? -1 : 0;
}

static int stdio_send_request(rpc_ctx *ctx, cJSON *request, cJSON **response, void *userdata) {
    (void)userdata;
    if (!ctx || !request || stdio_input_closed)
        return -1;
    if (response)
        *response = NULL;
    if (write_message(request) != 0)
        return -1;
    if (!response)
        return 0;

    const cJSON *request_id = cJSON_GetObjectItem(request, "id");
    if (!request_id)
        return -1;

    char *line = NULL;
    size_t capacity = 0;
    ssize_t line_length;
    while ((line_length = read_stdin_line(&line, &capacity)) >= 0) {
        cJSON *message = cJSON_ParseWithLength(line, (size_t)line_length);
        if (!message) {
            cJSON *parse_error = make_response_object(NULL, RPC_ERR_PARSING_FAILED);
            const int write_result = parse_error ? write_message(parse_error) : -1;
            cJSON_Delete(parse_error);
            if (write_result != 0)
                break;
            continue;
        }

        if (is_rpc_response(message)) {
            if (cJSON_Compare(request_id, cJSON_GetObjectItem(message, "id"), true)) {
                *response = message;
                free(line);
                return 0;
            }
        } else {
            cJSON *reply = rpc_execute_request(ctx, message);
            if (reply && write_message(reply) != 0) {
                cJSON_Delete(reply);
                cJSON_Delete(message);
                break;
            }
            cJSON_Delete(reply);
        }
        cJSON_Delete(message);
    }

    free(line);
    return -1;
}

static int stdio_server(rpc_ctx *ctx) {
    char *line = NULL;
    size_t capacity = 0;
    ssize_t line_length;
    int ret = 0;
    while ((line_length = read_stdin_line(&line, &capacity)) >= 0) {
        cJSON *message = cJSON_ParseWithLength(line, (size_t)line_length);
        cJSON *response = rpc_execute_request(ctx, message);
        if (response && write_message(response) != 0) {
            cJSON_Delete(response);
            cJSON_Delete(message);
            ret = -1;
            break;
        }
        cJSON_Delete(response);
        cJSON_Delete(message);
    }
    free(line);
    if (ferror(stdin))
        ret = -1;
    stdio_input_closed = true;
    return ret;
}

static int applet_main(__attribute__((unused)) const int argc, __attribute__((unused)) char **argv) {
    rpc_ctx *ctx = malloc(sizeof(rpc_ctx));
    if (!ctx)
        return -1;
    ctx->euicc = &euicc_ctx;
    ctx->on_send_request = stdio_send_request;
    ctx->userdata = NULL;
    euicc_ctx.apdu.interface = &rpc_apdu_interface;
    euicc_ctx.http.interface = &rpc_http_interface;
    euicc_ctx.userdata = ctx;
    return stdio_server(ctx);
}

struct applet_entry applet_serve = {
    .name = "serve",
    .main = applet_main,
};
