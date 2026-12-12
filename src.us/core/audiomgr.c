#include <ultra64.h>
#include <assert.h>
#include "common.h"

#include "audio.h"
#include "simple.h"

#ifdef PROFILE_DEMO
#include "debug/demo.h"
#elif defined(PROFILE)
#include "debug/debug.h"
#endif

#if defined(OPTIMIZE) && defined(__GNUC__)
// Relevant fields of the envelope mixer in the bundled libultra_rom.a.
typedef struct {
    u8 pad00[0x30];
    s32 segmentProgress;
    s32 segmentEnd;
    u8 pad38[4];
    void *pendingUpdate;
    u8 pad40[8];
    s32 motion;
} AudioEnvMixer;

extern Acmd *__real_alEnvmixerPull(struct ALFilter_s *, s16 *, s32, s32, Acmd *);

Acmd *__wrap_alEnvmixerPull(struct ALFilter_s *filter, s16 *out,
                           s32 samples, s32 offset, Acmd *commands) {
    AudioEnvMixer *mixer = (AudioEnvMixer *)filter;

    // An empty update queue and stopped motion skip the source and emit no
    // commands. Preserve the original pull's final signed progress clamp.
    if (mixer->pendingUpdate == NULL && mixer->motion == AL_STOPPED) {
        if (mixer->segmentEnd < mixer->segmentProgress) {
            mixer->segmentProgress = mixer->segmentEnd;
        }
        return commands;
    }
    return __real_alEnvmixerPull(filter, out, samples, offset, commands);
}
#endif

/****  type define's for structures unique to audiomgr ****/
typedef union {
    struct {
        short     type;
    } gen;
    struct {
        short     type;
        struct    AudioInfo_s *info;
    } done;
    OSScMsg       app;
} AudioMsg;

typedef struct AudioInfo_s {
    /* 0x00 */ short         *data;          /* Output data pointer */
    /* 0x02 */ short         frameSamples;   /* # of samples synthesized in this frame */
    /* 0x04 */ OSScTask      task;           /* scheduler structure */
#ifdef SSSV
    /* 0x08 */ s32 unk8;
    /* 0x0C */ s32 unkC;
    /* 0x10 */ s32 unk10;
    /* 0x14 */ s32 unk14;
#endif
    AudioMsg      msg;            /* completion message */
} AudioInfo;

#ifdef PROFILE_AUDIO_TIMING
#define AUDIO_TIMING_CAPACITY 8192

typedef struct {
    u32 retraceReceived;
    u32 submitTime;
    u32 waitStart;
    u32 taskDone;
    s32 samplesBeforeSubmit;
    s32 samplesAfterSubmit;
    s32 samplesAtDone;
    s32 submitResult; // -2 means there was no previous buffer to submit
    s32 requestedSamples;
    s32 queuedMessages;
    u32 taskSubmitted;
    u32 rspStart;
    u32 schedulerSpEvent;
    u32 replySent;
    u32 retraceFrame;
} AudioTiming;

// Use uncached expansion RAM so GDB can read completed records while paused.
volatile AudioTiming *gAudioTimingRecords;
volatile u32 gAudioTimingCount;
const u32 gAudioTimingCapacity = AUDIO_TIMING_CAPACITY;
const u32 gAudioTimingRecordSize = sizeof(AudioTiming);
static volatile AudioTiming audioTiming;
#endif

typedef struct {
    Acmd          *ACMDList[NUM_ACMD_LISTS];
    AudioInfo     *audioInfo[NUM_OUTPUT_BUFFERS];
    OSThread      thread;
    OSMesgQueue   audioFrameMsgQ;
    OSMesg        audioFrameMsgBuf[MAX_MESGS];
    OSMesgQueue   audioReplyMsgQ;
    OSMesg        audioReplyMsgBuf[MAX_MESGS];
    ALGlobals     g;
} AMAudioMgr;

typedef struct
{
    ALLink        node;
    u32           startAddr;
    u32           lastFrame;
    char          *ptr;
} AMDMABuffer;

typedef struct
{
    u8            initialized;
    AMDMABuffer   *firstUsed;
    AMDMABuffer   *firstFree;
} AMDMAState;

/**** audio manager globals ****/
#if 0
OSSched         sc;
OSMesgQueue     *sched_cmdQ; // 0x8023d408
#endif

AMAudioMgr      __am;       // 0x8023F410

#ifdef PROFILE_AUDIO_TIMING
extern void __real_osSpTaskStartGo(OSTask *task);
extern s32 __real_osRecvMesg(OSMesgQueue *queue, OSMesg *message, s32 flags);
extern s32 __real_osSendMesg(OSMesgQueue *queue, OSMesg message, s32 flags);

void __wrap_osSpTaskStartGo(OSTask *task) {
    if (task->t.type == M_AUDTASK) {
        audioTiming.rspStart = osGetCount();
    }
    __real_osSpTaskStartGo(task);
}

s32 __wrap_osRecvMesg(OSMesgQueue *queue, OSMesg *message, s32 flags) {
    s32 result = __real_osRecvMesg(queue, message, flags);

    // libultra's scheduler registers message 667 for OS_EVENT_SP.
    if (result == 0 && queue == &sc.interruptQ && (u32)*message == 667 &&
        sc.curRSPTask != NULL && sc.curRSPTask->list.t.type == M_AUDTASK) {
        audioTiming.schedulerSpEvent = osGetCount();
    }
    return result;
}

s32 __wrap_osSendMesg(OSMesgQueue *queue, OSMesg message, s32 flags) {
    if (queue == &__am.audioReplyMsgQ) {
        audioTiming.replySent = osGetCount();
    }
    return __real_osSendMesg(queue, message, flags);
}
#endif

static u64      audioStack[AUDIO_STACKSIZE/sizeof(u64)]; // 0x80241358

AMDMAState      dmaState;                   // 0x80241758
AMDMABuffer     dmaBuffs[NUM_DMA_BUFFERS];  // 0x80241768
u32             audFrameCt = 0;
s16             nextDMA = 0;
s16             curAcmdList = 0;
#ifdef SSSV
s16             minFrameSize;               // 0x80241D08
s16             frameSize;                  // 0x80241D0A
s16             maxFrameSize;               // 0x80241D0C
u16             D_80241D0E;                 // 0x80241D0E
#else
u32             frameSize;
u32             minFrameSize;
u32             maxFrameSize;
u32             maxRSPCmds;
#endif

/** Queues and storage for use with audio DMA's ****/
static OSIoMesg        audDMAIOMesgBuf[NUM_DMA_MESSAGES]; // NUM_DMA_MESSAGES      // 0x80241d10
static OSMesgQueue     audDMAMessageQ;                                             // 0x802423d0
static OSMesg          audDMAMessageBuf[NUM_DMA_MESSAGES]; // NUM_DMA_MESSAGES     // 0x802423e8

static u8              D_80242508[AUDIO_HEAP_SIZE]; // base of heap

