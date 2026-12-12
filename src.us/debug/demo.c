#include <ultra64.h>
#include "common.h"
#include "debug/demo.h"

extern s32 D_803A52C0_7B6970;
extern Gfx *gLayer0DL;
extern Gfx *gLayer1DL;
extern Gfx *gOpaqueDL;
extern Gfx *gXluDL;
extern Gfx *gAuxDL;

// 0: waiting for playback, 1: playback observed, 2: finished.
volatile u32 gProfileDemoStatus;
volatile u32 gProfileDemoCount;
// Shared with the dispatch hook. Bucket 7 is the game frame thread.
volatile u32 gProfileDispatchCount;
volatile u32 gProfileThreadIndex;
#define PROFILE_THREAD_BUCKETS 17
volatile u32 gProfileThreadCycles[PROFILE_THREAD_BUCKETS];
static u32 frameThreadStart[PROFILE_THREAD_BUCKETS];
static u32 frameAudioStart[DEMO_AUDIO_FIELD_COUNT];
static volatile u32 audioTotals[DEMO_AUDIO_FIELD_COUNT];
static volatile ProfileDemoAudioField audioPhase = DEMO_AUDIO_UNTIMED;
static volatile u32 audioPhaseStart;
const u32 gProfileDemoRecordSize = sizeof(ProfileDemoFrame);
ProfileDemoFrame *gProfileDemoRecords;
u32 gProfileDemoCapacity;
#define PROFILE_DEMO_AUDIO_CAPACITY 8192

typedef struct {
    u32 precedingFrameCount;
    u32 wall;
    u32 cpu;
    u32 pull;
    u32 dma;
    u32 chunks;
    u32 samples;
    u32 commands;
    u32 allocatedVoices;
    u32 dmaLookups;
    u32 dmaTransfers;
    u32 voicePull;
    u32 effects;
    u32 voicePulls;
    u32 effectPulls;
} ProfileDemoAudioBuild;

ProfileDemoAudioBuild *gProfileDemoAudioRecords;
volatile u32 gProfileDemoAudioCount;
volatile u32 gProfileDemoAudioDropped;
const u32 gProfileDemoAudioRecordSize = sizeof(ProfileDemoAudioBuild);
static ProfileDemoAudioBuild audioBuild;
static ProfileDemoCollisionClock audioBuildStart;
static u32 audioBuildActive;
#ifdef PROFILE_AUDIO_DETAIL
static u32 audioAuxPull;
#endif

static u32 firstTick;
static u32 frameStart;
static u32 phaseStart;
static u32 phaseCycles[DEMO_PHASE_COUNT];
static u32 sampleTick;
static ProfileDemoAnimals animalTimings;
static u32 animalStart;
static s16 animalSpecies;
static u16 animalMatrices;
static u8 animalHandlerActive;
static u8 animalMovementActive;
static u32 detailCycles[DEMO_DETAIL_COUNT];
static ProfileDemoNavScan navScan;
static ProfileDemoAudit audit;
static ProfileDemoNavPhases navPhases;
static ProfileDemoCollisionDetail collisionDetail;

ProfileDemoSpecies gProfileDemoSpecies[EVO_SHELLSUIT + 1];

static u32 snapshot_threads(u32 *cycles, u32 *audio) {
    u32 dispatch;
    u32 current;
    u32 now;
    u32 audioStart;
    ProfileDemoAudioField phase;
    s32 i;

    // The dispatch hook runs with interrupts masked. If a switch occurred
    // while reading the buckets, take the snapshot again.
    do {
        dispatch = gProfileDispatchCount;
        current = gProfileThreadIndex;
        for (i = 0; i < PROFILE_THREAD_BUCKETS; i++) {
            cycles[i] = gProfileThreadCycles[i];
        }
        for (i = 0; i < DEMO_AUDIO_FIELD_COUNT; i++) {
            audio[i] = audioTotals[i];
        }
        phase = audioPhase;
        audioStart = audioPhaseStart;
        now = osGetCount();
    } while (dispatch != gProfileDispatchCount);

    cycles[current] += now - dispatch;
    if (phase != DEMO_AUDIO_UNTIMED) {
        // A blocked DMA callback can straddle the frame snapshot.
        audio[phase] += cycles[3] - audioStart;
    }
    return now;
}

