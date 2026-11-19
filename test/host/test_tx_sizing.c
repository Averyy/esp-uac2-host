/*
 * SPDX-License-Identifier: MIT
 *
 * Host-side tests for the playback packet sizing in uac2_tx_sizing.h: over
 * long simulated streams the samples sent must match the rate the device asks
 * for (its feedback, or the nominal rate), packets must stay whole frames
 * within the endpoint's max packet size, and feedback must decode correctly.
 * Full speed sends one packet per 1 ms frame (FS below); high speed one per
 * 2^(bInterval-1) 125 us microframes.
 */

#include <stdio.h>
#include <stdlib.h>
#include "uac2_tx_sizing.h"

static int s_failures;

#define FS UAC2_FS_FRAMES_PER_SEC   // packets/s of a full-speed bInterval 1 endpoint

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        s_failures++; \
    } \
} while (0)

/** 16.16 for a rate given in millihertz, e.g. 48000900 -> 48.0009 samples/frame. */
static uint32_t q16_from_mhz(uint64_t mhz)
{
    return (uint32_t)((mhz << 16) / 1000000);
}

typedef struct {
    uint64_t samples;
    uint32_t min_pkt;
    uint32_t max_pkt;
    uint32_t max_acc;
} stream_result_t;

/**
 * Simulate frames packets the way stream_tx_xfer_submit() sizes them, with
 * the feedback (per packet) reported from the first packet on.
 */
static stream_result_t simulate_pps(uint32_t sample_freq, uint32_t pps, uint32_t fb_q16,
                                    uint32_t max_samples, uint64_t frames)
{
    stream_result_t r = { .min_pkt = UINT32_MAX };
    uint32_t nominal = uac2_tx_nominal_q16(sample_freq, pps);
    uint32_t rate = uac2_tx_rate_q16(nominal, fb_q16, pps);
    uint32_t acc = 0;
    for (uint64_t i = 0; i < frames; i++) {
        uint32_t n = uac2_tx_next_packet_samples(rate, &acc, max_samples);
        r.samples += n;
        if (n < r.min_pkt) r.min_pkt = n;
        if (n > r.max_pkt) r.max_pkt = n;
        if (acc > r.max_acc) r.max_acc = acc;
    }
    return r;
}

static stream_result_t simulate(uint32_t sample_freq, uint32_t fb_q16, uint32_t max_samples,
                                uint64_t frames)
{
    return simulate_pps(sample_freq, FS, fb_q16, max_samples, frames);
}

/** Samples a rate of rate_q16 per packet asks for over frames packets, rounded down. */
static uint64_t expected_samples(uint32_t rate_q16, uint64_t frames)
{
    return (uint64_t)rate_q16 * frames >> 16;
}

static void check_stream_pps(const char *name, uint32_t sample_freq, uint32_t pps,
                             uint32_t fb_q16, uint32_t max_samples, uint64_t frames,
                             uint32_t want_min, uint32_t want_max)
{
    printf("[%s]\n", name);
    stream_result_t r = simulate_pps(sample_freq, pps, fb_q16, max_samples, frames);
    uint32_t rate = uac2_tx_rate_q16(uac2_tx_nominal_q16(sample_freq, pps), fb_q16, pps);
    uint64_t want = expected_samples(rate, frames);
    printf("    %llu frames: %llu samples (want %llu), packets %u..%u\n",
           (unsigned long long)frames, (unsigned long long)r.samples,
           (unsigned long long)want, r.min_pkt, r.max_pkt);
    // The accumulator carries every fractional sample, so the total never
    // drifts from the rate by more than the one sample still being carried.
    CHECK(r.samples == want || r.samples == want + 1);
    CHECK(r.min_pkt == want_min && r.max_pkt == want_max);
    CHECK(r.max_acc < (1u << 16));
}

static void check_stream(const char *name, uint32_t sample_freq, uint32_t fb_q16,
                         uint32_t max_samples, uint64_t frames, uint32_t want_min, uint32_t want_max)
{
    check_stream_pps(name, sample_freq, FS, fb_q16, max_samples, frames, want_min, want_max);
}