static ALBankFile     *D_802862F8;
static ALBankFile     *D_802862FC;
static ALBank         *D_80286300;
static ALBank         *D_80286304;
static ALSeqFile      *D_80286308;
static ALSeqFile      *D_8028630C;
static ALSndPlayer    *D_80286310;
static u8             *D_80286314[1];
static s32             D_80286318; // pad
static Sound      *D_8028631C;
static Sound      *D_80286320;
       ALHeap          D_80286328;

static Sound      *D_80286338[20];
static s16             D_80286388[20];
static u8              D_802863B0[20]; // sndSlotState
static s32             D_802863C4; // pad
       ALSeqPlayer    *D_802863C8[1];
       ALCSeq         *D_802863CC[1];

static u8              D_802863D0[0x88]; // padding

       u8              D_80286458;
       s16             gSpeakerUpdatesThisFrame;
       s16             gCurrentMusicTrack;
static ALCSeqMarker    D_80286460;

// .data

static s16 D_8015468C = 0; // max of 21
static u8  D_80154690[24] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 8, 0, 0, 0, 8, 0, 0,
};
static s8  D_801546A8[1] = {0};
static f32 D_801546AC[1] = {0};
static f32 D_801546B0[1] = {0};
static f32 D_801546B4[1] = {0};
static f32 D_801546B8[1] = {0};
static s8  D_801546BC = 0;
static f32 D_801546C0 = 0;
static f32 D_801546C4 = 0;
static f32 D_801546C8 = 0;
static f32 D_801546CC = 0;
       f32 gMusicVolume = 1.0f;
       f32 gSfxVolume = 1.0f;
       s16 gMusicVolumeScale = 2048;
static s16 D_801546DC = 2048;
       s16 D_801546E0 = 0;
static s32 D_801546E4 = 0;

#include "pitch.h"              // D_801546E8
#include "unk0.h"               // D_80154C4C
#include "volume.h"             // D_801550F8

static s32 gAudioInitialized = 0;
static s32 D_80155158 = -1;
static s32 D_8015515C = -1;     // always -1
       s32 D_80155160 = -0;
       s8  D_80155164[2] = {-1, 0};
       s8  D_80155168[2] = { 0, 0};
static s16 D_8015516C[2] = {-1, 0};
       s8  D_80155170 = -1;            // always -1
       s8  D_80155174 = 0;
static u8  D_80155178 = 0;      // wet/dry mix
       f32 gMusicSpeakerVolumeScale = 0;
static s16  D_80155180 = 0;
static s16  D_80155184 = 0;     // music track change delay?
static s16  D_80155188 = -99;   // targetMusicTrack

/**** private routines ****/
void __amMain(void *arg); // static
s32  __amDMA(s32 addr, s32 len, void *state); // static
ALDMAproc __amDmaNew(AMDMAState **state); // static
u32  __amHandleFrameMsg(AudioInfo *, AudioInfo *); // static
void __amHandleDoneMsg(AudioInfo *); // // static
void __clearAudioDMA(void); // static

#ifdef SSSV
void amCreateAudioMgr(ALSynConfig *c, OSPri pri)
#else
void amCreateAudioMgr(ALSynConfig *c, OSPri pri, amConfig *amc)
#endif
{
#ifdef SSSV
    s32     i;
#else
    u32     i;
#endif
    f32     fsize;

    dmaState.initialized = FALSE;    /* Reset this before the first call to __amDmaNew */

    c->dmaproc    = __amDmaNew;
#ifdef SSSV
    c->outputRate = osAiSetFrequency(32000);
#else
    c->outputRate = osAiSetFrequency(amc->outputRate);
#endif

    /*
     * Calculate the frame sample parameters from the
     * video field rate and the output rate
     */
#ifdef SSSV
    fsize = (f32) 1 * c->outputRate / gRefreshRate;
#else
    fsize = (f32) amc->framesPerField * c->outputRate / (f32) 60;
#endif
    frameSize = fsize;
    if (frameSize < fsize)
        frameSize++;
    if (frameSize & 0xf)
        frameSize = (frameSize & ~0xf) + 0x10;
    minFrameSize = frameSize - 16;
    maxFrameSize = frameSize + EXTRA_SAMPLES + 16;

    alInit(&__am.g, c);

    dmaBuffs[0].node.prev = 0;
    dmaBuffs[0].node.next = 0;
    for (i=0; i<NUM_DMA_BUFFERS-1; i++)
    {
        alLink((ALLink*)&dmaBuffs[i+1],(ALLink*)&dmaBuffs[i]);
        dmaBuffs[i].ptr = alHeapAlloc(c->heap, 1, DMA_BUFFER_LENGTH);
    }
    /* last buffer already linked, but still needs buffer */
    dmaBuffs[i].ptr = alHeapAlloc(c->heap, 1, DMA_BUFFER_LENGTH);

    for(i=0;i<NUM_ACMD_LISTS;i++)
        __am.ACMDList[i] = (Acmd*)alHeapAlloc(c->heap, 1,
#ifdef SSSV
                            16000);
#else
                            amc->maxACMDSize * sizeof(Acmd));

    maxRSPCmds = amc->maxACMDSize;
#endif

    /**** initialize the done messages ****/
    for (i = 0; i < NUM_OUTPUT_BUFFERS; i++)
    {
        __am.audioInfo[i] = (AudioInfo *)alHeapAlloc(c->heap, 1,
                                                     sizeof(AudioInfo));
        __am.audioInfo[i]->msg.done.type = OS_SC_DONE_MSG;
        __am.audioInfo[i]->msg.done.info = __am.audioInfo[i];
        __am.audioInfo[i]->data = alHeapAlloc(c->heap, 1, 4*maxFrameSize);
    }

    osCreateMesgQueue(&__am.audioReplyMsgQ, __am.audioReplyMsgBuf, MAX_MESGS);
    osCreateMesgQueue(&__am.audioFrameMsgQ, __am.audioFrameMsgBuf, MAX_MESGS);
    osCreateMesgQueue(&audDMAMessageQ, audDMAMessageBuf, NUM_DMA_MESSAGES);

    osCreateThread(&__am.thread, 3, __amMain, 0,
                   (void *)(audioStack+AUDIO_STACKSIZE/sizeof(u64)), pri);
    osStartThread(&__am.thread);
}

