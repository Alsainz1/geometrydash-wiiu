/*
 * Sound on the Wii U: compat/ndsp.c mixes two 48 kHz stereo streams, one for
 * the TV and one for the GamePad. Each stream plays through two AX voices
 * (left and right), and each voice is routed to its own display only, so the
 * menu music can differ between the TV and the GamePad.
 *
 * Every voice loops over a ring buffer of RING frames; wiiu_audio_output()
 * writes the next block ahead of the play position, waiting while MAX_FILL
 * frames are queued. What is queued is counted (written minus played), so a
 * mixer that fell behind (a heavy moment) is seen: the voices had played on
 * into old samples, and writing went on behind them, stuttering until the
 * song restarted. It starts again just ahead of the play position instead.
 */
#include <coreinit/cache.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <malloc.h>
#include <string.h>
#include <sndcore2/core.h>
#include <sndcore2/device.h>
#include <sndcore2/voice.h>

#include "platform.h"

#define RING 16384    // frames per voice, about 340 ms: a stall shorter than
                      // that can't wrap it unseen
#define MAX_FILL 6144 // queued at most, 128 ms (the latency of a sound)

enum { TV_L, TV_R, DRC_L, DRC_R, VOICES };

static AXVoice *voices[VOICES];
static int16_t *rings[VOICES];
static uint32_t write_pos; // frames written, mod RING
static int block_frames;
static uint32_t last_play; // the play position last seen
static int32_t queued;     // frames written and not played yet
static OSTime last_seen;   // when it was seen

static void route(AXVoice *voice, int device_type, int channel)
{
    AXVoiceDeviceMixData mix[6];
    memset(mix, 0, sizeof(mix));
    if (channel >= 0)
        mix[channel].bus[0].volume = 0x8000; // 1.0
    AXSetVoiceDeviceMix(voice, device_type, 0, mix);
}

int wiiu_audio_init(int rate, int frames, int buffers)
{
    (void)buffers;
    if (rate != 48000)
        return -1;
    block_frames = frames;

    AXInitParams params = { .renderer = AX_INIT_RENDERER_48KHZ, .pipeline = AX_INIT_PIPELINE_SINGLE };
    AXInitWithParams(&params);

    for (int i = 0; i < VOICES; i++) {
        rings[i] = memalign(64, RING * sizeof(int16_t));
        voices[i] = AXAcquireVoice(31, NULL, NULL);
        if (!rings[i] || !voices[i])
            return -2;
        memset(rings[i], 0, RING * sizeof(int16_t));
        DCFlushRange(rings[i], RING * sizeof(int16_t));
    }

    for (int i = 0; i < VOICES; i++) {
        AXVoice *v = voices[i];
        AXVoiceBegin(v);
        AXSetVoiceType(v, AX_VOICE_TYPE_UNKNOWN);

        AXVoiceVeData ve = { 0x8000, 0 };
        AXSetVoiceVe(v, &ve);

        // left voices on channel 0, right on 1, of their own display only
        bool tv = i == TV_L || i == TV_R;
        int channel = (i == TV_L || i == DRC_L) ? 0 : 1;
        route(v, AX_DEVICE_TYPE_TV, tv ? channel : -1);
        route(v, AX_DEVICE_TYPE_DRC, tv ? -1 : channel);

        AXVoiceOffsets offsets = {
            .dataType = AX_VOICE_FORMAT_LPCM16,
            .loopingEnabled = AX_VOICE_LOOP_ENABLED,
            .loopOffset = 0,
            .endOffset = RING - 1,
            .currentOffset = 0,
            .data = rings[i],
        };
        AXSetVoiceOffsets(v, &offsets);
        AXSetVoiceSrcType(v, AX_VOICE_SRC_TYPE_NONE);
        AXSetVoiceSrcRatio(v, 1.0f);
        AXVoiceEnd(v);
    }
    // start all four together so they stay in step
    for (int i = 0; i < VOICES; i++)
        AXSetVoiceState(voices[i], AX_VOICE_STATE_PLAYING);

    write_pos = (uint32_t)frames * 2; // a little ahead of the play position
    queued = frames * 2;
    last_play = 0;
    last_seen = OSGetTime();
    return 0;
}

static uint32_t play_pos(void)
{
    AXVoiceOffsets offsets;
    AXGetVoiceOffsets(voices[TV_L], &offsets);
    return offsets.currentOffset % RING;
}

// what played since the last look comes off the queue; empty (the voices
// passed what was written), writing starts again a block ahead of them
static void update_queue(void)
{
    uint32_t play = play_pos();
    OSTime now = OSGetTime();
    uint32_t played = (play + RING - last_play) % RING;
    // a stall long enough to go round the ring: nothing left either way
    if (OSTicksToMilliseconds(now - last_seen) > (RING * 1000 / 48000) - 20)
        played = RING;
    last_play = play;
    last_seen = now;
    queued -= (int32_t)played;
    if (queued < block_frames / 2) {
        write_pos = (play + (uint32_t)block_frames) % RING;
        queued = block_frames;
    }
}

void wiiu_audio_output(const short *tv, const short *drc, int frames)
{
    // wait while enough is queued; while the system closes the app it stops
    // playing its sound, and the queue never empties: then give up (the
    // block is dropped) instead of waiting forever (the exit hung on it)
    for (int waited = 0;; waited += 2) {
        update_queue();
        if (queued + frames <= MAX_FILL)
            break;
        if (waited >= 250)
            return;
        OSSleepTicks(OSMillisecondsToTicks(2));
    }

    for (int f = 0; f < frames; f++) {
        uint32_t p = (write_pos + f) % RING;
        rings[TV_L][p] = tv[f * 2];
        rings[TV_R][p] = tv[f * 2 + 1];
        rings[DRC_L][p] = drc[f * 2];
        rings[DRC_R][p] = drc[f * 2 + 1];
    }

    // flush the written part of each ring (it may wrap)
    uint32_t start = write_pos, first = frames;
    if (start + first > RING)
        first = RING - start;
    for (int i = 0; i < VOICES; i++) {
        DCFlushRange(rings[i] + start, first * sizeof(int16_t));
        if ((uint32_t)frames > first)
            DCFlushRange(rings[i], (frames - first) * sizeof(int16_t));
    }
    write_pos = (write_pos + frames) % RING;
    queued += frames;
}

void wiiu_audio_exit(void)
{
    for (int i = 0; i < VOICES; i++) {
        if (voices[i]) {
            AXSetVoiceState(voices[i], AX_VOICE_STATE_STOPPED);
            AXFreeVoice(voices[i]);
            voices[i] = NULL;
        }
        free(rings[i]);
        rings[i] = NULL;
    }
    AXQuit();
}
