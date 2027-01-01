/*
 * SPDX-FileCopyrightText: 2026 Avery Levitt
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file tone_gen.c
 * @brief Simple sine tone generator for audio testing
 */

#include <assert.h>
#include <math.h>
#include <string.h>
#include "tone_gen.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void tone_gen_init(tone_gen_t *gen, const tone_gen_config_t *config)
{
    assert(config->bit_depth == 16 || config->bit_depth == 24);
    assert(config->slot_bytes * 8 >= config->bit_depth && config->slot_bytes <= 4);
    gen->config = *config;
    gen->phase = 0.0f;
    gen->phase_inc = (2.0f * (float)M_PI * config->frequency) / (float)config->sample_rate;
    gen->env = 0.0f;
    gen->env_target = 1.0f;
    // 20 ms or four periods: a subwoofer turns a ramp shorter than its tone's
    // period into a thump
    float ramp_s = fmaxf(0.02f, 4.0f / config->frequency);
    gen->env_step = 1.0f / (ramp_s * (float)config->sample_rate);
}

void tone_gen_fade_out(tone_gen_t *gen)
{
    gen->env_target = 0.0f;
}

bool tone_gen_silent(const tone_gen_t *gen)
{
    return gen->env_target == 0.0f && gen->env <= 0.0f;
}

uint32_t tone_gen_fill(tone_gen_t *gen, uint8_t *buf, uint32_t buf_size)
{
    uint8_t slot_bytes = gen->config.slot_bytes;
    uint8_t frame_size = slot_bytes * gen->config.channels;
    uint32_t num_frames = buf_size / frame_size;
    uint32_t bytes_written = num_frames * frame_size;

    for (uint32_t i = 0; i < num_frames; i++) {
        if (gen->env < gen->env_target) {
            gen->env = fminf(gen->env + gen->env_step, gen->env_target);
        } else if (gen->env > gen->env_target) {
            gen->env = fmaxf(gen->env - gen->env_step, gen->env_target);
        }
        float sample = gen->config.amplitude * gen->env * sinf(gen->phase);

        gen->phase += gen->phase_inc;
        if (gen->phase >= 2.0f * (float)M_PI) {
            gen->phase -= 2.0f * (float)M_PI;
        }

        // Samples fill their slot from the top, little-endian (UAC2 Format Type I)
        int32_t full_scale = (1 << (gen->config.bit_depth - 1)) - 1;
        uint32_t slot = (uint32_t)(int32_t)(sample * (float)full_scale) << (slot_bytes * 8 - gen->config.bit_depth);
        for (uint8_t ch = 0; ch < gen->config.channels; ch++) {
            for (uint8_t b = 0; b < slot_bytes; b++) {
                *buf++ = (uint8_t)(slot >> (8 * b));
            }
        }
    }

    return bytes_written;
}