void __amMain(void *arg)
{
    u32         validTask;
    u32         done = 0;
    AudioMsg    *msg;
    AudioInfo   *lastInfo = 0;
    OSScClient  client;
#ifdef SSSV
    static s16  errorCount; // D_8028654C
#endif

    osScAddClient(&sc, &client, &__am.audioFrameMsgQ);
#ifdef PROFILE_AUDIO_TIMING
    if (osMemSize >= 0x800000) {
        gAudioTimingRecords = OS_PHYSICAL_TO_K1(0x400000);
    }
#endif
#ifdef SSSV
    errorCount = 0;
#endif

    while (!done)
    {
#ifdef SSSV
        if (errorCount != 0) {
            errorCount = (s16) (errorCount + 1);
        }
        if (errorCount > 20) {
            done = 1;
        }
#endif
        (void) osRecvMesg(&__am.audioFrameMsgQ, (OSMesg *)&msg, OS_MESG_BLOCK);

        switch (msg->gen.type)
        {
            case (OS_SC_RETRACE_MSG):
#ifdef PROFILE_AUDIO_TIMING
                audioTiming.retraceReceived = osGetCount();
                audioTiming.queuedMessages = __am.audioFrameMsgQ.validCount;
                audioTiming.waitStart = 0;
                audioTiming.taskDone = 0;
                audioTiming.samplesAtDone = -1;
                audioTiming.taskSubmitted = 0;
                audioTiming.rspStart = 0;
                audioTiming.schedulerSpEvent = 0;
                audioTiming.replySent = 0;
                audioTiming.retraceFrame = sc.frameCount;
#endif
                validTask = __amHandleFrameMsg(__am.audioInfo[audFrameCt % 3],
                                               lastInfo);
                if(validTask)
                {
                    /* wait for done message */
#ifdef PROFILE_AUDIO_TIMING
                    audioTiming.waitStart = osGetCount();
#endif
                    osRecvMesg(&__am.audioReplyMsgQ, (OSMesg *)&msg,
                               OS_MESG_BLOCK);
                    __amHandleDoneMsg(msg->done.info);
                    lastInfo = msg->done.info;
                }
#ifdef PROFILE_AUDIO_TIMING
                if (gAudioTimingRecords != NULL) {
                    gAudioTimingRecords[gAudioTimingCount & (AUDIO_TIMING_CAPACITY - 1)] = audioTiming;
                    gAudioTimingCount++;
                }
#endif
                break;

            case (OS_SC_PRE_NMI_MSG):
                /* what should we really do here? quit? ramp down volume? */
#ifdef SSSV
                errorCount = 1;
#endif
                break;

            case (QUIT_MSG):
                done = 1;
                break;

            default:
                break;
        }
    }

    alClose(&__am.g);
#ifdef SSSV
    do {} while (TRUE);
#endif
}

u32 __amHandleFrameMsg(AudioInfo *info, AudioInfo *lastInfo)
{
    s16 *audioPtr;
    Acmd *cmdp;
    s32 cmdLen;
    int samplesLeft = 0;
    OSScTask *t;
#ifdef SSSV
    s32 pad[2];
#endif

#ifdef PROFILE
    u32 profileStart = osGetCount();
#endif

#ifdef PROFILE_DEMO
    profile_demo_audio_switch(DEMO_AUDIO_DMA);
#endif
    __clearAudioDMA(); /* call once a frame, before doing alAudioFrame */
#ifdef PROFILE_DEMO
    profile_demo_audio_switch(DEMO_AUDIO_UNTIMED);
#endif

    audioPtr = (s16 *) osVirtualToPhysical(info->data);

#ifdef PROFILE_AUDIO_TIMING
    audioTiming.submitTime = osGetCount();
    audioTiming.samplesBeforeSubmit = osAiGetLength() >> 2;
    audioTiming.submitResult = lastInfo ? osAiSetNextBuffer(lastInfo->data, lastInfo->frameSamples << 2) : -2;
#else
    if (lastInfo)
        osAiSetNextBuffer(lastInfo->data, lastInfo->frameSamples<<2);
#endif


    /* calculate how many samples needed for this frame to keep the DAC full */
    /* this will vary slightly frame to frame, must recalculate every frame */
    samplesLeft = osAiGetLength() >> 2; /* divide by four, to convert bytes */
                                        /* to stereo 16 bit samples */
    info->frameSamples = (16 + (frameSize - samplesLeft + EXTRA_SAMPLES)) & ~0xf;
    if(info->frameSamples < minFrameSize)
        info->frameSamples = minFrameSize;

#ifdef PROFILE_AUDIO_TIMING
    audioTiming.samplesAfterSubmit = samplesLeft;
    audioTiming.requestedSamples = info->frameSamples;
#endif
#ifdef PROFILE_DEMO
    profile_demo_audio_build_begin();
#endif
    cmdp = alAudioFrame(__am.ACMDList[curAcmdList], &cmdLen, audioPtr,
                        info->frameSamples);
#ifdef PROFILE_DEMO
    profile_demo_audio_build_end(info->frameSamples, cmdLen, &__am.g.drvr);
#endif

    if(cmdLen == 0)  /* no task produced, return zero to show no valid task */
        return 0;

    t = &info->task;

    t->next      = 0;                    /* paranoia */
    t->msgQ      = &__am.audioReplyMsgQ; /* reply to when finished */
    t->msg       = (OSMesg)&info->msg;   /* reply with this message */
    t->flags     = OS_SC_NEEDS_RSP;

    t->list.t.data_ptr    = (u64 *) __am.ACMDList[curAcmdList];
    t->list.t.data_size   = (cmdp - __am.ACMDList[curAcmdList]) * sizeof(Acmd);
    t->list.t.type  = M_AUDTASK;
    t->list.t.ucode_boot = (u64 *)rspbootTextStart;
    t->list.t.ucode_boot_size =
        ((int) rspbootTextEnd - (int) rspbootTextStart);
#ifdef SSSV
    t->list.t.flags = 0;
#else
    t->list.t.flags = OS_TASK_DP_WAIT;
#endif
    t->list.t.ucode = (u64 *) aspMainTextStart;
    t->list.t.ucode_data = (u64 *) aspMainDataStart;
    t->list.t.ucode_data_size = SP_UCODE_DATA_SIZE;
    t->list.t.dram_stack = (u64 *) NULL;
    t->list.t.dram_stack_size = 0;
    t->list.t.output_buff = (u64 *) NULL;
    t->list.t.output_buff_size = 0;
    t->list.t.yield_data_ptr = NULL;
    t->list.t.yield_data_size = 0;

#ifdef PROFILE
    profile_audio_build(osGetCount() - profileStart);
#endif

#ifdef PROFILE_DEMO
    profile_demo_audio_event(DEMO_AUDIO_TASKS, 1);
#endif
#ifdef SSSV
#ifdef PROFILE_AUDIO_TIMING
    audioTiming.taskSubmitted = osGetCount();
#endif
    osSendMesg(osScGetCmdQ(&sc), (OSMesg) &t->next, OS_MESG_BLOCK);
#else
    osSendMesg(sched_cmdQ, (OSMesg) t, OS_MESG_BLOCK);
#endif
    curAcmdList ^= 1; /* swap which acmd list you use each frame */

    return 1;
}

void __amHandleDoneMsg(AudioInfo *info)
{
    s32    samplesLeft;
    static int firstTime = 1;

#ifdef PROFILE_AUDIO_TIMING
    audioTiming.taskDone = osGetCount();
#endif
    samplesLeft = osAiGetLength()>>2;
#ifdef PROFILE_AUDIO_TIMING
    audioTiming.samplesAtDone = samplesLeft;
#endif
    if (samplesLeft == 0 && !firstTime)
    {
        PRINTF("audio: ai out of samples\n");
        firstTime = 0;
    }
}