static void record_frame_threads(ProfileDemoFrame *frame, const u32 *end) {
    static const u8 bucketMap[PROFILE_THREAD_BUCKETS] = {
        DEMO_THREAD_OTHER, DEMO_THREAD_IDLE, DEMO_THREAD_OTHER, DEMO_THREAD_AUDIO,
        DEMO_THREAD_SCHEDULER, DEMO_THREAD_OTHER, DEMO_THREAD_GAME, DEMO_THREAD_FRAME,
        DEMO_THREAD_OTHER, DEMO_THREAD_RUMBLE, DEMO_THREAD_OTHER, DEMO_THREAD_OTHER,
        DEMO_THREAD_OTHER, DEMO_THREAD_OTHER, DEMO_THREAD_OTHER, DEMO_THREAD_OTHER,
        DEMO_THREAD_OTHER
    };
    s32 i;

    bzero(frame->threadCycles, sizeof(frame->threadCycles));
    for (i = 0; i < PROFILE_THREAD_BUCKETS; i++) {
        frame->threadCycles[bucketMap[i]] += end[i] - frameThreadStart[i];
    }
}

void profile_demo_frame_begin(void) {
    s32 i;

    frameStart = snapshot_threads(frameThreadStart, frameAudioStart);
    sampleTick = 0;
    bzero(&animalTimings, sizeof(animalTimings));
    bzero(detailCycles, sizeof(detailCycles));
    bzero(&navScan, sizeof(navScan));
    bzero(&audit, sizeof(audit));
    bzero(&navPhases, sizeof(navPhases));
    bzero(&collisionDetail, sizeof(collisionDetail));
    for (i = 0; i < DEMO_PHASE_COUNT; i++) {
        phaseCycles[i] = 0;
    }
}

static void finish_capture(void) {
    OSIntMask mask = osSetIntMask(OS_IM_NONE);

    osWritebackDCacheAll();
    profile_demo_finished();
    osSetIntMask(mask);
}

void profile_demo_input(void) {
    u32 tick = D_803A52C0_7B6970;

    if (gProfileDemoStatus == 2 || gGameState.level != PROFILE_DEMO_LEVEL) {
        return;
    }
    if (gInputMode == INPUT_MODE_DEMO) {
        if (gProfileDemoStatus == 0) {
            // SSSV uses the base 4 MiB. Use expansion RAM for the full replay.
            if (osMemSize >= 0x800000) {
                gProfileDemoRecords = (ProfileDemoFrame *)0x80400000;
                gProfileDemoAudioRecords = (ProfileDemoAudioBuild *)0x80500000;
#if defined(PROFILE_DEMO_ARCTIC) || defined(PROFILE_DEMO_FISHY)
                // read_controller_input selects one of two ICE recordings.
                gProfileDemoCapacity = D_803F2D50.textureBank == 1 ? 930 : 1902;
#else
                gProfileDemoCapacity = 1334;
#endif
                firstTick = 1;
            } else {
                gProfileDemoRecords = gProfileDemoFrames.frames;
                gProfileDemoCapacity = PROFILE_DEMO_FALLBACK_FRAMES;
                firstTick = PROFILE_DEMO_FALLBACK_FIRST_TICK;
            }
            gProfileDemoStatus = 1;
        }
        if (tick >= firstTick && tick < firstTick + gProfileDemoCapacity) {
            sampleTick = tick;
            phaseStart = frameStart;
            profile_demo_phase_end(DEMO_FRAME_PREP);
        }
    } else if (gProfileDemoStatus == 1) {
        finish_capture();
    }
}

void profile_demo_phase_end(ProfileDemoPhase phase) {
    if (sampleTick != 0) {
        u32 now = osGetCount();

        phaseCycles[phase] = now - phaseStart;
        phaseStart = now;
    }
}