#define ONE_HOUR_FRAMES (3600ull * 1000)

static void test_rates(void)
{
    // miniDSP 2x4 HD: 24-bit stereo, MPS 294 bytes = 49 whole frames
    const uint32_t mps_frames = 294 / 6;

    check_stream("48 kHz, feedback exactly 48.0 (real miniDSP report 0x00300000)",
                 48000, 0x00300000, mps_frames, ONE_HOUR_FRAMES, 48, 48);
    check_stream("48 kHz before any feedback (nominal)",
                 48000, 0, mps_frames, ONE_HOUR_FRAMES, 48, 48);
    check_stream("44.1 kHz, feedback 44.1",
                 44100, uac2_tx_nominal_q16(44100, FS), mps_frames, ONE_HOUR_FRAMES, 44, 45);
    check_stream("48 kHz, device clock 48.0009 (19 ppm fast)",
                 48000, q16_from_mhz(48000900), mps_frames, ONE_HOUR_FRAMES, 48, 49);
    check_stream("48 kHz, device clock 47.9991 (19 ppm slow)",
                 48000, q16_from_mhz(47999100), mps_frames, ONE_HOUR_FRAMES, 47, 48);
    check_stream("48 kHz, fb-drift simulator (+2 Hz)",
                 48000, uac2_tx_nominal_q16(48002, FS), mps_frames, ONE_HOUR_FRAMES, 48, 49);
    check_stream("44.1 kHz, device clock 44.1004",
                 44100, q16_from_mhz(44100400), mps_frames, ONE_HOUR_FRAMES, 44, 45);
    check_stream("48 kHz on the 16-bit alt (MPS 196 = 49 frames), clock 48.0009",
                 48000, q16_from_mhz(48000900), 196 / 4, ONE_HOUR_FRAMES, 48, 49);
}

static void test_feedback_plausibility(void)
{
    printf("[feedback outside +-1 sample/frame falls back to nominal]\n");
    uint32_t nominal = uac2_tx_nominal_q16(48000, FS);
    CHECK(uac2_tx_rate_q16(nominal, 0, FS) == nominal);
    CHECK(uac2_tx_rate_q16(nominal, nominal + (1u << 16), FS) == nominal + (1u << 16));
    CHECK(uac2_tx_rate_q16(nominal, nominal - (1u << 16), FS) == nominal - (1u << 16));
    CHECK(uac2_tx_rate_q16(nominal, nominal + (1u << 16) + 1, FS) == nominal);
    CHECK(uac2_tx_rate_q16(nominal, nominal - (1u << 16) - 1, FS) == nominal);
    // 10.14 misread as 16.16 is 4x too small, 16.16 misread as 10.14 4x too big
    CHECK(uac2_tx_rate_q16(nominal, nominal / 4, FS) == nominal);
    CHECK(uac2_tx_rate_q16(nominal, nominal * 4, FS) == nominal);
}

static void test_clamp_never_exceeds_mps(void)
{
    printf("[packets never exceed the endpoint's whole-frame capacity]\n");
    // Endpoint sized exactly for nominal: feedback above nominal is clamped
    stream_result_t r = simulate(48000, q16_from_mhz(48500000), 48, 100000);
    CHECK(r.max_pkt == 48);
    CHECK(r.samples == 48ull * 100000);
}

static void test_feedback_decode(void)
{
    printf("[feedback decoding]\n");
    uint32_t q16 = 0;
    // 4-byte 16.16, as the miniDSP sends: 48.0 samples/frame
    const uint8_t fb4[4] = {0x00, 0x00, 0x30, 0x00};
    CHECK(uac2_feedback_decode_q16(fb4, 4, &q16) && q16 == 0x00300000);
    // 3-byte 10.14: 44.1 samples/frame = 0x0B0666 in 10.14
    const uint8_t fb3[3] = {0x66, 0x06, 0x0B};
    CHECK(uac2_feedback_decode_q16(fb3, 3, &q16) && q16 == 0x0B0666u << 2);
    CHECK((q16 >> 16) == 44);
    // Anything else leaves the last value alone
    q16 = 1234;
    CHECK(!uac2_feedback_decode_q16(fb4, 2, &q16) && q16 == 1234);
    CHECK(!uac2_feedback_decode_q16(fb4, 0, &q16) && q16 == 1234);
}