s32 __amDMA(s32 addr, s32 len, void *state)
{
    void            *foundBuffer;
    s32             delta, addrEnd, buffEnd;
    AMDMABuffer     *dmaPtr, *lastDmaPtr;

    lastDmaPtr = 0;
    dmaPtr = dmaState.firstUsed;
    addrEnd = addr+len;

    /* first check to see if a currently existing buffer contains the
       sample that you need.  */

    while(dmaPtr)
    {
        buffEnd = dmaPtr->startAddr + DMA_BUFFER_LENGTH;
        if(dmaPtr->startAddr > addr) /* since buffers are ordered */
            break;                   /* abort if past possible */

        else if(addrEnd <= buffEnd) /* yes, found a buffer with samples */
        {
            dmaPtr->lastFrame = audFrameCt; /* mark it used */
            foundBuffer = dmaPtr->ptr + addr - dmaPtr->startAddr;
            return (int) osVirtualToPhysical(foundBuffer);
        }
        lastDmaPtr = dmaPtr;
        dmaPtr = (AMDMABuffer*)dmaPtr->node.next;
    }

    /* get here, and you didn't find a buffer, so dma a new one */

    /* get a buffer from the free list */
    dmaPtr = dmaState.firstFree;

    /*
     * if you get here and dmaPtr is null, send back the a bogus
     * pointer, it's better than nothing
     */
    if(!dmaPtr)
        return osVirtualToPhysical(dmaState.firstUsed);

    dmaState.firstFree = (AMDMABuffer*)dmaPtr->node.next;
    alUnlink((ALLink*)dmaPtr);

    /* add it to the used list */
    if(lastDmaPtr) /* if you have other dmabuffers used, add this one */
    {              /* to the list, after the last one checked above */
        alLink((ALLink*)dmaPtr,(ALLink*)lastDmaPtr);
    }
    else if(dmaState.firstUsed) /* if this buffer is before any others */
    {                           /* jam at begining of list */
        lastDmaPtr = dmaState.firstUsed;
        dmaState.firstUsed = dmaPtr;
        dmaPtr->node.next = (ALLink*)lastDmaPtr;
        dmaPtr->node.prev = 0;
        lastDmaPtr->node.prev = (ALLink*)dmaPtr;
    }
    else /* no buffers in list, this is the first one */
    {
        dmaState.firstUsed = dmaPtr;
        dmaPtr->node.next = 0;
        dmaPtr->node.prev = 0;
    }

    foundBuffer = dmaPtr->ptr;
    delta = addr & 0x1;
    addr -= delta;
    dmaPtr->startAddr = addr;
    dmaPtr->lastFrame = audFrameCt;  /* mark it */
    osPiStartDma(&audDMAIOMesgBuf[nextDMA++], OS_MESG_PRI_NORMAL, OS_READ,
                 (u32)addr, foundBuffer, DMA_BUFFER_LENGTH, &audDMAMessageQ);

    return (int) osVirtualToPhysical(foundBuffer) + delta;
}


#ifdef PROFILE_DEMO
static s32 profile_sample_dma(s32 addr, s32 len, void *state)
{
    s16 previous = nextDMA;
    s32 result;

    profile_demo_audio_switch(DEMO_AUDIO_DMA);
    result = __amDMA(addr, len, state);
    profile_demo_audio_switch(DEMO_AUDIO_SYNTH);
    profile_demo_audio_event(DEMO_AUDIO_LOOKUPS, 1);
    profile_demo_audio_event(DEMO_AUDIO_TRANSFERS, nextDMA - previous);
    return result;
}
#endif

ALDMAproc __amDmaNew(AMDMAState **state)
{
    int         i;

    if(!dmaState.initialized)  /* only do this once */
    {
        dmaState.firstUsed = 0;
        dmaState.firstFree = &dmaBuffs[0];
        dmaState.initialized = 1;
    }

    *state = &dmaState;  /* state is never used in this case */

#ifdef PROFILE_DEMO
    return profile_sample_dma;
#else
    return __amDMA;
#endif
}

void __clearAudioDMA(void)
{
    u32          i;
    OSIoMesg     *iomsg;
    AMDMABuffer  *dmaPtr,*nextPtr;

    /*
     * Don't block here. If dma's aren't complete, you've had an audio
     * overrun. (Bad news, but go for it anyway, and try and recover.
     */
    for (i=0; i<nextDMA; i++)
    {
        if (osRecvMesg(&audDMAMessageQ,(OSMesg *)&iomsg,OS_MESG_NOBLOCK) == -1)
            PRINTF("Dma not done\n");

#ifndef _FINALROM
        if (logging)
            osLogEvent(log, 17, 2, iomsg->devAddr, iomsg->size);
#endif
    }

    dmaPtr = dmaState.firstUsed;
    while(dmaPtr)
    {
        nextPtr = (AMDMABuffer*)dmaPtr->node.next;

        /* remove old dma's from list */
        /* Can change FRAME_LAG value.  Should be at least one.  */
        /* Larger values mean more buffers needed, but fewer DMA's */
        if(dmaPtr->lastFrame + FRAME_LAG  < audFrameCt)
        {
            if(dmaState.firstUsed == dmaPtr)
                dmaState.firstUsed = (AMDMABuffer*)dmaPtr->node.next;
            alUnlink((ALLink*)dmaPtr);
            if(dmaState.firstFree)
                alLink((ALLink*)dmaPtr,(ALLink*)dmaState.firstFree);
            else
            {
                dmaState.firstFree = dmaPtr;
                dmaPtr->node.next = 0;
                dmaPtr->node.prev = 0;
            }
        }
        dmaPtr = nextPtr;
    }

    nextDMA = 0;  /* reset */
    audFrameCt++;
}

// potential file split?

typedef struct {
    s32 input;
    s32 output;
    s32 fbcoef;
    s32 ffcoef;
    s32 gain;
    s32 chorusRate;
    s32 chorusDepth;
    s32 lpfilt;
} ReverbSection;

typedef struct {
    s32 sectionCount;
    s32 delayLength;
    ReverbSection sections[8];
} ReverbParams;

// D_80155190
static ReverbParams paramsTable = {
    8, 0x3800,
    {
        /* input,  output, fbcoef,  ffcoef,   gain, chorusRate, chorusDepth, lpfilt */
        {  0x0000, 0x0160,      0, -0x2666, 0x0E10,          0,           0,      0 },
        {  0x0160, 0x0220, 0x2666, -0x2666, 0x2B84,          0,           0, 0x5000 },
        {  0x0700, 0x1600, 0x4000, -0x4000, 0x11EB,          0,           0,      0 },
        {  0x07C0, 0x11C0, 0x2000, -0x2000,      0,          0,           0,      0 },
        {  0x1BE0, 0x30A0, 0x4000, -0x4000, 0x11EB,          0,           0, 0x6000 },
        {  0x1CA0, 0x2900, 0x2000, -0x2000,      0,          0,           0,      0 },
        {  0x2900, 0x2E20, 0x2000, -0x2000,      0,          0,           0,      0 },
        {       0, 0x3380, 0x4650,       0,      0,          0,           0, 0x7000 },
    }
};
static s32  D_80155298 = 0; // pad