// Keep an entrypoint for a debugger breakpoint after all samples are saved.
#ifdef __GNUC__
__attribute__((noinline))
#endif
void profile_demo_finished(void) {
    gProfileDemoStatus = 2;
}

void profile_demo_frame_end(void) {
    u32 elapsed;
    u32 threadEnd[PROFILE_THREAD_BUCKETS];
    u32 audioEnd[DEMO_AUDIO_FIELD_COUNT];
    ProfileDemoFrame *frame;
    Animal *player;
    s32 i;

    if (sampleTick == 0 || gProfileDemoCount >= gProfileDemoCapacity) {
        return;
    }
    elapsed = snapshot_threads(threadEnd, audioEnd) - frameStart;
    frame = &gProfileDemoRecords[gProfileDemoCount];
    frame->tick = sampleTick;
    frame->frameCycles = elapsed;
    phaseCycles[DEMO_FRAME_TAIL] = frameStart + elapsed - phaseStart;
    for (i = 0; i < DEMO_PHASE_COUNT; i++) {
        frame->phaseCycles[i] = phaseCycles[i];
    }
    frame->animals = animalTimings;
    for (i = 0; i < DEMO_DETAIL_COUNT; i++) {
        frame->detailCycles[i] = detailCycles[i];
    }
    frame->navScan = navScan;
    frame->audit = audit;
    frame->navPhases = navPhases;
    frame->collisionDetail = collisionDetail;
    record_frame_threads(frame, threadEnd);
    for (i = 0; i < DEMO_AUDIO_FIELD_COUNT; i++) {
        frame->audio[i] = audioEnd[i] - frameAudioStart[i];
    }
    frame->mainCommands = gMainDL - gDisplayListContext->mainDL;
    frame->layerCommands = (gLayer0DL - gDisplayListContext->gLayer0DL) +
        (gLayer1DL - gDisplayListContext->gLayer1DL) +
        (gOpaqueDL - gDisplayListContext->gOpaqueDL) +
        (gXluDL - gDisplayListContext->gXluDL) +
        (gAuxDL - gDisplayListContext->gAuxDL);
    frame->input = ((u32)gControllerInput->button << 16) |
        ((u32)(u8)gControllerInput->stick_x << 8) | (u8)gControllerInput->stick_y;
    player = gAnimalState.animals[gCurrentAnimalIndex].animal;
    frame->playerXZ = ((u32)(u16)player->position.xPos.h << 16) | (u16)player->position.zPos.h;
    if (++gProfileDemoCount == gProfileDemoCapacity) {
        finish_capture();
    }
}

void profile_demo_animal_begin(void) {
    if (sampleTick != 0) {
        animalStart = osGetCount();
        animalTimings.processed++;
        animalMovementActive = TRUE;
    }
}

void profile_demo_animal_handler_begin(s16 species) {
    if (sampleTick != 0) {
        u32 now = osGetCount();

        animalTimings.movementCycles += now - animalStart;
        animalMovementActive = FALSE;
        animalStart = now;
        animalSpecies = species;
        animalMatrices = gDisplayListContext->usedModelViewMtxs;
        animalHandlerActive = species >= 0;
    }
}

void profile_demo_animal_handler_end(void) {
    if (sampleTick != 0) {
        u32 now = osGetCount();
        u32 elapsed = now - animalStart;
        u32 withMatrix = gDisplayListContext->usedModelViewMtxs != animalMatrices;

        if (animalHandlerActive) {
            animalTimings.handlerCycles += elapsed;
            animalTimings.withModelMatrix += withMatrix;
            if (sampleTick > 1 && animalSpecies <= EVO_SHELLSUIT) {
                ProfileDemoSpecies *species = &gProfileDemoSpecies[animalSpecies];

                species->handlerCycles += elapsed;
                species->calls++;
                species->withModelMatrix += withMatrix;
            }
        }
        animalHandlerActive = FALSE;
        animalStart = now;
    }
}

