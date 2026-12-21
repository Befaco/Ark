/* Audio Library for Teensy 3.X - DC Generator with Exponential Curves
 * Based on original AudioSynthWaveformDc by Paul Stoffregen
 * Extended to include smooth exponential transitions
 */

#include <Arduino.h>
#include "synth_dc_exponential.h"

// Lookup table for smooth exponential curve
// Method: combo (exp(-3.5*x) * (1-x)^2), Size: 257
// Optimized for musical transitions: fast attack, smooth decay
static const uint16_t exp_table[257] = {
    32767, 32070, 31387, 30717, 30061, 29418, 28788, 28170, 27565, 26972,
    26391, 25821, 25263, 24716, 24180, 23655, 23141, 22637, 22143, 21659,
    21185, 20721, 20266, 19820, 19383, 18956, 18537, 18126, 17724, 17331,
    16945, 16567, 16198, 15835, 15480, 15133, 14793, 14459, 14133, 13814,
    13501, 13194, 12894, 12601, 12313, 12032, 11756, 11486, 11222, 10964,
    10711, 10463, 10220, 9983, 9751, 9523, 9301, 9083, 8870, 8661,
    8457, 8257, 8062, 7870, 7683, 7500, 7321, 7146, 6975, 6807,
    6643, 6482, 6325, 6172, 6022, 5875, 5731, 5591, 5453, 5319,
    5188, 5059, 4934, 4811, 4691, 4574, 4459, 4347, 4237, 4130,
    4025, 3923, 3823, 3725, 3630, 3536, 3445, 3356, 3269, 3184,
    3101, 3019, 2940, 2863, 2787, 2713, 2641, 2570, 2502, 2434,
    2369, 2305, 2242, 2181, 2122, 2063, 2007, 1951, 1897, 1844,
    1793, 1742, 1693, 1646, 1599, 1553, 1509, 1466, 1424, 1382,
    1342, 1303, 1265, 1228, 1191, 1156, 1122, 1088, 1055, 1023,
    992, 962, 932, 904, 876, 848, 822, 796, 771, 746,
    723, 699, 677, 655, 634, 613, 592, 573, 554, 535,
    517, 499, 482, 466, 450, 434, 419, 404, 389, 375,
    362, 349, 336, 324, 311, 300, 288, 277, 267, 257,
    246, 237, 227, 218, 209, 201, 193, 185, 177, 169,
    162, 155, 148, 142, 135, 129, 123, 118, 112, 107,
    102, 97, 92, 88, 83, 79, 75, 71, 67, 63,
    60, 57, 53, 50, 47, 44, 42, 39, 37, 34,
    32, 30, 28, 26, 24, 22, 20, 19, 17, 16,
    15, 13, 12, 11, 10, 9, 8, 7, 6, 6,
    5, 4, 4, 3, 3, 2, 2, 1, 1, 1,
    1, 0, 0, 0, 0, 0, 0
};

int32_t AudioSynthWaveformDcExp::fastExp(float x) {
    if (x <= 0.0f) return 32767;
    if (x >= 1.0f) return 0;

    // Direct lookup with linear interpolation
    float scaled = x * 256.0f;
    int idx = (int)scaled;
    float frac = scaled - idx;

    if (idx >= 256) return 0;

    int32_t val1 = exp_table[idx];
    int32_t val2 = exp_table[idx + 1];

    return val1 + (int32_t)((val2 - val1) * frac);
}

void AudioSynthWaveformDcExp::update(void)
{
    if (exp_state == 0) {
        // Use parent class update for normal operation
        AudioSynthWaveformDc::update();
        return;
    }

    audio_block_t *block;
    uint32_t *p, *end, val;

    block = allocate();
    if (!block) return;
    p = (uint32_t *)(block->data);
    end = p + AUDIO_BLOCK_SAMPLES / 2;

    // Cache the constants of this ramp in locals (no reloads per sample)
    const int32_t start = exp_start_magnitude;
    const int32_t total = exp_total_samples;
    const float   delta = (float)exp_target - (float)start;  // float: no int32 overflow
    int32_t       cur   = exp_current_sample;

    const int32_t samples_remaining  = total - cur;
    const int32_t samples_to_process = min((int32_t)AUDIO_BLOCK_SAMPLES, samples_remaining);

    int32_t last_value = exp_current_magnitude;

    for (int32_t i = 0; i < samples_to_process; i += 2) {
        // --- first sample of the pair ---
        float   progress     = (float)cur / (float)total;
        int32_t exp_val      = fastExp(progress);
        float   curve_factor = 1.0f - ((float)exp_val / 32767.0f);
        // NOTE: add in float and cast ONCE. "start + (int32_t)(delta*factor)"
        // saturates the intermediate at INT32_MAX for large excursions.
        int32_t s1 = (int32_t)((float)start + delta * curve_factor);
        cur++;

        // --- second sample of the pair (may not exist) ---
        int32_t s2 = s1;
        if (i + 1 < samples_to_process && cur < total) {
            progress     = (float)cur / (float)total;
            exp_val      = fastExp(progress);
            curve_factor = 1.0f - ((float)exp_val / 32767.0f);
            s2 = (int32_t)((float)start + delta * curve_factor);
            cur++;
        }

        last_value = s2;
        *p++ = pack_16t_16t(s2, s1);

        if (cur >= total) {
            // Transition complete - hand control back to the parent
            exp_current_sample    = cur;
            exp_current_magnitude = exp_target;
            last_value            = exp_target;
            setMagnitude(exp_target);
            exp_state = 0;
            break;
        }
    }

    if (exp_state == 0) {
        // Fill the rest of the block with the final value
        val = pack_16t_16t(exp_target, exp_target);
        while (p < end) {
            *p++ = val;
        }
    } else {
        exp_current_sample    = cur;
        exp_current_magnitude = last_value;
    }

    transmit(block);
    release(block);
}