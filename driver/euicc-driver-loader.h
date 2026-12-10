#pragma once
#include "driver.h"
#include <cjson-ext/cJSON_ex.h>
#include <euicc/interface.h>

extern struct euicc_apdu_interface euicc_driver_interface_apdu;
extern struct euicc_http_interface euicc_driver_interface_http;

enum euicc_driver_init_result {
    EUICC_DRIVER_INIT_SUCCESS = 0,
    EUICC_DRIVER_INIT_NO_DRIVER,
    EUICC_DRIVER_INIT_FAILED,
};

int euicc_driver_list(int argc, char **argv);
enum euicc_driver_init_result euicc_driver_init_apdu(const char *apdu_driver_name);
enum euicc_driver_init_result euicc_driver_init_http(const char *http_driver_name);
void euicc_driver_fini(void);

void euicc_driver_interface_add_to_list(cJSON *names, enum euicc_driver_type type);

extern int euicc_driver_main_apdu(int argc, char **argv);
extern int euicc_driver_main_http(int argc, char **argv);
