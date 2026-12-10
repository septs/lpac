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

Test(libeuicc, pending_notification_error_result_is_parsed) {
    char pending_notification[] = "vzcnvyckvy8XgAECgQIAgAwObm90aWZ5LmV4YW1wbGWiCKEGgAECgQEJ";
    struct es10b_load_bound_profile_package_result result = {0};
    struct es10b_notification_metadata_list metadata = {0};

    cr_assert_eq(es10b_ex_pending_notification_parse(pending_notification, &result, &metadata), 0);
    cr_assert_eq(result.seqNumber, 2);
    cr_assert_eq(result.bppCommandId, ES10B_BPP_COMMAND_ID_STORE_METADATA);
    cr_assert_eq(result.errorReason, ES10B_ERROR_REASON_INSTALL_FAILED_DUE_TO_ICCID_ALREADY_EXISTS_ON_EUICC);
    cr_assert_eq(metadata.profileManagementOperation, ES10B_PROFILE_MANAGEMENT_OPERATION_INSTALL);
    cr_assert_str_eq(metadata.notificationAddress, "notify.example");

    free(result.iccid);
    free(result.sima_response);
    free(metadata.notificationAddress);
    free(metadata.iccid);
}

Test(libeuicc, pending_notification_sima_response_is_returned) {
    char pending_notification[] = "vzcsvycpvy8XgAECgQIAgAwObm90aWZ5LmV4YW1wbGWiDaELgAECgQEJggMBAgM=";
    const uint8_t expected_sima_response[] = {0x01, 0x02, 0x03};
    struct es10b_load_bound_profile_package_result result = {0};
    struct es10b_notification_metadata_list metadata = {0};

    cr_assert_eq(es10b_ex_pending_notification_parse(pending_notification, &result, &metadata), 0);
    cr_assert_eq(result.sima_response_len, sizeof(expected_sima_response));
    cr_assert_arr_eq(result.sima_response, expected_sima_response, sizeof(expected_sima_response));

    free(result.iccid);
    free(result.sima_response);
    free(metadata.notificationAddress);
    free(metadata.iccid);
}

Test(libeuicc, pending_notification_success_sima_response_is_returned) {
    char pending_notification[] = "vzcvvycsvy8XgAECgQIAgAwObm90aWZ5LmV4YW1wbGWiEKAOTwegAAAFWRAQBAMBAgM=";
    const uint8_t expected_aid[] = {0xA0, 0x00, 0x00, 0x05, 0x59, 0x10, 0x10};
    const uint8_t expected_sima_response[] = {0x01, 0x02, 0x03};
    struct es10b_load_bound_profile_package_result result = {0};
    struct es10b_notification_metadata_list metadata = {0};

    cr_assert_eq(es10b_ex_pending_notification_parse(pending_notification, &result, &metadata), 0);
    cr_assert_eq(result.aid_len, sizeof(expected_aid));
    cr_assert_arr_eq(result.aid, expected_aid, sizeof(expected_aid));
    cr_assert_eq(result.sima_response_len, sizeof(expected_sima_response));
    cr_assert_arr_eq(result.sima_response, expected_sima_response, sizeof(expected_sima_response));

    free(result.iccid);
    free(result.sima_response);
    free(metadata.notificationAddress);
    free(metadata.iccid);
}

Test(libeuicc, pending_notification_malformed_error_result_is_rejected) {
    char pending_notification[] = "vzcnvyckvy8XgAECgQIAgAwObm90aWZ5LmV4YW1wbGWiCKEGgAECgQIJ";
    struct es10b_load_bound_profile_package_result result = {0};
    struct es10b_notification_metadata_list metadata = {0};

    cr_assert_lt(es10b_ex_pending_notification_parse(pending_notification, &result, &metadata), 0);

    free(result.iccid);
    free(result.sima_response);
    free(metadata.notificationAddress);
    free(metadata.iccid);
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

struct mock_finalize_state {
    unsigned disconnect_calls;
    unsigned logic_channel_close_calls;
    int channel_open_result;
};

static int mock_apdu_connect(struct euicc_ctx *ctx) {
    (void)ctx;
    return 0;
}

static int mock_apdu_logic_channel_open(struct euicc_ctx *ctx, const uint8_t *aid, uint8_t aid_len) {
    struct mock_finalize_state *state = ctx->userdata;
    (void)aid;
    (void)aid_len;
    return state->channel_open_result;
}

static void mock_apdu_disconnect(struct euicc_ctx *ctx) {
    struct mock_finalize_state *state = ctx->userdata;
    state->disconnect_calls++;
}

static void mock_apdu_logic_channel_close(struct euicc_ctx *ctx, uint8_t channel) {
    struct mock_finalize_state *state = ctx->userdata;
    (void)channel;
    state->logic_channel_close_calls++;
}

static const struct euicc_apdu_interface mock_finalize_interface = {
    .connect = mock_apdu_connect,
    .disconnect = mock_apdu_disconnect,
    .logic_channel_open = mock_apdu_logic_channel_open,
    .logic_channel_close = mock_apdu_logic_channel_close,
};

Test(libeuicc, euicc_fini_releases_active_connection_once) {
    struct mock_finalize_state state = {0};
    struct euicc_ctx ctx = {
        .apdu = {.interface = &mock_finalize_interface, ._internal = {.logic_channel = 1}},
        .userdata = &state,
    };

    euicc_fini(&ctx);
    euicc_fini(&ctx);

    cr_assert_eq(state.logic_channel_close_calls, 1);
    cr_assert_eq(state.disconnect_calls, 1);
}

Test(libeuicc, euicc_init_rejects_zero_logic_channel) {
    struct mock_finalize_state state = {0};
    struct euicc_ctx ctx = {
        .apdu = {.interface = &mock_finalize_interface},
        .userdata = &state,
    };

    cr_assert_lt(euicc_init(&ctx), 0);
    cr_assert_eq(state.disconnect_calls, 1);
    cr_assert_eq(ctx.apdu._internal.logic_channel, 0);
    euicc_apdu_cleanup(&ctx);
}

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
