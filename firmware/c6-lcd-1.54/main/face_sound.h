// Sound faces (F-056), drawn by face.c for styles with a sound kind.
#pragma once
#include "lvgl.h"
#include "app.h"

enum { SOUND_NONE, SOUND_SCOPE, SOUND_SCOPE_XY, SOUND_SCOPE_COLOR, SOUND_DISSOLVE, SOUND_LINE, SOUND_SWARM, SOUND_SPHERE };
enum { SOUND_IDLE, SOUND_LISTEN, SOUND_THINK, SOUND_SPEAK };

void sound_tick(int kind, float dt, int mode, int level, emotion_t emo);
void sound_draw(lv_layer_t *layer, int kind);
