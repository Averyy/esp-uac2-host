/*
 * SPDX-License-Identifier: MIT
 *
 * Isochronous packet timing and playback packet sizing, free of driver state
 * so test/host/test_tx_sizing.c can run it on the host.
 *
 * A data endpoint gets one packet per service interval: 2^(bInterval-1)
 * frames (1 ms) at full speed, or microframes (125 us) at high speed. Sizes
 * here are per packet, with packets_per_sec = 1000 or 8000 divided by that
 * interval; full speed with bInterval 1 is 1000 packets/s.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

/** Bus intervals per second: 1 ms frames at full speed, 125 us microframes at high speed. */
#define UAC2_FS_FRAMES_PER_SEC      1000u
#define UAC2_HS_MICROFRAMES_PER_SEC 8000u

/**
 * Isochronous service interval, in frames (full speed) or microframes (high
 * speed): 2^(bInterval-1) for bInterval 1..16, 0 for anything else.
 */
static inline uint32_t uac2_iso_interval(uint8_t b_interval)
{
    return (b_interval >= 1 && b_interval <= 16) ? (1u << (b_interval - 1)) : 0;
}

/**
 * Packets per second for an endpoint served every interval (micro)frames.
 * 0 unless the interval divides the bus rate (every interval up to 64 does at
 * high speed, up to 8 at full speed).
 */
static inline uint32_t uac2_iso_packets_per_sec(bool high_speed, uint32_t interval)
{
    uint32_t bus = high_speed ? UAC2_HS_MICROFRAMES_PER_SEC : UAC2_FS_FRAMES_PER_SEC;
    return (interval != 0 && bus % interval == 0) ? bus / interval : 0;
}

/**
 * Packets per URB. Full speed uses fs_packets (one per 1 ms frame). High
 * speed packs as many as cover the same time (fs_packets ms), at least one;
 * with 125 us packets, the full-speed count would leave the HCD a fraction of
 * the time to absorb task latency. Either way the URB must fit the HCD's ISOC
 * list of max_slots (micro)frames, so the result is never above
 * max_slots / interval. 0 if not even one packet fits.
 */
static inline uint32_t uac2_iso_packets_per_urb(uint32_t fs_packets, bool high_speed,
                                                uint32_t interval, uint32_t max_slots)
{
    if (interval == 0 || interval > max_slots) {
        return 0;
    }
    uint32_t n = fs_packets;
    if (high_speed) {
        n = fs_packets * (UAC2_HS_MICROFRAMES_PER_SEC / UAC2_FS_FRAMES_PER_SEC) / interval;
        if (n == 0) {
            n = 1;
        }
    }
    if (n * interval > max_slots) {
        n = max_slots / interval;
    }
    return n;
}

/** Samples per packet in 16.16 for sample_freq Hz. */
static inline uint32_t uac2_tx_nominal_q16(uint32_t sample_freq, uint32_t packets_per_sec)
{
    return (uint32_t)(((uint64_t)sample_freq << 16) / packets_per_sec);
}

/**
 * Samples per packet (16.16) to send. An async device's feedback reports its
 * real clock (e.g. 48.0009 at "48 kHz"); following it keeps the device FIFO
 * from drifting into underrun/overrun. Before the first report (fb_q16 == 0),
 * or if the report is more than 1 sample per millisecond off nominal (1
 * sample per packet at full speed), use nominal.
 */
static inline uint32_t uac2_tx_rate_q16(uint32_t nominal_q16, uint32_t fb_q16,
                                        uint32_t packets_per_sec)
{
    if (fb_q16 == 0) {
        return nominal_q16;
    }
    uint32_t max_delta = (uint32_t)(((uint64_t)UAC2_FS_FRAMES_PER_SEC << 16) / packets_per_sec);
    uint32_t delta = fb_q16 > nominal_q16 ? fb_q16 - nominal_q16 : nominal_q16 - fb_q16;
    return delta <= max_delta ? fb_q16 : nominal_q16;
}

/**
 * Sample frames for the next packet at rate_q16, carrying the fractional part
 * in *accumulator (kept below 1 << 16). Clamped to max_samples, the endpoint's
 * whole-frame capacity; frames above it are dropped, not carried.
 */
static inline uint32_t uac2_tx_next_packet_samples(uint32_t rate_q16, uint32_t *accumulator,
                                                   uint32_t max_samples)
{
    *accumulator += rate_q16 & 0xFFFF;
    uint32_t samples = (rate_q16 >> 16) + (*accumulator >> 16);
    *accumulator &= 0xFFFF;
    return samples > max_samples ? max_samples : samples;
}

/**
 * Sample frames for the next packet at exactly sample_freq / packets_per_sec
 * per packet, carrying the remainder in *accumulator (kept below
 * packets_per_sec). For endpoints without feedback (adaptive, synchronous),
 * which run off the host's bus timing: 44.1 kHz at full speed gives nine
 * 44-frame packets and one 45-frame packet per 10 ms, where 16.16 rounding
 * would fall about 0.2 ppm short. Clamped to max_samples like
 * uac2_tx_next_packet_samples().
 */
static inline uint32_t uac2_tx_next_nominal_samples(uint32_t sample_freq, uint32_t packets_per_sec,
                                                    uint32_t *accumulator, uint32_t max_samples)
{
    *accumulator += sample_freq % packets_per_sec;
    uint32_t samples = sample_freq / packets_per_sec + *accumulator / packets_per_sec;
    *accumulator %= packets_per_sec;
    return samples > max_samples ? max_samples : samples;
}

/**
 * Decode a feedback packet into 16.16: 4 bytes are 16.16 (high speed per the
 * USB spec, and what XMOS devices such as the miniDSP send at full speed too),
 * 3 bytes are the full-speed 10.14. Returns false for any other length and
 * leaves *out_q16 unchanged.
 */
static inline bool uac2_feedback_decode_q16(const uint8_t *buf, int len, uint32_t *out_q16)
{
    if (len == 4) {
        *out_q16 = (uint32_t)buf[0] | ((uint32_t)buf[1] << 8) |
                   ((uint32_t)buf[2] << 16) | ((uint32_t)buf[3] << 24);
        return true;
    }
    if (len == 3) {
        *out_q16 = ((uint32_t)buf[0] | ((uint32_t)buf[1] << 8) | ((uint32_t)buf[2] << 16)) << 2;
        return true;
    }
    return false;
}

/**
 * A decoded feedback value counts samples per bus interval: per 1 ms frame
 * at full speed, per 125 us microframe at high speed. Scale it to one data
 * packet, which spans data_interval of them. Saturates, so a garbage report
 * stays far from nominal and uac2_tx_rate_q16() discards it.
 */
static inline uint32_t uac2_feedback_per_packet_q16(uint32_t fb_q16, uint32_t data_interval)
{
    uint64_t v = (uint64_t)fb_q16 * data_interval;
    return v > UINT32_MAX ? UINT32_MAX : (uint32_t)v;
}

/** A per-packet 16.16 rate as samples per millisecond (16.16), saturating. */
static inline uint32_t uac2_per_packet_to_per_ms_q16(uint32_t per_packet_q16, uint32_t packets_per_sec)
{
    uint64_t v = (uint64_t)per_packet_q16 * packets_per_sec / UAC2_FS_FRAMES_PER_SEC;
    return v > UINT32_MAX ? UINT32_MAX : (uint32_t)v;
}
