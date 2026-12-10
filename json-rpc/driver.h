#pragma once

#include "euicc/interface.h"

#include <stdbool.h>

extern bool rpc_apdu_managed;

extern struct euicc_apdu_interface rpc_apdu_interface;

extern bool setup_terminal_capabilities(struct euicc_ctx *ctx);

extern struct euicc_http_interface rpc_http_interface;