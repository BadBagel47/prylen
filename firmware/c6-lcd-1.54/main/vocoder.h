// Robot voice: a 20-band channel vocoder in integer arithmetic (F-055)
#pragma once
#include <stddef.h>
#include <stdint.h>

void vocoder_reset(void);                               // before each reply
void vocoder_process(int16_t *buf, size_t samples);     // 16 kHz mono, in place
