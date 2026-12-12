// Frame timing adapted from the supplied Diddy Kong Racing profiler.
#include <ultra64.h>
#include "common.h"
#include "PR/os_internal.h"
#include "debug/debug.h"

#define PROFILE_SAMPLES 32
#define PROFILE_DL_RESERVE 1800
#define PROFILE_THREAD_BUCKETS 17
#define GRAPH_HEIGHT 36
#define GRAPH_BOTTOM 152

// Private interrupt message IDs used by the bundled libultra sched.o.
#define SCHED_SP_MESSAGE 667
#define SCHED_DP_MESSAGE 668

typedef enum {
    CPU_GFX, CPU_AUDIO, FRAME_INTERVAL,
    RSP_GFX, RSP_AUDIO,
    RDP_CLOCK, RDP_BUFFER, RDP_PIPE, RDP_TMEM,
    THREAD_3, THREAD_4, THREAD_6, THREAD_7, THREAD_9, THREAD_OTHER,
    PROFILE_METRIC_COUNT
} ProfileMetric;

typedef struct {
    u32 total;
    u32 samples;
    volatile u32 average;
} ProfileAverage;

static ProfileAverage timings[PROFILE_METRIC_COUNT];
volatile u32 gProfileDispatchCount;
volatile u32 gProfileThreadIndex;
volatile u32 gProfileThreadCycles[PROFILE_THREAD_BUCKETS];

enum { GRAPH_CPU_GFX, GRAPH_CPU_AUDIO, GRAPH_CPU_OTHER,
       GRAPH_RSP_GFX, GRAPH_RSP_AUDIO, GRAPH_RDP, GRAPH_SERIES_COUNT };

static u32 lastThreadCycles[PROFILE_THREAD_BUCKETS];
static volatile u32 taskUsec[3];
static u32 lastTaskUsec[3];
static u8 history[GRAPH_SERIES_COUNT][PROFILE_SAMPLES];
static u32 historySlot;
static u32 frameStart;
static u32 rspStart;
static u32 rspCycles;
static u32 gfxYieldCycles;
static s32 rspActive;
static s32 yieldRequested;

extern s32 __real_osRecvMesg(OSMesgQueue *, OSMesg *, s32);
extern void __real_osSpTaskStartGo(OSTask *);
extern void __real_osSpTaskYield(void);
extern OSYieldResult __real_osSpTaskYielded(OSTask *);

static void record_time(ProfileMetric metric, u32 usec) {
    ProfileAverage *value = &timings[metric];

    if (metric == RSP_GFX || metric == RSP_AUDIO) {
        taskUsec[metric - RSP_GFX] += usec;
    } else if (metric == RDP_CLOCK) {
        taskUsec[2] += usec;
    }
    value->total += usec;
    if (++value->samples == PROFILE_SAMPLES) {
        value->average = value->total / PROFILE_SAMPLES;
        value->samples = 0;
        value->total = 0;
    }
}

static void record_cpu_cycles(ProfileMetric metric, u32 cycles) {
    if (cycles < OS_CPU_COUNTER) {
        // 46.875 CP0 counter ticks per microsecond.
        record_time(metric, cycles * 8 / 375);
    }
}

static void record_rdp_cycles(ProfileMetric metric, u32 cycles) {
    // 62.5 RDP clocks per microsecond. Divide first to avoid overflow.
    record_time(metric, cycles / 625 * 10 + cycles % 625 * 10 / 625);
}

void __wrap_osSpTaskStartGo(OSTask *task) {
    if (task->t.type == M_GFXTASK && sc.curRDPTask == NULL) {
        osDpSetStatus(DPC_CLR_CLOCK_CTR | DPC_CLR_CMD_CTR |
                      DPC_CLR_PIPE_CTR | DPC_CLR_TMEM_CTR);
    }
    rspStart = osGetCount();
    rspActive = TRUE;
    yieldRequested = FALSE;
    __real_osSpTaskStartGo(task);
}

void __wrap_osSpTaskYield(void) {
    yieldRequested = TRUE;
    __real_osSpTaskYield();
}

OSYieldResult __wrap_osSpTaskYielded(OSTask *task) {
    OSYieldResult yielded = __real_osSpTaskYielded(task);

    if (yielded) {
        gfxYieldCycles += rspCycles;
    } else {
        record_cpu_cycles(RSP_GFX, gfxYieldCycles + rspCycles);
        gfxYieldCycles = 0;
    }
    return yielded;
}