void profile_demo_animal_end(void) {
    if (sampleTick != 0) {
        animalTimings.gridCycles += osGetCount() - animalStart;
    }
}

extern s16 __real_classify_object_visibility(s32, s32, s32, s32, u8, s16, s16, s16, s8, u8);

s16 __wrap_classify_object_visibility(s32 x, s32 z, s32 y, s32 radius, u8 mask,
                                      s16 red, s16 green, s16 blue, s8 arg8, u8 arg9) {
    u32 start;
    s16 result;

    if (!animalHandlerActive) {
        return __real_classify_object_visibility(x, z, y, radius, mask, red, green, blue, arg8, arg9);
    }

    start = osGetCount();
    result = __real_classify_object_visibility(x, z, y, radius, mask, red, green, blue, arg8, arg9);
    animalTimings.visibilityCycles += osGetCount() - start;
    return result;
}

u32 profile_demo_detail_begin(void) {
    return sampleTick != 0 ? osGetCount() : 0;
}

void profile_demo_detail_end(ProfileDemoDetail detail, u32 start) {
    if (sampleTick != 0) {
        detailCycles[detail] += osGetCount() - start;
    }
}

void profile_demo_nav_scan(u32 start, u32 visited, u32 eligible, u32 animal,
                           u32 duplicates, u32 primaryOutside) {
    u32 elapsed;

    if (!animalMovementActive) {
        return;
    }

    elapsed = osGetCount() - start;
    navScan.cycles += elapsed;
    navScan.scans++;
    navScan.visited += visited;
    navScan.eligible += eligible;
    audit.duplicateNodes += duplicates;
    audit.primaryOutsideNodes += primaryOutside;
    if (elapsed > navScan.slowestCycles) {
        navScan.slowestCycles = elapsed;
        navScan.slowestVisited = visited;
        navScan.slowestEligible = eligible;
        navScan.slowestAnimal = animal;
    }
}

void profile_demo_nav_phases(u32 region, u32 scan, u32 distance, u32 stateCycles,
                             u32 animal, u32 state) {
    if (!animalMovementActive) {
        return;
    }

    navPhases.regionCycles += region;
    navPhases.scanCycles += scan;
    navPhases.distanceCycles += distance;
    navPhases.stateCycles += stateCycles;
    if (stateCycles > navPhases.slowestStateCycles) {
        navPhases.slowestStateCycles = stateCycles;
        navPhases.slowestStateAnimal = animal;
        navPhases.slowestState = state;
    }
}

void profile_demo_target_scan(ProfileDemoTargetKind kind, u32 start, u32 visited, u32 roots) {
    ProfileDemoTargetScan *target;

    if (sampleTick == 0) {
        return;
    }
    target = &audit.targets[kind];
    target->cycles += osGetCount() - start;
    target->calls++;
    target->visited += visited;
    target->roots += roots;
}

static void read_thread_clock(u32 thread, ProfileDemoCollisionClock *stamp) {
    u32 dispatch;
    u32 accumulated;
    u32 now;

    // Called by the thread being timed. Retry if it was switched out.
    do {
        dispatch = gProfileDispatchCount;
        accumulated = gProfileThreadCycles[thread];
        now = osGetCount();
    } while (dispatch != gProfileDispatchCount);

    stamp->elapsed = now;
    stamp->cpu = accumulated + (now - dispatch);
}

void profile_demo_audio_switch(ProfileDemoAudioField phase) {
    ProfileDemoCollisionClock stamp;

    read_thread_clock(3, &stamp);
    if (audioPhase != DEMO_AUDIO_UNTIMED) {
        audioTotals[audioPhase] += stamp.cpu - audioPhaseStart;
    }
    audioPhaseStart = stamp.cpu;
    audioPhase = phase;
}

void profile_demo_audio_event(ProfileDemoAudioField field, u32 count) {
    audioTotals[field] += count;
}