static void test_rate_change_keeps_fraction(void)
{
    printf("[switching from nominal to feedback mid-stream keeps the carried fraction]\n");
    uint32_t nominal = uac2_tx_nominal_q16(44100, FS);
    uint32_t fb = q16_from_mhz(44100400);
    uint32_t acc = 0;
    uint64_t samples = 0;
    for (int i = 0; i < 8; i++) {  // first feedback arrives after ~8 frames
        samples += uac2_tx_next_packet_samples(uac2_tx_rate_q16(nominal, 0, FS), &acc, 49);
    }
    for (int i = 0; i < 1000000; i++) {
        samples += uac2_tx_next_packet_samples(uac2_tx_rate_q16(nominal, fb, FS), &acc, 49);
    }
    uint64_t want = ((uint64_t)nominal * 8 + (uint64_t)fb * 1000000) >> 16;
    CHECK(samples == want || samples == want + 1);
}

static void test_nominal_without_feedback(void)
{
    printf("[no feedback endpoint: exact nominal pattern, no long-run drift]\n");
    uint32_t acc = 0;
    int pattern[10];
    for (int i = 0; i < 10; i++) {
        pattern[i] = (int)uac2_tx_next_nominal_samples(44100, FS, &acc, 49);
    }
    // Nine 44-frame packets, then one 45-frame packet, every 10 ms
    for (int i = 0; i < 9; i++) CHECK(pattern[i] == 44);
    CHECK(pattern[9] == 45);
    CHECK(acc == 0);

    static const uint32_t rates[] = {8000, 11025, 16000, 22050, 32000, 44100, 48000, 88200, 96000};
    const uint64_t frames = 3600ull * 1000;    // one hour
    for (size_t r = 0; r < sizeof(rates) / sizeof(rates[0]); r++) {
        uint32_t base = rates[r] / 1000;
        uint32_t lo = UINT32_MAX, hi = 0;
        uint64_t samples = 0;
        acc = 0;
        for (uint64_t i = 0; i < frames; i++) {
            uint32_t n = uac2_tx_next_nominal_samples(rates[r], FS, &acc, 200);
            samples += n;
            if (n < lo) lo = n;
            if (n > hi) hi = n;
            CHECK(acc < 1000);
        }
        CHECK(samples == (uint64_t)rates[r] * 3600);
        CHECK(lo == base);
        CHECK(hi == base + (rates[r] % 1000 ? 1 : 0));
    }

    // Clamped to the endpoint's capacity like the feedback path
    acc = 0;
    CHECK(uac2_tx_next_nominal_samples(44100, FS, &acc, 40) == 40);
}


#define HS UAC2_HS_MICROFRAMES_PER_SEC

