#ifndef SSSV_PROFILE_DEMO_H
#define SSSV_PROFILE_DEMO_H

#include <ultra64.h>
#include <PR/libaudio.h>

#define PROFILE_DEMO_FALLBACK_FIRST_TICK 192
#define PROFILE_DEMO_FALLBACK_BYTES 3888
#if defined(PROFILE_DEMO_FISHY)
#define PROFILE_DEMO_ATTRACT_INDEX 4
#define PROFILE_DEMO_LEVEL SOMETHING_FISHY
#elif defined(PROFILE_DEMO_ARCTIC)
#define PROFILE_DEMO_ATTRACT_INDEX 3
#define PROFILE_DEMO_LEVEL PINBALL_BLIZZARD
#else
#define PROFILE_DEMO_ATTRACT_INDEX 2
#define PROFILE_DEMO_LEVEL HAVE_A_NICE_DAY
#endif

typedef enum {
    DEMO_FRAME_PREP,
    DEMO_RENDER_SETUP,
    DEMO_STARFIELD_AND_FRAME_STATE,
    DEMO_WATER_AND_MAP_UPDATE,
    DEMO_COLLISION_AND_ANIMATION,
    DEMO_PARTICLES,
    DEMO_TAILS_AND_VIEWPORT,
    DEMO_ANIMALS,
    DEMO_OBJECT_DRAW,
    DEMO_OPAQUE_WORLD,
    DEMO_WATER_DRAW,
    DEMO_TRANSLUCENT_WORLD,
    DEMO_EFFECTS_AND_HUD,
    DEMO_CAMERA_TERRAIN,
    DEMO_FRAME_TAIL,
    DEMO_PHASE_COUNT
} ProfileDemoPhase;

typedef enum {
    DEMO_NPC_NAVIGATION,
    DEMO_NPC_MOVEMENT,
    DEMO_NPC_IDLE_DAMAGE,
    DEMO_PLAYER_MOVEMENT,
    DEMO_PLAYER_STATE,
    DEMO_COLLISION_RESOLVER,
    DEMO_DOG_VISIBLE_UPDATE,
    DEMO_DOG_MODEL_DRAW,
    DEMO_DOG_SHADOW_AND_SPHERES,
    DEMO_DETAIL_COUNT
} ProfileDemoDetail;

typedef struct {
    u32 movementCycles;
    u32 handlerCycles;
    u32 visibilityCycles;
    u32 gridCycles;
    u32 processed;
    u32 withModelMatrix;
} ProfileDemoAnimals;

typedef struct {
    u32 handlerCycles;
    u32 calls;
    u32 withModelMatrix;
} ProfileDemoSpecies;

typedef struct {
    u32 cycles;
    u32 scans;
    u32 visited;
    u32 eligible;
    u32 slowestCycles;
    u32 slowestVisited;
    u32 slowestEligible;
    u32 slowestAnimal;
} ProfileDemoNavScan;

typedef enum {
    DEMO_TARGET_GENERAL,
    DEMO_TARGET_SCORPION,
    DEMO_TARGET_COUNT
} ProfileDemoTargetKind;

typedef struct {
    u32 cycles;
    u32 calls;
    u32 visited;
    u32 roots;
} ProfileDemoTargetScan;

typedef struct {
    u32 cycles;
    u32 pairs;
    u32 hitboxTests;
    u32 busiestCell;
    u32 busiestPairs;
} ProfileDemoCollisionPass;

typedef struct {
    u32 duplicateNodes;
    u32 primaryOutsideNodes;
    ProfileDemoTargetScan targets[DEMO_TARGET_COUNT];
    ProfileDemoCollisionPass collision;
} ProfileDemoAudit;

typedef struct {
    u32 regionCycles;
    u32 scanCycles;
    u32 distanceCycles;
    u32 stateCycles;
    u32 slowestStateCycles;
    u32 slowestStateAnimal;
    u32 slowestState;
} ProfileDemoNavPhases;

