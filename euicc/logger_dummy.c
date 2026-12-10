#include "logger.h"

inline void euicc_apdu_request_print(__attribute__((unused)) FILE *fp,
                                     __attribute__((unused)) const struct apdu_request *req,
                                     __attribute__((unused)) const uint32_t req_len) {}

inline void euicc_apdu_response_print(__attribute__((unused)) FILE *fp,
                                      __attribute__((unused)) const struct apdu_response *resp) {}

inline void euicc_apdu_unhandled_tag_print(__attribute__((unused)) FILE *fp,
                                           __attribute__((unused)) const struct euicc_derutil_node *node) {}

inline void euicc_http_request_print(__attribute__((unused)) FILE *fp, __attribute__((unused)) const char *url,
                                     __attribute__((unused)) const char *tx) {}

inline void euicc_http_response_print(__attribute__((unused)) FILE *fp, __attribute__((unused)) const uint32_t rcode,
                                      __attribute__((unused)) const char *rx) {}
