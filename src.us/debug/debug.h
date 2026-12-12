#ifndef SSSV_DEBUG_H
#define SSSV_DEBUG_H

#include <ultra64.h>

void profile_frame_begin(void);
void profile_frame_end(Gfx **dl);
void profile_audio_build(u32 cycles);

#endif
