#include <criterion/criterion.h>

#include <euicc/es10b_ex.h>
#include <euicc/euicc.private.h>
#include <euicc/hexutil.h>
#include <euicc/interface.private.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

Test(libeuicc, set_aid_copies_bytes_into_context) {
    struct euicc_ctx ctx = {0};
    const uint8_t aid[] = {0xA0, 0x00, 0x00, 0x05, 0x59};

    cr_assert_eq(euicc_set_isd_r_applet_id(&ctx, aid, sizeof(aid)), 0);
    cr_assert_eq(ctx.aid_len, sizeof(aid));
    cr_assert_arr_eq(ctx.aid, aid, sizeof(aid));
}

Test(libeuicc, set_aid_rejects_invalid_lengths) {
    struct euicc_ctx ctx = {0};
    const uint8_t aid[] = {0xA0};

    cr_assert_lt(euicc_set_isd_r_applet_id(&ctx, aid, 0), 0);
    cr_assert_lt(euicc_set_isd_r_applet_id(&ctx, aid, 17), 0);
    cr_assert_eq(ctx.aid_len, 0);
}

Test(libeuicc, hex_decode_rejects_invalid_input) {
    uint8_t output[2] = {0};

    cr_assert_lt(euicc_hexutil_hex2bin(output, sizeof(output), "12xz"), 0);
    cr_assert_lt(euicc_hexutil_hex2bin(output, sizeof(output), "123"), 0);
}

Test(libeuicc, sima_response_parser_returns_owned_response) {
    struct es10b_sima_response *response = NULL;

    cr_assert_eq(es10b_ex_sima_response_parse("3010a00e300c800100810101820107830102", &response), 0);
    cr_assert_not_null(response);
    cr_assert_not_null(response->peStatus);
    cr_assert_eq(response->peStatus->status, 0);
    cr_assert_not_null(response->peStatus->identification);
    cr_assert_eq(*response->peStatus->identification, 1);
    cr_assert_not_null(response->peStatus->additionalInformation);
    cr_assert_eq(*response->peStatus->additionalInformation, 7);
    cr_assert_not_null(response->peStatus->offset);
    cr_assert_eq(*response->peStatus->offset, 2);
    es10b_ex_sima_response_free_all(response);
}

/* Regression: even-length (18-digit) ICCIDs must be 0xFF-padded to the full
 * 10-byte SGP.22 Iccid (OCTET STRING (SIZE(10))) and the padded length must
 * be returned, so ES10c Enable/Disable/DeleteProfile echo the ICCID exactly
 * as GetProfilesInfo reports it. Before the fix, the 0xFF padding was
 * written but not counted, producing a 9-byte 5A TLV that eUICCs reject
 * with iccidOrAidNotFound. */
Test(libeuicc, gsmbcd_even_digit_iccid_padded_to_ten_bytes) {
    uint8_t id[16] = {0};

    const uint8_t expected[] = {0x98, 0x94, 0x10, 0x32, 0x54, 0x76, 0x98, 0x10, 0x14, 0xFF};

    cr_assert_eq(euicc_hexutil_gsmbcd2bin(id, sizeof(id), "894901234567890141", 10), 10);
    cr_assert_arr_eq(id, expected, sizeof(expected));
}

/* Odd-length (19-digit) ICCIDs carry their 'F' pad nibble inside the
 * converted bytes and were already correct; pin the behavior. */
Test(libeuicc, gsmbcd_odd_digit_iccid_uses_f_padding) {
    uint8_t id[16] = {0};

    const uint8_t expected[] = {0x98, 0x94, 0x10, 0x32, 0x54, 0x76, 0x98, 0x10, 0x14, 0xF5};

    cr_assert_eq(euicc_hexutil_gsmbcd2bin(id, sizeof(id), "8949012345678901415", 10), 10);
    cr_assert_arr_eq(id, expected, sizeof(expected));
}

/* The IMEI caller passes padding_to = 0: no padding bytes may be written
 * and the exact digit-pair count must be returned (buffer-overflow guard
 * from #415 must stay effective). */
Test(libeuicc, gsmbcd_padding_to_zero_writes_no_padding) {
    uint8_t imei[16];

    memset(imei, 0xA5, sizeof(imei));
    const uint8_t expected[] = {0x53, 0x94, 0x10, 0x32, 0x54, 0x76, 0x98, 0xF5};

    cr_assert_eq(euicc_hexutil_gsmbcd2bin(imei, sizeof(imei), "354901234567895", 0), 8);
    cr_assert_arr_eq(imei, expected, sizeof(expected));
    cr_assert_eq(imei[8], 0xA5);
    cr_assert_eq(imei[9], 0xA5);
}

struct mock_apdu_state {
    unsigned calls;
    unsigned fail_on_call;
};

struct progress_state {
    unsigned calls;
    unsigned completed_bytes;
};

static int mock_apdu_transmit(struct euicc_ctx *ctx, uint8_t **rx, uint32_t *rx_len, const uint8_t *tx,
                              uint32_t tx_len) {
    struct mock_apdu_state *state = ctx->userdata;
    (void)tx;
    (void)tx_len;

    state->calls++;
    *rx = malloc(2);
    if (*rx == NULL)
        return -1;

    (*rx)[0] = state->calls == state->fail_on_call ? 0x6A : 0x90;
    (*rx)[1] = 0x00;
    *rx_len = 2;
    return 0;
}

static int accept_apdu_response(struct apdu_response *response, void *userdata) {
    (void)response;
    (void)userdata;
    return 0;
}

static void record_progress(unsigned bytes_sent, void *userdata) {
    struct progress_state *state = userdata;
    state->calls++;
    state->completed_bytes += bytes_sent;
}

static const struct euicc_apdu_interface mock_apdu_interface = {
    .transmit = mock_apdu_transmit,
};

Test(libeuicc, es10x_progress_counts_only_successfully_transmitted_chunks) {
    const uint8_t request[] = {1, 2, 3, 4, 5};
    struct mock_apdu_state apdu_state = {.fail_on_call = 2};
    struct progress_state progress = {0};
    struct euicc_ctx ctx = {
        .es10x_mss = 2,
        .apdu = {.interface = &mock_apdu_interface},
        .userdata = &apdu_state,
    };

    cr_assert_lt(es10x_command_iter_with_progress(&ctx, request, sizeof(request), accept_apdu_response, NULL,
                                                  record_progress, &progress),
                 0);
    cr_assert_eq(apdu_state.calls, 2);
    cr_assert_eq(progress.calls, 1);
    cr_assert_eq(progress.completed_bytes, 2);
}

Test(libeuicc, es10x_progress_counts_all_successful_chunks) {
    const uint8_t request[] = {1, 2, 3, 4, 5};
    struct mock_apdu_state apdu_state = {0};
    struct progress_state progress = {0};
    struct euicc_ctx ctx = {
        .es10x_mss = 2,
        .apdu = {.interface = &mock_apdu_interface},
        .userdata = &apdu_state,
    };

    cr_assert_eq(es10x_command_iter_with_progress(&ctx, request, sizeof(request), accept_apdu_response, NULL,
                                                  record_progress, &progress),
                 0);
    cr_assert_eq(apdu_state.calls, 3);
    cr_assert_eq(progress.calls, 3);
    cr_assert_eq(progress.completed_bytes, sizeof(request));
}