void initialise_audio(s32 *arg0) {
    s32 pad2[2];
    ALSynConfig  synConfig;   // sp1EC
    ALSndpConfig sndpConfig;  // sp1E0
    ALSeqpConfig sp170[4];    // we only use 1!
#ifdef __sgi
    u8 **fake;
#endif
    s32 i;
    s16 maxSeqArrayLen;
    s32 seqCount;
    s32 pad[3];
    s32 tmp;
    ReverbParams params; // sp48

    // struct copy
    params = paramsTable;

    gAudioInitialized = 1;

    for (i = 0; i < AUDIO_HEAP_SIZE; i++) {
        D_80242508[i] = 0;
    }
    alHeapInit(&D_80286328, D_80242508, AUDIO_HEAP_SIZE);

    D_802862F8 = (ALBankFile *) alHeapDBAlloc(NULL, 0, &D_80286328, 1, _alBankFile1SegmentRomEnd - _alBankFile1SegmentRomStart);
    dma_read(_alBankFile1SegmentRomStart, D_802862F8, _alBankFile1SegmentRomEnd - _alBankFile1SegmentRomStart);
#ifdef __sgi
    if ((fake && fake) && fake) {};
#endif
    alBnkfNew(D_802862F8, _alTable1SegmentRomStart);

    D_802862FC = (ALBankFile *) alHeapDBAlloc(NULL, 0, &D_80286328, 1, _alBankFile2SegmentRomEnd - _alBankFile2SegmentRomStart);
    dma_read(_alBankFile2SegmentRomStart, D_802862FC, _alBankFile2SegmentRomEnd - _alBankFile2SegmentRomStart);
    alBnkfNew(D_802862FC, _alTable2SegmentRomStart);

    D_80286300 = D_802862FC->bankArray[0];
    D_80286304 = D_802862F8->bankArray[0];

    synConfig.maxVVoices = 0x18;
    synConfig.maxPVoices = 0x14;
    synConfig.maxUpdates = 0xB4;
    synConfig.dmaproc = NULL;
    synConfig.fxType = 6;
    synConfig.outputRate = osAiSetFrequency(32000);
    synConfig.heap = &D_80286328;
    synConfig.params = &params;
    amCreateAudioMgr(&synConfig, /* priority */ 12);

    for (i = 0; i < 1; i++) {
        sp170[i].maxVoices = MAX_VOICES;
        sp170[i].maxEvents = 0x100;
        sp170[i].maxChannels = 0x10;
        sp170[i].heap = &D_80286328;
        sp170[i].initOsc = NULL;
        sp170[i].updateOsc = NULL;
        sp170[i].stopOsc = NULL;

        D_802863C8[i] = (ALCSPlayer *) alHeapDBAlloc(NULL, 0, &D_80286328, 1, sizeof(ALCSPlayer));
        alCSPNew(D_802863C8[i], &sp170[i]);
        D_802863C8[i]->state = 0;

        D_802863CC[i] = (ALCSeq *) alHeapDBAlloc(NULL, 0, &D_80286328, 1, sizeof(ALCSeq));
    }

    sndpConfig.maxSounds = 8;
    sndpConfig.maxEvents = 0x100;
    sndpConfig.heap = &D_80286328;
    D_80286310 = alHeapDBAlloc(NULL, 0, &D_80286328, 1, sizeof(ALSndPlayer));
    alSndpNew(D_80286310, &sndpConfig);

    for (i = 0; i < 20; i++) {
        D_80286338[i] = (Sound *) alHeapDBAlloc(NULL, 0, &D_80286328, 1, sizeof(Sound));
    }

    D_8028631C = D_80286320 = NULL;

    func_80132044(-1);

    D_80286308 = (ALSeqFile *) alHeapDBAlloc(NULL, 0, &D_80286328, 1, 4); // allocations are aligned to 16 bytes

    osWritebackDCacheAll();
    dma_read(_alSeqFileSegmentRomStart, D_80286308, 8);

    tmp = (D_80286308->seqCount << 3) + 4;
    maxSeqArrayLen = (D_80286308->seqCount << 3) + 4;

    D_8028630C = (ALSeqFile *) alHeapDBAlloc(NULL, 0, &D_80286328, 1, tmp);
    osWritebackDCacheAll();
    dma_read(_alSeqFileSegmentRomStart, D_8028630C, maxSeqArrayLen);
    alSeqFileNew(D_8028630C, _alSeqFileSegmentRomStart);

#ifdef __sgi
    // regalloc
    if (!D_8028630C->seqArray[seqCount].len) {};
#endif

    maxSeqArrayLen = 0;
    for (seqCount = 0; seqCount < D_8028630C->seqCount; seqCount++) {
        if (maxSeqArrayLen < D_8028630C->seqArray[seqCount].len) {
            maxSeqArrayLen = D_8028630C->seqArray[seqCount].len;
        }
    }

    // align to 2 bytes
    if (maxSeqArrayLen & 1) {
        maxSeqArrayLen += 1;
    }
    for (i = 0; i < 1; i++) {
        D_80286314[i] = alHeapDBAlloc(NULL, 0, &D_80286328, 1, maxSeqArrayLen);
    }
}

void func_80132044(s32 arg0) {
    if (gAudioInitialized == 0) {
        return;
    }
    if (arg0 == -1) {
        // clear all
        for (arg0 = 0; arg0 < 20; arg0++){
            D_80286388[arg0] = arg0;
            D_802863B0[arg0] = 0;
        }
        D_8015468C = 0;
    } else {
        // decrement used?
        D_80286388[arg0] = arg0;
        D_8015468C--;
    }
}

Sound *func_801320EC(void) {
    s32 i;

    if (gAudioInitialized == 0) {
        return NULL;
    }
    if (D_8015468C > 20) {
        return NULL;
    }

    for (i = 0; i < 20; i++) {
        if (D_80286388[i] != -1) {
            D_80286388[i] = -1;
            break;
        }
    }
    D_80286338[i]->unk1E = i;
    return D_80286338[i];
}

void func_80132174(struct Sound arg0, Sound **arg1, Sound **arg2) {
    Sound *cur;
    Sound *var_a0;
    Sound *prev_node;
    s16 index;

    if (gAudioInitialized == 0) {
        return;
    }

    var_a0 = *arg1;

    if (D_8015468C < 20) {
        D_8015468C++;
        cur = func_801320EC();
        if (cur != NULL) {

            index = cur->unk1E;

            // struct copy
            *cur = arg0;
            cur->unk1E = index;

            if (*arg2 == NULL) {
                cur->next = NULL;
                cur->prev = NULL;
                *arg2 = cur;
                *arg1 = cur;
                return;
            }

            prev_node = NULL;

            // shuffle some nodes about?
            while (var_a0 != NULL) {
                s32 diff = var_a0->unk0 - cur->unk0;
                if (diff < 0) {
                    prev_node = var_a0;
                    var_a0 = var_a0->next;
                } else {
                    if (var_a0->prev != NULL) {
                        // insert
                        var_a0->prev->next = cur;
                        cur->next = var_a0;
                        cur->prev = var_a0->prev;
                        var_a0->prev = cur;
                    } else if ((var_a0->sndID == cur->sndID) && (var_a0->sndSlot == -1)) {
                        func_80132044(cur->unk1E);
                    } else {
                        cur->next = var_a0;
                        cur->prev = NULL;
                        var_a0->prev = cur;
                        *arg1 = cur;
                    }
                    return;
                }
            }

            // simple insertion?
            prev_node->next = cur;
            cur->next = NULL;
            cur->prev = prev_node;
            *arg2 = cur;
        }
    }
}