typedef struct {
    u32 primaryPairs;
    u32 categoryPairs;
    u32 overlapPairs;
    u32 hitboxCycles;
    u32 responseCycles;
    u32 contacts;
    u32 boundsCycles;
    u32 cpuCycles;
    u32 boundsCpuCycles;
    u32 hitboxCpuCycles;
    u32 responseCpuCycles;
} ProfileDemoCollisionDetail;

typedef struct {
    u32 elapsed;
    u32 cpu;
} ProfileDemoCollisionClock;

typedef enum {
    DEMO_THREAD_FRAME,
    DEMO_THREAD_AUDIO,
    DEMO_THREAD_SCHEDULER,
    DEMO_THREAD_GAME,
    DEMO_THREAD_RUMBLE,
    DEMO_THREAD_IDLE,
    DEMO_THREAD_OTHER,
    DEMO_THREAD_COUNT
} ProfileDemoThread;

typedef enum {
    DEMO_AUDIO_SYNTH,
    DEMO_AUDIO_DMA,
    DEMO_AUDIO_BUILDS,
    DEMO_AUDIO_TASKS,
    DEMO_AUDIO_LOOKUPS,
    DEMO_AUDIO_TRANSFERS,
    DEMO_AUDIO_FIELD_COUNT,
    DEMO_AUDIO_UNTIMED = DEMO_AUDIO_FIELD_COUNT
} ProfileDemoAudioField;

typedef struct {
    u32 tick;
    u32 frameCycles;
    u32 phaseCycles[DEMO_PHASE_COUNT];
    ProfileDemoAnimals animals;
    u32 detailCycles[DEMO_DETAIL_COUNT];
    ProfileDemoNavScan navScan;
    ProfileDemoAudit audit;
    ProfileDemoNavPhases navPhases;
    ProfileDemoCollisionDetail collisionDetail;
    u32 threadCycles[DEMO_THREAD_COUNT];
    u32 audio[DEMO_AUDIO_FIELD_COUNT];
    u32 mainCommands;
    u32 layerCommands;
    u32 input;
    u32 playerXZ;
} ProfileDemoFrame;

#define PROFILE_DEMO_FALLBACK_FRAMES (PROFILE_DEMO_FALLBACK_BYTES / sizeof(ProfileDemoFrame))

typedef union {
    ProfileDemoFrame frames[PROFILE_DEMO_FALLBACK_FRAMES];
    u8 bytes[PROFILE_DEMO_FALLBACK_BYTES];
} ProfileDemoStorage;

extern ProfileDemoStorage gProfileDemoFrames;
extern volatile u32 gProfileDemoCount;
extern volatile u32 gProfileDemoStatus;

void profile_demo_frame_begin(void);
void profile_demo_input(void);
void profile_demo_phase_end(ProfileDemoPhase phase);
void profile_demo_frame_end(void);
void profile_demo_finished(void);
void profile_demo_animal_begin(void);
void profile_demo_animal_handler_begin(s16 species);
void profile_demo_animal_handler_end(void);
void profile_demo_animal_end(void);
u32 profile_demo_detail_begin(void);
void profile_demo_detail_end(ProfileDemoDetail detail, u32 start);
void profile_demo_nav_scan(u32 start, u32 visited, u32 eligible, u32 animal,
                           u32 duplicates, u32 primaryOutside);
void profile_demo_nav_phases(u32 region, u32 scan, u32 distance, u32 stateCycles,
                             u32 animal, u32 state);
void profile_demo_target_scan(ProfileDemoTargetKind kind, u32 start, u32 visited, u32 roots);
void profile_demo_audio_build_begin(void);
void profile_demo_audio_build_end(s32 samples, s32 commands, const ALSynth *synth);
void profile_demo_audio_switch(ProfileDemoAudioField phase);
void profile_demo_audio_event(ProfileDemoAudioField field, u32 count);
void profile_demo_collision_clock(ProfileDemoCollisionClock *stamp);
void profile_demo_collision_pass(const ProfileDemoCollisionClock *start,
                                 const ProfileDemoCollisionPass *pass,
                                 const ProfileDemoCollisionDetail *detail);

#endif
