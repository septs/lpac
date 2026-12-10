#include "applet.h"

#include "euicc/base64.h"
#include "euicc/derutil.h"
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

static void extract_certificate(const char *b64_response, cJSON **euicc_certificate, cJSON **eum_certificate);

RPC_SPEC(euicc, get_certificate, {
    .summary = "Retrieve provisioning certificates",
    .description = "Return available eUICC, EUM, and server certificates for this download; unavailable certificates "
                   "are null.",
    .result = {.name = "certificate",
               .summary = "eUICC and provisioning certificates",
               .description = "eUICC, EUM, and provisioning-server certificates available at this stage.",
               .ref = "Certificate"},
});

RPC_METHOD(euicc, get_certificate) {
    /*
     * Query during the download flow as each certificate becomes available:
     * after es9p.initiate_authentication for DPauth, after es10b.authenticate_server for EUICC/EUM,
     * and after es9p.authenticate_client (before es10b.prepare_download) for DPpb.
     * Certificates whose source data is not available yet are returned as null.
     */
    const struct es10b_authenticate_server_param *server_param = ctx->euicc->http._internal.authenticate_server_param;
    const struct es10b_prepare_download_param *download_param = ctx->euicc->http._internal.prepare_download_param;
    cJSON *euicc_certificate = NULL;
    cJSON *eum_certificate = NULL;
    extract_certificate(ctx->euicc->http._internal.b64_authenticate_server_response, &euicc_certificate,
                        &eum_certificate);
    // clang-format off
    return cJSON_CreateObjectVa(
        JSON_TYPE_STR, "CERT.DPauth.ECDSA", server_param ? server_param->b64_serverCertificate : NULL,
        JSON_TYPE_STR, "CERT.DPpb.ECDSA", download_param ? download_param->b64_smdpCertificate : NULL,
        JSON_TYPE_ANY, "CERT.EUICC.ECDSA", euicc_certificate,
        JSON_TYPE_ANY, "CERT.EUM.ECDSA", eum_certificate,
        JSON_TYPE_END);
    // clang-format on
}

static void extract_certificate(const char *b64_response, cJSON **euicc_certificate, cJSON **eum_certificate) {
    *euicc_certificate = NULL;
    *eum_certificate = NULL;
    if (b64_response == NULL)
        return;
    struct euicc_derutil_node n_response, n_responseOk, n_euiccSigned1, n_euiccSignature1, n_euiccCertificate,
        n_eumCertificate;
    memset(&n_response, 0, sizeof(n_response));
    memset(&n_responseOk, 0, sizeof(n_responseOk));
    memset(&n_euiccSigned1, 0, sizeof(n_euiccSigned1));
    memset(&n_euiccSignature1, 0, sizeof(n_euiccSignature1));
    memset(&n_euiccCertificate, 0, sizeof(n_euiccCertificate));
    memset(&n_eumCertificate, 0, sizeof(n_eumCertificate));
    const int response_size = euicc_base64_decode_len(b64_response);
    if (response_size <= 0)
        return;
    _cleanup_free_ uint8_t *response = malloc((size_t)response_size);
    if (response == NULL)
        return;
    const int response_len = euicc_base64_decode(response, b64_response);
    if (response_len < 0)
        return;
    int ret = euicc_derutil_unpack_find_tag(&n_response, 0xBF38, response, (uint32_t)response_len);
    if (ret < 0)
        return;
    ret = euicc_derutil_unpack_first(&n_responseOk, n_response.value, n_response.length);
    if (ret < 0 || n_responseOk.tag != 0xA0)
        return;
    ret = euicc_derutil_unpack_first(&n_euiccSigned1, n_responseOk.value, n_responseOk.length);
    if (ret < 0 || n_euiccSigned1.tag != 0x30)
        return;
    ret = euicc_derutil_unpack_next(&n_euiccSignature1, &n_euiccSigned1, n_responseOk.value, n_responseOk.length);
    if (ret < 0 || n_euiccSignature1.tag != 0x5F37)
        return;
    ret = euicc_derutil_unpack_next(&n_euiccCertificate, &n_euiccSignature1, n_responseOk.value, n_responseOk.length);
    if (ret < 0 || n_euiccCertificate.tag != 0x30)
        return;
    ret = euicc_derutil_unpack_next(&n_eumCertificate, &n_euiccCertificate, n_responseOk.value, n_responseOk.length);
    if (ret < 0 || n_eumCertificate.tag != 0x30)
        return;
    _cleanup_free_ uint8_t *buf_euicc = NULL;
    uint32_t buf_euicc_len = 0;
    _cleanup_free_ uint8_t *buf_eum = NULL;
    uint32_t buf_eum_len = 0;
    if (euicc_derutil_pack_alloc(&buf_euicc, &buf_euicc_len, &n_euiccCertificate) < 0)
        return;
    if (euicc_derutil_pack_alloc(&buf_eum, &buf_eum_len, &n_eumCertificate) < 0)
        return;
    *euicc_certificate = cJSON_CreateBase64String(buf_euicc, (int32_t)buf_euicc_len);
    *eum_certificate = cJSON_CreateBase64String(buf_eum, (int32_t)buf_eum_len);
}
