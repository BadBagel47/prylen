// Robot voice: a 20-band channel vocoder in integer arithmetic (F-055, B-069)
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t samples;   // processed since the last reset
    int32_t peak_in;    // loudest input sample (0..32768)
    uint32_t knee;      // output samples that were softened above 80 % of full scale
} vocoder_stats_t;

void vocoder_reset(void);                               // before each reply
void vocoder_process(int16_t *buf, size_t samples);     // 16 kHz mono, in place
void vocoder_get_stats(vocoder_stats_t *out);
