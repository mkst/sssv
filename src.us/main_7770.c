#include <ultra64.h>

#include "common.h"

void load_overlay(u8 id) {
    s32 pad UNUSED;

    stop_all_sounds();

    switch (id) {
    case 0:
        osInvalICache(_overlay2SegmentTextStart, _overlay2SegmentTextEnd - _overlay2SegmentTextStart);
#ifdef __sgi
        if (id == 0) {};
#endif
        osInvalDCache(_overlay2SegmentDataStart, _overlay2SegmentRoDataEnd - _overlay2SegmentDataStart);
        dma_read(_overlay2SegmentRomStart, _overlay2SegmentTextStart, _overlay2SegmentRomEnd - _overlay2SegmentRomStart);
        bzero(_overlay2SegmentBssStart, _overlay2SegmentBssEnd - _overlay2SegmentBssStart);
        break;
    case 1:
        osInvalICache(_overlay1SegmentTextStart, _overlay1SegmentTextEnd - _overlay1SegmentTextStart);
#ifdef __sgi
        if (id == 0) {};
#endif
        osInvalDCache(_overlay1SegmentDataStart, _overlay1SegmentRoDataEnd - _overlay1SegmentDataStart);
        dma_read(_overlay1SegmentRomStart, _overlay1SegmentTextStart, _overlay1SegmentRomEnd - _overlay1SegmentRomStart);
        bzero(_overlay1SegmentBssStart, _overlay1SegmentBssEnd - _overlay1SegmentBssStart);
        break;
    }

#ifdef __sgi
    if ((!pad) && (!pad)) {};
#endif
}