s32 __wrap_osRecvMesg(OSMesgQueue *queue, OSMesg *message, s32 flags) {
    s32 result = __real_osRecvMesg(queue, message, flags);

    if (result != 0 || queue != &sc.interruptQ || message == NULL) {
        return result;
    }
    if ((u32)*message == SCHED_SP_MESSAGE && rspActive && sc.curRSPTask != NULL) {
        rspCycles = osGetCount() - rspStart;
        rspActive = FALSE;
        if (sc.curRSPTask->list.t.type == M_AUDTASK) {
            record_cpu_cycles(RSP_AUDIO, rspCycles);
        } else if (!yieldRequested) {
            record_cpu_cycles(RSP_GFX, gfxYieldCycles + rspCycles);
            gfxYieldCycles = 0;
        }
    } else if ((u32)*message == SCHED_DP_MESSAGE && sc.curRDPTask != NULL) {
        record_rdp_cycles(RDP_CLOCK, IO_READ(DPC_CLOCK_REG));
        record_rdp_cycles(RDP_BUFFER, IO_READ(DPC_BUFBUSY_REG));
        record_rdp_cycles(RDP_PIPE, IO_READ(DPC_PIPEBUSY_REG));
        record_rdp_cycles(RDP_TMEM, IO_READ(DPC_TMEM_REG));
    }
    return result;
}

void profile_audio_build(u32 cycles) {
    record_cpu_cycles(CPU_AUDIO, cycles);
}

static void set_history(u32 series, u32 usec) {
    u32 pixels = (usec + 500) / 1000;

    history[series][historySlot] = pixels > GRAPH_HEIGHT ? GRAPH_HEIGHT : pixels;
}

static void sample_threads(u32 now) {
    static const u8 threadIds[] = { 3, 4, 6, 7, 9 };
    u32 cycles[PROFILE_THREAD_BUCKETS];
    u32 tasks[3];
    u32 previousMask;
    u32 other = 0;
    u32 i;

    previousMask = __osDisableInt();
    for (i = 0; i < PROFILE_THREAD_BUCKETS; i++) {
        cycles[i] = gProfileThreadCycles[i];
    }
    if (gProfileDispatchCount != 0) {
        cycles[gProfileThreadIndex] += osGetCount() - gProfileDispatchCount;
    }
    for (i = 0; i < 3; i++) {
        tasks[i] = taskUsec[i];
    }
    __osRestoreInt(previousMask);

    for (i = 0; i < PROFILE_THREAD_BUCKETS; i++) {
        u32 total = cycles[i];
        cycles[i] = total - lastThreadCycles[i];
        lastThreadCycles[i] = total;
        // Thread 1 is the idle thread once the frame loop is running.
        if (i != 1 && i != 3 && i != 4 && i != 6 && i != 7 && i != 9) {
            other += cycles[i];
        }
    }
    if (frameStart == 0 || now - frameStart >= OS_CPU_COUNTER) {
        for (i = 0; i < 3; i++) {
            lastTaskUsec[i] = tasks[i];
        }
        return;
    }

    for (i = 0; i < sizeof(threadIds); i++) {
        record_cpu_cycles(THREAD_3 + i, cycles[threadIds[i]]);
    }
    record_cpu_cycles(THREAD_OTHER, other);

    set_history(GRAPH_CPU_GFX, cycles[7] * 8 / 375);
    set_history(GRAPH_CPU_AUDIO, cycles[3] * 8 / 375);
    set_history(GRAPH_CPU_OTHER, (cycles[4] + cycles[6] + cycles[9] + other) * 8 / 375);
    for (i = 0; i < 3; i++) {
        set_history(GRAPH_RSP_GFX + i, tasks[i] - lastTaskUsec[i]);
        lastTaskUsec[i] = tasks[i];
    }

    historySlot = (historySlot + 1) % PROFILE_SAMPLES;
}

void profile_frame_begin(void) {
    u32 now = osGetCount();

    sample_threads(now);
    if (frameStart != 0) {
        record_cpu_cycles(FRAME_INTERVAL, now - frameStart);
    }
    frameStart = osGetCount();
}

static void draw_line(Gfx **dl, u8 *ascii, s16 y) {
    s16 text[48];

    prepare_text(ascii, text);
    display_text_centered(dl, text, 160, y, 7.0f, 10.0f);
}

static void graph_color(Gfx **dl, u16 color) {
    gDPPipeSync((*dl)++);
    gDPSetFillColor((*dl)++, ((u32)color << 16) | color);
}