void func_801322EC(Sound *arg0, Sound **arg1, Sound **arg2) {
    if (gAudioInitialized == 0) {
        return;
    }

    if (arg0 != NULL) {
        func_80132044(arg0->unk1E);
        if (arg0 == *arg1) {
            *arg1 = arg0->next;
            if (*arg1 != NULL) {
                (*arg1)->prev = NULL;
            } else {
                *arg2 = NULL;
            }
        } else {
            arg0->prev->next = arg0->next;
            if (arg0 != *arg2) {
                arg0->next->prev = arg0->prev;
            } else {
                *arg2 = arg0->prev;
            }
        }
    }
}

void unused_func_80132394(void) {
    Sound *snd;
    for (snd = D_8028631C; snd != NULL; snd = snd->next);
}

Sound *get_sound_by_slot(s16 slot) {
    Sound *snd;

    if (gAudioInitialized == 0) {
        return NULL;
    }

    for (snd = D_8028631C; snd != NULL; snd = snd->next) {
        if (slot == snd->sndSlot) {
            return snd;
        }
    }
    return NULL;
}

Sound *get_sound_by_id(u16 id) {
    Sound *snd;

    if (gAudioInitialized == 0) {
        return NULL;
    }

    for (snd = D_8028631C; snd != NULL; snd = snd->next) {
        if (id == snd->sndID) {
            return snd;
        }
    }
    return NULL;
}

Sound *func_80132474(void) {
    Sound *snd;
    Sound *lastSnd;
    u16 tmp;

    if (gAudioInitialized == 0) {
        return NULL;
    }

start:
    lastSnd = NULL;
    tmp = 0; // priority?

    for (snd = D_8028631C; snd != NULL; snd = snd->next) {
        if (snd->sndSlot == -1) {
            if ((D_80241D0E - snd->unk10) >= 16) {
                func_801322EC(snd, &D_8028631C, &D_80286320);
                goto start;
            }
            if ((lastSnd == NULL) || (snd->unk10 < tmp)) {
                lastSnd = snd;
                tmp = snd->unk10;
            }
        }
    }

    return lastSnd;
}

// used?
Sound *unused_func_80132568(void) {
    // FIXME: fakematch shenanigans, static vars?
    Sound* foo;
    Sound** bar;

    bar = &foo;
    foo = &D_80286320;

    D_8028631C = D_80286320 = NULL;

#ifdef __sgi
    if (1) {}
#endif
    return *bar;
}

Sound *get_sound_by_object_and_id(s32 arg0, s16 id) {
    Sound *snd;

    if (gAudioInitialized == 0) {
        return NULL;
    }

    for (snd = D_8028631C; snd != NULL; snd = snd->next) {
        if ((arg0 == snd->object) && (id == snd->sndID)) {
            return snd;
        }
    }
    return NULL;
}

void load_sequence(s32 seqArrayIndex, s8 destIndex) {
    s32 offset;
    s16 length;

    if (gAudioInitialized == 0) {
        return;
    }

    offset = D_8028630C->seqArray[seqArrayIndex].offset;
    length = D_8028630C->seqArray[seqArrayIndex].len;

    // align to 2 bytes
    if (length & 1) {
        length += 1;
    }

    osWritebackDCacheAll();
    dma_read(offset, D_80286314[destIndex], length);
}

s32 get_seqp_state(s8 arg0) {
    if (gAudioInitialized == 0) {
        return 0;
    }
    return D_802863C8[arg0]->state;
}

void func_801326A8(s8 src, s8 dest) {
    f32 tmp;
    s16 volume;

    if (gAudioInitialized == 0) {
        return;
    }

    if (get_seqp_state(dest) == 0) {
        load_sequence(src, dest);
        alSeqpSetBank(D_802863C8[dest], D_802862F8->bankArray[0]);
        alCSeqNew(D_802863CC[dest], D_80286314[dest]);
        alSeqpSetSeq(D_802863C8[dest], (ALSeq*)D_802863CC[dest]);
        if (D_801546A8[dest] == 0) {
            volume = (D_801550F8[src] * gMusicVolume) * gMusicSpeakerVolumeScale;
        } else {
            volume = (((D_801546B4[dest] * D_801550F8[D_8015516C[dest]]) +
                      ((D_801546B8[dest] * (D_801550F8[D_8015516C[dest]] * D_801546AC[dest])) / D_801546B0[dest])) * gMusicVolume) * gMusicSpeakerVolumeScale;
        }

        tmp = gMusicVolumeScale / (1 * 2048.0f);
        volume *= tmp;
        alSeqpSetVol(D_802863C8[dest], volume);
        alSeqpPlay(D_802863C8[dest]);

        D_80155168[dest] = 1;
        D_8015516C[dest] = src;
        D_801546E4 = 0;
    }
}

void func_801328F8(void) {
    s16 i;
    s16 temp_v1;
    s16 volume;
    s32 used;
    Sound *sound;
    ALInstrument *inst;
    static s32 D_80286550; // .bss (unused)
    static f32 D_80286554; // .bss      // 0x8028d078
    static f32 D_8015529C = 110.0f; // .data

    if (gAudioInitialized == 0) {
        return;
    }

    D_80241D0E++;

    used = func_80132D84(D_80286310);
    if (used < 8) {
        temp_v1 = 8 - used;

        for (i = 0; i < temp_v1; i++) {
            sound = func_80132474();
            if (sound == NULL) {
                break;
            }

            inst = D_80286300->instArray[sound->sndID];
            sound->sndSlot = alSndpAllocate(D_80286310, inst->soundArray[sound->sndArrayIndex]);
            if (sound->sndSlot >= 0) {
                D_802863B0[sound->sndSlot] = 1; // used
                sound->unk20 = D_80241D0E;
                alSndpSetSound(D_80286310, sound->sndSlot);
                alSndpSetPitch(D_80286310, sound->sndPitch);
                if (D_801546BC == 1) {
                    volume = (((sound->sndVolume * D_801546C8) + ((D_801546CC * (sound->sndVolume * D_801546C0)) / D_801546C4)) * gSfxVolume);
                } else {
                    volume = (sound->sndVolume * gSfxVolume);
                }
                alSndpSetVol(D_80286310, volume);
                alSndpSetFXMix(D_80286310, D_80155178);
                alSndpPlay(D_80286310);
                sound->sndState = 9;
            }

        }
    }

    for (i = 0; i < 1; i++) {
        if (D_801546A8[i] != 0) {
            func_801338A8(i);
        }
    }

    if (D_801546BC != 0) {
        func_801339F8();
    }
    if (gMusicVolumeScale != D_801546DC) {
        D_801546DC = gMusicVolumeScale;
        func_80133C50();
    } else if (D_8015529C != gMusicSpeakerVolumeScale) {
        D_80286554 = gMusicSpeakerVolumeScale - D_8015529C;
        if (D_80286554 < 0.0) {
            D_80286554 = D_80286554 * -1.0;
        }
        if (D_80286554 > 0.01) {
            func_80133C50();
            D_8015529C = gMusicSpeakerVolumeScale;
        }
    }

    if (D_80155188 != gCurrentMusicTrack) {
        D_80155188 = gCurrentMusicTrack;
        if (gCurrentMusicTrack == 0) {
            func_8013364C();
        } else {
            func_801337BC(gCurrentMusicTrack, 1);
        }
    }
}