void profile_demo_audio_build_begin(void) {
    audioBuildActive = gProfileDemoStatus == 1 && gProfileDemoAudioRecords != NULL;
    if (audioBuildActive) {
        audioBuild.precedingFrameCount = gProfileDemoCount;
        audioBuild.pull = 0;
        audioBuild.chunks = 0;
        audioBuild.voicePull = 0;
        audioBuild.effects = 0;
        audioBuild.voicePulls = 0;
        audioBuild.effectPulls = 0;
#ifdef PROFILE_AUDIO_DETAIL
        audioAuxPull = 0;
#endif
        audioBuild.dma = audioTotals[DEMO_AUDIO_DMA];
        audioBuild.dmaLookups = audioTotals[DEMO_AUDIO_LOOKUPS];
        audioBuild.dmaTransfers = audioTotals[DEMO_AUDIO_TRANSFERS];
        read_thread_clock(3, &audioBuildStart);
    }
    profile_demo_audio_event(DEMO_AUDIO_BUILDS, 1);
    profile_demo_audio_switch(DEMO_AUDIO_SYNTH);
}

void profile_demo_audio_build_end(s32 samples, s32 commands, const ALSynth *synth) {
    ProfileDemoCollisionClock end;
    const ALLink *voice;

    profile_demo_audio_switch(DEMO_AUDIO_UNTIMED);
    if (!audioBuildActive) {
        return;
    }
    audioBuildActive = 0;
    if (gProfileDemoStatus != 1) {
        return;
    }
    read_thread_clock(3, &end);
    if (gProfileDemoAudioCount == PROFILE_DEMO_AUDIO_CAPACITY) {
        gProfileDemoAudioDropped++;
        return;
    }

    audioBuild.wall = end.elapsed - audioBuildStart.elapsed;
    audioBuild.cpu = end.cpu - audioBuildStart.cpu;
    audioBuild.dma = audioTotals[DEMO_AUDIO_DMA] - audioBuild.dma;
    audioBuild.dmaLookups = audioTotals[DEMO_AUDIO_LOOKUPS] - audioBuild.dmaLookups;
    audioBuild.dmaTransfers = audioTotals[DEMO_AUDIO_TRANSFERS] - audioBuild.dmaTransfers;
    audioBuild.samples = samples;
    audioBuild.commands = commands;
    audioBuild.allocatedVoices = 0;
    for (voice = synth->pAllocList.next; voice != NULL &&
         audioBuild.allocatedVoices < synth->numPVoices; voice = voice->next) {
        audioBuild.allocatedVoices++;
    }
    gProfileDemoAudioRecords[gProfileDemoAudioCount] = audioBuild;
    gProfileDemoAudioCount++;
}

typedef Acmd *(*ProfileAudioPull)(struct ALFilter_s *, s16 *, s32, s32, Acmd *);

static Acmd *profile_audio_pull(ProfileAudioPull pull, struct ALFilter_s *filter,
                                s16 *out, s32 samples, s32 offset, Acmd *commands,
                                u32 *total, u32 *nested) {
    ProfileDemoCollisionClock start;
    ProfileDemoCollisionClock end;
    u32 dmaStart;
    u32 nestedStart;

    dmaStart = audioTotals[DEMO_AUDIO_DMA];
    nestedStart = nested != NULL ? *nested : 0;
    read_thread_clock(3, &start);
    commands = pull(filter, out, samples, offset, commands);
    read_thread_clock(3, &end);
    *total += (end.cpu - start.cpu) - (audioTotals[DEMO_AUDIO_DMA] - dmaStart);
    if (nested != NULL) {
        *total -= *nested - nestedStart;
    }
    return commands;
}

extern Acmd *__real_alSavePull(struct ALFilter_s *, s16 *, s32, s32, Acmd *);

Acmd *__wrap_alSavePull(struct ALFilter_s *filter, s16 *out,
                           s32 samples, s32 offset, Acmd *commands) {
    if (!audioBuildActive) {
        return __real_alSavePull(filter, out, samples, offset, commands);
    }
    audioBuild.chunks++;
    return profile_audio_pull(__real_alSavePull, filter, out, samples, offset,
                              commands, &audioBuild.pull, NULL);
}

