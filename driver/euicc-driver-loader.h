#pragma once

#include <euicc/interface.h>

#include <inttypes.h>
#include <stddef.h>

#if defined(_WIN32) && defined(LPAC_DRIVER_LOADER_DLL) && !defined(LPAC_DRIVER_LOADER_BUILD)
#    define LPAC_DRIVER_LOADER_API __declspec(dllimport)
#else
#    define LPAC_DRIVER_LOADER_API
#endif

LPAC_DRIVER_LOADER_API
extern struct euicc_apdu_interface euicc_driver_interface_apdu;
LPAC_DRIVER_LOADER_API
extern struct euicc_http_interface euicc_driver_interface_http;

LPAC_DRIVER_LOADER_API
int euicc_driver_list(int argc, char **argv);
LPAC_DRIVER_LOADER_API
int euicc_driver_init(const char *apdu_driver_name, const char *http_driver_name);
LPAC_DRIVER_LOADER_API
void euicc_driver_fini(void);

LPAC_DRIVER_LOADER_API
extern int euicc_driver_main_apdu(int argc, char **argv);
LPAC_DRIVER_LOADER_API
extern int euicc_driver_main_http(int argc, char **argv);