// static f32  D_8015529C = 110.0f; // static in func_801328F8
static f32  D_801552A0 = 0.0f;
static f32  D_801552A4 = 0.0f;
static u16  D_801552A8 = 100;
static s32  D_801552AC = 0; // unused?
u8   gMusicChannel1NoteOn = 0;
u8   gMusicChannels3PlusNoteOn = 0;

void func_80132C48(s8 idx) {
    ALSeqPlayer *seqp;

    if (gAudioInitialized == 0) {
        return;
    }

    seqp = D_802863C8[idx];
    if (seqp->state == 0) {
        D_80155168[idx] = 0;
    } else {
        alSeqpStop(seqp);
        D_80155168[idx] = 0;
    }
}

void unused_func_80132CC0(s32 arg0) {
    Sound *snd = D_8028631C;
    osSyncPrintf("----------------- Active sounds\n");

    while (snd != NULL) {
        osSyncPrintf("sndState:%d sndSlot:%d sndID:%d object:%p counter:%d sndSlotState[sndSlot]:%d.\n",
            snd->sndState, snd->sndSlot, snd->sndID, snd->object, snd->counter, D_802863B0[snd->sndSlot]);
        snd = snd->next;
    }
}

s16 get_used_sound_count(void) {
    Sound *snd;
    s16 cnt = 0;

    for (snd = D_8028631C; snd != NULL; snd = snd->next) {
        cnt++;
    }
    return cnt;
}

s32 func_80132D84(ALSndPlayer *sndp) {
    Sound *snd;
    s16 used = 0;

    if (gAudioInitialized == 0) {
        return 8;
    }

    for (snd = D_8028631C; snd != NULL; snd = snd->next) {
        if (snd->sndSlot < 0) {
            if (snd->sndSlot == -2) {
                func_801322EC(snd, &D_8028631C, &D_80286320);
            }
        } else {
            alSndpSetSound(sndp, snd->sndSlot);
            if (alSndpGetState(sndp) != 0) {
                if (snd->object != 0) {
                    snd->counter -= 1;
                    if (snd->counter == 0) {
                        play_sound_by_slot(snd->sndSlot);
                        snd->object = 0;
                    }
                }
                used += 1;
                if (snd->sndState == 9) {
                    snd->sndState = 1U;
                }
                D_802863B0[snd->sndSlot] = 0;
            } else if (D_802863B0[snd->sndSlot] == 0) {
                if (alSndpGetState(sndp) == 0) {
                    alSndpDeallocate(sndp, snd->sndSlot);
                    if (snd->sndState == 9) {
                        snd->sndSlot = -1;
                        snd->sndState = 0U;
                    } else {
                        func_801322EC(snd, &D_8028631C, &D_80286320);
                    }
                }
            } else {
                if (((D_80241D0E - snd->unk20) & 0xFFFF) >= 7) {
                    if (alSndpGetState(sndp) == 0) {
                        alSndpDeallocate(sndp, snd->sndSlot);
                        func_801322EC(snd, &D_8028631C, &D_80286320);
                    }
                }
            }
        }
    }
    return used;
}

void func_80132F70(s16 id, s16 volume) {
    s32 pad[3];
    Sound sp50;

    if (gAudioInitialized == 0) {
        return;
    }

    if (id != SFX_INVALID) {
        sp50.unk0 = D_80154C4C[id];
        sp50.sndID = id;
        sp50.unk14 = 0;
        sp50.unk18 = 0;
        sp50.sndArrayIndex = 0;
        sp50.sndPan = 0x40;
        sp50.sndPitch = D_801546E8[id];
        if (!(sp50.sndPitch > 2.0f)) {
            sp50.object = NULL;
            sp50.sndVolume = volume;
            sp50.unk10 = D_80241D0E;
            sp50.sndSlot = -1;
            func_80132174(sp50, &D_8028631C, &D_80286320);
        }
    }
}

void play_sound_effect(s16 id, s16 arg1, s16 volume, f32 pitch, u8 pan) {
    Sound sound;

    if (gAudioInitialized == 0) {
        return;
    }

    if (id != SFX_INVALID) {

#ifdef __sgi
        if (1) {}; // required!
#endif

        sound.unk0 = D_80154C4C[id];
        sound.sndID = id;
        sound.sndArrayIndex = arg1;
        sound.sndPan = pan;
        sound.sndVolume = volume;
        sound.unk14 = 0;
        sound.unk18 = 0;
        sound.sndPitch = D_801546E8[id] * pitch;
        sound.object = NULL;
        sound.unk10 = D_80241D0E;
        sound.sndSlot = -1;
        func_80132174(sound, &D_8028631C, &D_80286320);
    }
}

void unused_func_80133188(s16 id, s16 volume, s16 arg2) {
    Sound sound;

    if (gAudioInitialized == 0) {
        return;
    }

    if (id != SFX_INVALID) {

#ifdef __sgi
        if (1) {}; // required!
#endif

        sound.unk0 = D_80154C4C[id];
        sound.sndID = id;
        sound.sndArrayIndex = arg2;
        sound.unk14 = 0;
        sound.unk18 = 0;
        sound.sndPan = 0x40; // middle
        sound.object = 0;
        sound.sndPitch = D_801546E8[id];
        sound.sndVolume = volume;
        sound.unk10 = D_80241D0E;
        sound.sndSlot = -1;
        func_80132174(sound, &D_8028631C, &D_80286320);
    }
}

void func_8013328C(void *object, s16 id, s16 pan, f32 pitch, s16 volume, s16 arg5) {
    Sound *snd;
    Sound newSnd;
    s16 vol;

    snd = get_sound_by_object_and_id(object, id);
    if (snd != NULL) {
        if (snd->sndSlot > -1) {

            alSndpSetSound(D_80286310, snd->sndSlot);

            if (snd->sndPan != pan) {
                alSndpSetPan(D_80286310, pan);
                snd->sndPan = pan;
            }

            if (snd->sndPitch != (D_801546E8[id] * pitch)) {
                alSndpSetPitch(D_80286310, (D_801546E8[id] * pitch));
                snd->sndPitch = D_801546E8[id] * pitch;
            }

            if (snd->sndVolume != volume) {
                if (D_801546BC == 1) {
                    vol = ((volume * D_801546C8) + ((D_801546CC * (volume * D_801546C0)) / D_801546C4)) * gSfxVolume;
                } else {
                    vol = volume * gSfxVolume;
                }
                alSndpSetVol(D_80286310, vol);
                snd->sndVolume = volume;
            }
        }
        snd->counter = 6;
    } else {
        // create a new sound
        newSnd.unk0 = arg5;
        newSnd.unk14 = 0;
        newSnd.unk18 = 0;
        newSnd.sndPan = pan;
        newSnd.sndPitch = D_801546E8[id] * pitch;
        newSnd.sndArrayIndex = 0;
        newSnd.sndID = id;
        newSnd.sndVolume = volume;
        newSnd.object = object;
        newSnd.counter = 6;
        newSnd.unk10 = D_80241D0E;
        newSnd.sndSlot = -1;

        func_80132174(newSnd, &D_8028631C, &D_80286320);
    }
}