#ifdef PROFILE_AUDIO_DETAIL
extern Acmd *__real_alEnvmixerPull(struct ALFilter_s *, s16 *, s32, s32, Acmd *);

Acmd *__wrap_alEnvmixerPull(struct ALFilter_s *filter, s16 *out,
                           s32 samples, s32 offset, Acmd *commands) {
    if (!audioBuildActive) {
        return __real_alEnvmixerPull(filter, out, samples, offset, commands);
    }
    audioBuild.voicePulls++;
    return profile_audio_pull(__real_alEnvmixerPull, filter, out, samples, offset,
                              commands, &audioBuild.voicePull, NULL);
}

extern Acmd *__real_alAuxBusPull(struct ALFilter_s *, s16 *, s32, s32, Acmd *);

Acmd *__wrap_alAuxBusPull(struct ALFilter_s *filter, s16 *out,
                           s32 samples, s32 offset, Acmd *commands) {
    if (!audioBuildActive) {
        return __real_alAuxBusPull(filter, out, samples, offset, commands);
    }
    return profile_audio_pull(__real_alAuxBusPull, filter, out, samples, offset,
                              commands, &audioAuxPull, NULL);
}

// The effects filter pulls the aux bus first. Charge that work separately.
extern Acmd *__real_alFxPull(struct ALFilter_s *, s16 *, s32, s32, Acmd *);

Acmd *__wrap_alFxPull(struct ALFilter_s *filter, s16 *out,
                           s32 samples, s32 offset, Acmd *commands) {
    if (!audioBuildActive) {
        return __real_alFxPull(filter, out, samples, offset, commands);
    }
    audioBuild.effectPulls++;
    return profile_audio_pull(__real_alFxPull, filter, out, samples, offset,
                              commands, &audioBuild.effects, &audioAuxPull);
}

#endif

void profile_demo_collision_clock(ProfileDemoCollisionClock *stamp) {
    read_thread_clock(7, stamp);
}

void profile_demo_collision_pass(const ProfileDemoCollisionClock *start,
                                 const ProfileDemoCollisionPass *pass,
                                 const ProfileDemoCollisionDetail *detail) {
    if (sampleTick != 0) {
        ProfileDemoCollisionClock end;

        profile_demo_collision_clock(&end);
        audit.collision = *pass;
        audit.collision.cycles = end.elapsed - start->elapsed;
        collisionDetail = *detail;
        collisionDetail.cpuCycles = end.cpu - start->cpu;
    }
}

// These calls are measured only within the shared movement scope. Some
// are also used by other systems that are outside this breakdown.
#define PROFILE_MOVEMENT_CALL(function, detail) \
    extern void __real_##function(void); \
    void __wrap_##function(void) { \
        u32 start; \
        if (!animalMovementActive) { \
            __real_##function(); \
            return; \
        } \
        start = osGetCount(); \
        __real_##function(); \
        profile_demo_detail_end(detail, start); \
    }

PROFILE_MOVEMENT_CALL(func_80309F38_71B5E8, DEMO_NPC_NAVIGATION)
PROFILE_MOVEMENT_CALL(func_802A935C_6BAA0C, DEMO_NPC_MOVEMENT)
PROFILE_MOVEMENT_CALL(func_802AA0A0_6BB750, DEMO_NPC_IDLE_DAMAGE)
PROFILE_MOVEMENT_CALL(func_802A78CC_6B8F7C, DEMO_PLAYER_MOVEMENT)
PROFILE_MOVEMENT_CALL(func_802AAAB0_6BC160, DEMO_PLAYER_STATE)

extern s32 __real_resolve_movement_and_collision(Entity *entity);

s32 __wrap_resolve_movement_and_collision(Entity *entity) {
    u32 start;
    s32 result;

    if (!animalMovementActive) {
        return __real_resolve_movement_and_collision(entity);
    }

    start = osGetCount();
    result = __real_resolve_movement_and_collision(entity);
    profile_demo_detail_end(DEMO_COLLISION_RESOLVER, start);
    return result;
}