static void test_iso_timing(void)
{
    printf("[isochronous intervals, packets per second and per URB]\n");
    CHECK(uac2_iso_interval(0) == 0);
    CHECK(uac2_iso_interval(1) == 1);
    CHECK(uac2_iso_interval(4) == 8);
    CHECK(uac2_iso_interval(16) == 32768);
    CHECK(uac2_iso_interval(17) == 0);

    CHECK(uac2_iso_packets_per_sec(false, 1) == 1000);
    CHECK(uac2_iso_packets_per_sec(true, 1) == 8000);
    CHECK(uac2_iso_packets_per_sec(true, 8) == 1000);
    CHECK(uac2_iso_packets_per_sec(true, 32) == 250);
    CHECK(uac2_iso_packets_per_sec(true, 0) == 0);
    CHECK(uac2_iso_packets_per_sec(false, 16) == 0);   // 62.5 packets/s

    // Full speed keeps the configured count
    CHECK(uac2_iso_packets_per_urb(3, false, 1, 61) == 3);
    CHECK(uac2_iso_packets_per_urb(8, false, 1, 61) == 8);
    // High speed covers the same 3 ms
    CHECK(uac2_iso_packets_per_urb(3, true, 1, 61) == 24);
    CHECK(uac2_iso_packets_per_urb(3, true, 2, 61) == 12);
    CHECK(uac2_iso_packets_per_urb(3, true, 4, 61) == 6);
    CHECK(uac2_iso_packets_per_urb(3, true, 8, 61) == 3);
    // At least one packet when one is longer than 3 ms of frames would allow
    CHECK(uac2_iso_packets_per_urb(3, true, 16, 61) == 1);
    CHECK(uac2_iso_packets_per_urb(3, true, 32, 61) == 1);
    CHECK(uac2_iso_packets_per_urb(1, true, 32, 61) == 1);
    // The HCD list caps it: 8 ms would be 64 microframes
    CHECK(uac2_iso_packets_per_urb(8, true, 1, 61) == 61);
    CHECK(uac2_iso_packets_per_urb(8, true, 2, 61) == 30);
    // One packet that does not fit
    CHECK(uac2_iso_packets_per_urb(3, true, 64, 61) == 0);
    CHECK(uac2_iso_packets_per_urb(3, true, 0, 61) == 0);
    for (uint32_t fs = 1; fs <= 8; fs++) {
        for (uint32_t iv = 1; iv <= 32; iv *= 2) {
            uint32_t n = uac2_iso_packets_per_urb(fs, true, iv, 61);
            CHECK(n >= 1 && n * iv <= 61);
        }
    }
}

