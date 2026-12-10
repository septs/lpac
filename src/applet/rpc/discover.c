#include "applet.h"
#include "lpac/utils.h"
#include "rpc_core.h"

#include <stdio.h>

static int applet_main(const int argc, char **argv) {
    if (argc < 2) {
        printf("Usage: %s [server|client]\n", argv[0]);
        return 0;
    }
    _cleanup_free_ rpc_ctx *ctx = malloc(sizeof(rpc_ctx));
    const cJSON *request = make_request_obj(
        /* id = */ cJSON_CreateNumber(-1),
        /* method = */ "rpc.discover",
        /* params = */ cJSON_CreateString(argv[1]));
    _cleanup_cjson_ cJSON *response = NULL;
    rpc_dispatch(ctx, request, &response);
    const cJSON *result = cJSON_GetObjectItem(response, "result");
    const cJSON *error = cJSON_GetObjectItem(response, "error");
    fputs(cJSON_PrintUnformatted(result != NULL ? result : error), stdout);
    fputc('\n', stdout);
    fflush(stdout);
    return 0;
}

struct applet_entry applet_discover = {
    .name = "discover",
    .main = applet_main,
};
