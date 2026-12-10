#include "applet.h"
#include "lpac/utils.h"

#include "rpc/discover.h"
#include "rpc/serve.h"

static const struct applet_entry *applets[] = {
    &applet_serve,
    &applet_discover,
    NULL,
};

static int applet_main(const int argc, char **argv) { return applet_entry(argc, argv, applets); }

struct applet_entry applet_rpc = {
    .name = "rpc",
    .main = applet_main,
};