static void test_high_speed_streams(void)
{
    // Every 2^(bInterval-1) microframes; 24-bit stereo, and an MPS with room
    // for one extra frame per packet as XMOS sizes it
    const uint64_t hour_b1 = 3600ull * 8000;
    // bInterval 1: 6 frames per 125 us packet. XMOS reports 16.16 samples per
    // microframe (0x00060000 at 48 kHz); per packet that is the same value.
    uint32_t fb6 = uac2_feedback_per_packet_q16(0x00060000, 1);
    CHECK(fb6 == 0x00060000);
    check_stream_pps("HS bInterval 1, 48 kHz, feedback 6.0/microframe",
                     48000, HS, fb6, 7, hour_b1, 6, 6);
    check_stream_pps("HS bInterval 1, 48 kHz before any feedback",
                     48000, HS, 0, 7, hour_b1, 6, 6);
    check_stream_pps("HS bInterval 1, 44.1 kHz, feedback 5.5125",
                     44100, HS, uac2_tx_nominal_q16(44100, HS), 7, hour_b1, 5, 6);
    // 48.0009 kHz: 6.0001125 samples/microframe
    check_stream_pps("HS bInterval 1, device clock 48.0009",
                     48000, HS, q16_from_mhz(48000900 / 8), 7, hour_b1, 6, 7);
    check_stream_pps("HS bInterval 1, 96 kHz, nominal",
                     96000, HS, 0, 13, hour_b1, 12, 12);

    // bInterval 4: one 1 ms packet per 8 microframes; the per-microframe
    // report is scaled by 8
    uint32_t fb48 = uac2_feedback_per_packet_q16(0x00060000, 8);
    CHECK(fb48 == 0x00300000);
    check_stream_pps("HS bInterval 4, 48 kHz, feedback 6.0/microframe x8",
                     48000, uac2_iso_packets_per_sec(true, 8), fb48, 49, ONE_HOUR_FRAMES, 48, 48);
    check_stream_pps("HS bInterval 4, 44.1 kHz, feedback 5.5125 x8",
                     44100, uac2_iso_packets_per_sec(true, 8),
                     uac2_feedback_per_packet_q16(uac2_tx_nominal_q16(44100, HS), 8), 49,
                     ONE_HOUR_FRAMES, 44, 45);

    printf("[HS feedback tolerance is 1 sample per ms]\n");
    uint32_t nominal = uac2_tx_nominal_q16(48000, HS);
    CHECK(nominal == 0x00060000);
    uint32_t tol = (1u << 16) / 8;
    CHECK(uac2_tx_rate_q16(nominal, nominal + tol, HS) == nominal + tol);
    CHECK(uac2_tx_rate_q16(nominal, nominal - tol, HS) == nominal - tol);
    CHECK(uac2_tx_rate_q16(nominal, nominal + tol + 1, HS) == nominal);
    CHECK(uac2_tx_rate_q16(nominal, nominal - tol - 1, HS) == nominal);
    // Per-frame feedback misread as per-microframe is 8x too big
    CHECK(uac2_tx_rate_q16(nominal, nominal * 8, HS) == nominal);
    // 1 ms packets: tolerance 1 sample per packet, as at full speed
    uint32_t pps8 = uac2_iso_packets_per_sec(true, 8);
    uint32_t nominal8 = uac2_tx_nominal_q16(48000, pps8);
    CHECK(nominal8 == 0x00300000);
    CHECK(uac2_tx_rate_q16(nominal8, nominal8 + (1u << 16), pps8) == nominal8 + (1u << 16));
    CHECK(uac2_tx_rate_q16(nominal8, nominal8 + (1u << 16) + 1, pps8) == nominal8);

    printf("[HS no feedback: exact nominal pattern]\n");
    uint32_t acc = 0;
    uint64_t samples = 0;
    uint32_t lo = UINT32_MAX, hi = 0;
    for (uint64_t i = 0; i < hour_b1; i++) {
        uint32_t n = uac2_tx_next_nominal_samples(44100, HS, &acc, 7);
        samples += n;
        if (n < lo) lo = n;
        if (n > hi) hi = n;
        CHECK(acc < HS);
    }
    CHECK(samples == 44100ull * 3600);
    CHECK(lo == 5 && hi == 6);
    acc = 0;
    for (int i = 0; i < 8000; i++) {
        CHECK(uac2_tx_next_nominal_samples(48000, HS, &acc, 7) == 6);
    }
    CHECK(acc == 0);
}

static void test_feedback_scaling(void)
{
    printf("[feedback scaling and per-ms reporting]\n");
    // Full speed: identity
    CHECK(uac2_feedback_per_packet_q16(0x00300000, 1) == 0x00300000);
    CHECK(uac2_per_packet_to_per_ms_q16(0x00300000, FS) == 0x00300000);
    // High speed bInterval 1: 6.0 per packet = 48.0 per ms
    CHECK(uac2_per_packet_to_per_ms_q16(0x00060000, HS) == 0x00300000);
    // bInterval 4 (1 ms packets): 48.0 per packet = 48.0 per ms
    CHECK(uac2_per_packet_to_per_ms_q16(0x00300000, 1000) == 0x00300000);
    // bInterval 6 (4 ms packets)
    CHECK(uac2_per_packet_to_per_ms_q16(uac2_feedback_per_packet_q16(0x00060000, 32), 250) == 0x00300000);
    // Saturation
    CHECK(uac2_feedback_per_packet_q16(0xFFFFFFFFu, 32) == 0xFFFFFFFFu);
    CHECK(uac2_per_packet_to_per_ms_q16(0xFFFFFFFFu, HS) == 0xFFFFFFFFu);
}

int main(void)
{
    test_rates();
    test_feedback_plausibility();
    test_clamp_never_exceeds_mps();
    test_feedback_decode();
    test_rate_change_keeps_fraction();
    test_nominal_without_feedback();
    test_iso_timing();
    test_high_speed_streams();
    test_feedback_scaling();

    if (s_failures) {
        printf("%d check(s) FAILED\n", s_failures);
        return 1;
    }
    printf("All packet sizing checks passed\n");
    return 0;
}