static void draw_graph(Gfx **dl, s16 x, u32 first, u32 seriesCount) {
    static const u16 colors[] = {
        GPACK_RGBA5551(64, 216, 255, 1), GPACK_RGBA5551(255, 128, 64, 1),
        GPACK_RGBA5551(220, 220, 220, 1), GPACK_RGBA5551(64, 216, 255, 1),
        GPACK_RGBA5551(255, 128, 64, 1), GPACK_RGBA5551(112, 240, 128, 1)
    };
    u32 series;
    u32 column;

    graph_color(dl, GPACK_RGBA5551(96, 96, 96, 1));
    gDPFillRectangle((*dl)++, x, GRAPH_BOTTOM - 17, x + 63, GRAPH_BOTTOM - 17);
    gDPFillRectangle((*dl)++, x, GRAPH_BOTTOM - 33, x + 63, GRAPH_BOTTOM - 33);
    for (series = first; series < first + seriesCount; series++) {
        graph_color(dl, colors[series]);
        for (column = 0; column < PROFILE_SAMPLES; column++) {
            u32 slot = (historySlot + column) % PROFILE_SAMPLES;
            u32 lower = 0;
            u32 previous;
            u32 upper;

            for (previous = first; previous < series; previous++) {
                lower += history[previous][slot];
            }
            upper = lower + history[series][slot];
            if (upper > GRAPH_HEIGHT) {
                upper = GRAPH_HEIGHT;
            }
            if (upper > lower) {
                gDPFillRectangle((*dl)++, x + column * 2, GRAPH_BOTTOM - upper,
                                 x + column * 2 + 1, GRAPH_BOTTOM - lower - 1);
            }
        }
    }
}

void profile_frame_end(Gfx **dl) {
    u8 ascii[48];
    Gfx *limit = gDisplayListContext->mainDL +
        sizeof(gDisplayListContext->mainDL) / sizeof(Gfx);

    record_cpu_cycles(CPU_GFX, osGetCount() - frameStart);
    if (gFontSegmentBase == NULL || limit - *dl < PROFILE_DL_RESERVE) {
        return;
    }

    load_segments(dl, gDisplayListContext);
    gDPPipeSync((*dl)++);
    gDPSetColorImage((*dl)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 320,
                     osVirtualToPhysical(gFrameContextPtr->framebuffer));
    draw_rectangle(dl, 8, 102, 312, 228, 0, 0, 0, 176);
    gDPPipeSync((*dl)++);
    gDPSetCycleType((*dl)++, G_CYC_FILL);
    gDPSetRenderMode((*dl)++, G_RM_NOOP, G_RM_NOOP2);
    draw_graph(dl, 34, GRAPH_CPU_GFX, 3);
    draw_graph(dl, 128, GRAPH_RSP_GFX, 2);
    draw_graph(dl, 222, GRAPH_RDP, 1);
    gDPPipeSync((*dl)++);
    load_default_display_list(dl);
    select_font(0, FONT_DEFAULT, 0, 0);
    set_menu_text_color(255, 255, 255, 255);
    draw_line(dl, (u8 *)"CPU           RSP           RDP", 104);
    sprintf((char *)ascii, "T3 %u  T4 %u  T6 %u",
            timings[THREAD_3].average, timings[THREAD_4].average, timings[THREAD_6].average);
    draw_line(dl, ascii, 154);
    sprintf((char *)ascii, "T7 %u  T9 %u  OTHER %u",
            timings[THREAD_7].average, timings[THREAD_9].average, timings[THREAD_OTHER].average);
    draw_line(dl, ascii, 164);

#ifdef __GNUC__
    sprintf((char *)ascii, "GCC  FRAME %u US", timings[FRAME_INTERVAL].average);
#else
    sprintf((char *)ascii, "IDO  FRAME %u US", timings[FRAME_INTERVAL].average);
#endif
    draw_line(dl, ascii, 174);
    sprintf((char *)ascii, "CPU GFX %u  AUD %u", timings[CPU_GFX].average, timings[CPU_AUDIO].average);
    draw_line(dl, ascii, 184);
    sprintf((char *)ascii, "RSP GFX %u  AUD %u", timings[RSP_GFX].average, timings[RSP_AUDIO].average);
    draw_line(dl, ascii, 194);
    sprintf((char *)ascii, "RDP CLK %u  BUF %u", timings[RDP_CLOCK].average, timings[RDP_BUFFER].average);
    draw_line(dl, ascii, 204);
    sprintf((char *)ascii, "RDP PIPE %u  TMEM %u", timings[RDP_PIPE].average, timings[RDP_TMEM].average);
    draw_line(dl, ascii, 216);
    gDPPipeSync((*dl)++);
}
