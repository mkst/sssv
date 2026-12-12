#include <ultra64.h>
#include "common.h"

#ifdef PROFILE_DEMO
#include "debug/demo.h"

ProfileDemoStorage gProfileDemoFrames;
#else
u8 D_800FF0D0[3888]; // not used?
#endif