void play_sound_by_id_with_volume(u8 id, s16 vol) {
    Sound *snd = get_sound_by_id(id);
    if (snd != NULL) {
        if ((snd->sndSlot >= 0) && (D_802863B0[snd->sndSlot] != 1)) {
            alSndpSetSound(D_80286310, snd->sndSlot);
            alSndpSetVol(D_80286310, vol);
        }
    }
}

void play_sound_by_id(u8 id) {
    Sound *snd = get_sound_by_id(id);
    if (snd != NULL) {
        if ((snd->sndSlot >= 0) && (D_802863B0[snd->sndSlot] != 1)) {
            alSndpSetSound(D_80286310, snd->sndSlot);
            alSndpStop(D_80286310);
        }
    }
}

void play_sound_by_slot(s16 slot) {
    if (slot >= 0) {
        alSndpSetSound(D_80286310, slot);
        alSndpStop(D_80286310);
    }
}

// used
void func_8013364C(void) {
    s8 i;
    for (i = 0; i < 1; i++) {
#ifdef BUGFIX
    if ((u8)(D_80155168[i] == 1)) {
#else
    if ((u8)(D_80155168[i] = 1)) { // makes no sense?
#endif
            alSeqpStop(D_802863C8[i]);
            D_80155168[i] = 0;
          }

        D_80154690[i] = 0;
        D_80155164[i] = -1;
    }

    D_80286458 = 1;
    D_8015515C = -1;
    D_80155170 = -1;
    D_80155188 = -99;
}

void stop_all_sounds(void) {
    s8 i;

    if (gAudioInitialized == 0) {
        return;
    }

    for (i = 0; i < 20; i++) {
        if (get_sound_by_slot(i)) {
            alSndpStop(D_80286310);
        }
    }
    func_8013364C();
    gCurrentMusicTrack = NO_MUSIC;
}

void func_801337BC(s8 arg0, s32 arg1) {
    D_801552A8 = 1;
    D_80155164[0] = arg0;
}

void start_sequence_volume_fade(s16 idx, f32 arg1, f32 arg2, f32 arg3) {
    if (idx <= 0) {
        D_801546AC[idx] = arg1;
        D_801546B0[idx] = arg1;
        D_801546B4[idx] = arg3 / 20.0f;
        D_801546B8[idx] = (arg2 - arg3) / 20.0f;
        D_801546A8[idx] = 1;
    }
}

void start_sfx_volume_fade(f32 arg0, f32 arg1, f32 arg2) {
    D_801546C0 = arg0;
    D_801546C4 = arg0;
    D_801546C8 = arg2 / 20.0f;
    D_801546CC = (arg1 - arg2) / 20.0f;
    D_801546BC = 1;
}

void func_801338A8(s16 arg0) {
    f32 tmp;

    if (((u8)D_80155168[arg0] == 1) && (D_801546A8[arg0] == 1)) {
        tmp = D_801550F8[D_8015516C[arg0]];
        alSeqpSetVol(D_802863C8[arg0],
            ((D_801546B4[arg0] * tmp) + ((D_801546B8[arg0] * (tmp * D_801546AC[arg0])) / D_801546B0[arg0])) * gMusicVolume * gMusicSpeakerVolumeScale);
    }

    if (0.0f == D_801546AC[arg0]) {
        D_801546A8[arg0] = 0;
    } else {
        D_801546AC[arg0] -= 1.0f;
    }
}

void func_801339F8(void) {
    s16 vol;
    Sound *snd;

    if (gAudioInitialized == 0) {
        return;
    }

    for (snd = D_8028631C; snd != NULL; snd = snd->next) {
        if ((snd->sndSlot >= 0) && (D_801546BC == 1)) {
            vol = ((snd->sndVolume * D_801546C8) + ((D_801546CC * (snd->sndVolume * D_801546C0)) / D_801546C4)) * gSfxVolume;
            alSndpSetSound(D_80286310, snd->sndSlot);
            alSndpSetVol(D_80286310, vol);
        }
    }

    if (D_801546C0 == 0.0f) {
        D_801546BC = 0;
    } else {
        D_801546C0 -= 1.0f;
    }
}

void set_sfx_volume(s16 arg0) {
    gSfxVolume = arg0 / 20.0f;
}

void set_music_volume(s16 arg0) {
    gMusicVolume = arg0 / 20.0f;
    func_80133C50();
}

// unused
void unused_func_80133BE4(void) {
    ALSndPlayer *sndp;
    Sound *snd;
#ifdef AVOID_UB
    sndp = D_80286310;
#endif

    if (gAudioInitialized != 0) {
        for (snd = D_8028631C; snd != NULL; snd = snd->next) {
            if (snd->sndSlot >= 0) {
                alSndpSetSound(sndp, snd->sndSlot);
                alSndpGetState(sndp);
            }
        }
    }
}

void func_80133C50(void) {
    float tmp;
    s16 i;
    s16 volume;

    for (i = 0; i < 1; i++) {
        if ((D_8015516C[i] != -1) && ((u8)D_80155168[i] == 1)) {
            tmp = gMusicVolumeScale / (1 * 2048.0f); // urgh

            if (D_801546A8[i] == 1) {
                volume = ((D_801546B4[i] * D_801550F8[D_8015516C[i]]) + ((D_801546B8[i] * (D_801550F8[D_8015516C[i]] * D_801546AC[i])) / D_801546B0[i])) * gMusicVolume * gMusicSpeakerVolumeScale;
            } else {
                volume = D_801550F8[D_8015516C[i]] * (gMusicSpeakerVolumeScale * gMusicVolume);
            }

            volume = tmp * volume;
            alSeqpSetVol(D_802863C8[i], volume);
        }
    }
}

void unused_func_80133E44(void) {
    alCSeqGetLoc(D_802863CC[0], &D_80286460);
    D_80155180 = gCurrentMusicTrack;
    D_80155184 = 0;
}

void unused_func_80133E84(void) {
    if ((D_80155180 == gCurrentMusicTrack) && (gCurrentMusicTrack != NO_MUSIC)) {
        if (++D_80155184 >= 3) {
            alCSeqSetLoc(D_802863CC[0], &D_80286460);
            D_80155180 = 0;
        }
    }
}
