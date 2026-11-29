#include <3ds.h>
#include "mp3_player.h"
#include "math_helpers.h"
#include <mpg123.h>
#include <stdio.h>
#include <string.h>
#include "main.h"
#include <unistd.h>
#include "menus/settings.h"
#include "state.h"

#define THREAD_AFFINITY -1           // Execute thread on any core
#define THREAD_STACK_SZ 32 * 1024    // 32kB stack for audio thread

#define MUSIC_CHANNEL 0
#define MP3_BUF_SIZE 4096
#define NUM_BUFS 4

static u32 *audioBuffer;
static LightEvent soundEvent;
static LightEvent startupEvent;
static LightLock decoderLock;
static volatile bool audio_started;

static mpg123_handle* mh;
static size_t buffSize;
static int32_t rate;
static int audio_channels;

#define SONG_EXT ".pcm"

static volatile bool quit = false;
static volatile bool looping = false;
static volatile bool skip = false;
static volatile bool paused = false;
static bool decoder_eof;

volatile float amplitude = 0;

static void *song_buf = NULL;
static size_t song_sz = 0;
static size_t song_pos = 0;

static volatile float seek_target = 0;

static Thread threadId = NULL;

static ndspWaveBuf waveBuf[NUM_BUFS];


static void *read_whole_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    void *data = NULL;
    long n;

    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n > 0 && (data = malloc(n)) && fread(data, 1, n, f) != (size_t)n) {
        free(data);
        data = NULL;
    }
    fclose(f);
    *size = n > 0 ? (size_t)n : 0;
    return data;
}

static inline u32 samplerate_mp3(void)
{
    return rate;
}

static inline u32 buffsize_mp3(void)
{
    return buffSize;
}

static inline u32 channels_mp3(void)
{
    return audio_channels;
}

static void audioCallback(void *const nul_) {
    (void)nul_;  // Unused

    if(quit || skip) { // Quit flag
        return;
    }
    
    LightEvent_Signal(&soundEvent);
}


static bool audio_init(void) {
    // sized by the u32 stride waveBuf[i].data_vaddr uses below: with int16_t
    // the last buffers ran past the block (harmless in the 3DS linear heap,
    // fatal in the PSP's single one)
    audioBuffer = (u32*)linearAlloc(NUM_BUFS * buffsize_mp3() * channels_mp3() * sizeof(u32));
    if (!audioBuffer) return false;
    
    ndspChnReset(MUSIC_CHANNEL);
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnSetInterp(MUSIC_CHANNEL, NDSP_INTERP_POLYPHASE);
    ndspChnSetRate(MUSIC_CHANNEL, samplerate_mp3());
    ndspChnSetFormat(MUSIC_CHANNEL, channels_mp3() == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
    ndspSetCallback(audioCallback, NULL);

    if (paused) ndspChnSetPaused(MUSIC_CHANNEL, paused);

    for (int i = 0; i < NUM_BUFS; i++) {
        memset(&waveBuf[i], 0, sizeof(ndspWaveBuf));
        waveBuf[i].data_vaddr = audioBuffer + i * buffsize_mp3() * channels_mp3();
    }

    apply_volume_settings();
    return true;
}

void audio_exit() {
    ndspChnReset(MUSIC_CHANNEL);
    // a song that didn't start (the thread left before audio_init) comes here
    // too: what the last one left must not be freed twice
    linearFree(audioBuffer);
    audioBuffer = NULL;
    if (mh) {
        mpg123_close(mh);
        mpg123_delete(mh);
        mh = NULL;
    }
    mpg123_exit();
}

static ssize_t read_mem(void *handle, void *buf, size_t count) {
    (void)handle;

    if (!song_buf || song_pos >= song_sz) return 0;

    size_t available = song_sz - song_pos;
    size_t to_read = count < available ? count : available;

    if (to_read > 0) {
        memcpy(buf, (u8*)song_buf + song_pos, to_read);
        song_pos += to_read;
    }

    return (ssize_t)to_read;
}

static off_t seek_mem(void *handle, off_t offset, int whence) {
    (void)handle;

    off_t new_pos;

    switch (whence) {
        case SEEK_SET:
            new_pos = offset;
            break;
        case SEEK_CUR:
            new_pos = (off_t)song_pos + offset;
            break;
        case SEEK_END:
            new_pos = (off_t)song_sz + offset;
            break;
        default:
            return -1;
    }

    if (new_pos < 0) new_pos = 0;
    if ((size_t)new_pos > song_sz) new_pos = (off_t)song_sz;

    song_pos = (size_t)new_pos;
    return (off_t)song_pos;
}

bool mp3_init(void *file) {
    int err = 0;
    int encoding = 0;



    if ((mh = mpg123_new(NULL, &err)) == NULL) {
        output_log("Couldn't new it\n");
        return 0;
    }

    mpg123_format_none(mh);

    mpg123_format(mh, 44100, MPG123_STEREO, MPG123_ENC_SIGNED_16);
    mpg123_format(mh, 44100, MPG123_MONO,   MPG123_ENC_SIGNED_16);

    mpg123_format(mh, 48000, MPG123_STEREO, MPG123_ENC_SIGNED_16);
    mpg123_format(mh, 48000, MPG123_MONO,   MPG123_ENC_SIGNED_16);

    if (song_buf) {
        song_pos = 0;
        mpg123_replace_reader_handle(mh, read_mem, seek_mem, NULL);

        if (mpg123_open_handle(mh, NULL) != MPG123_OK) {
            output_log("Couldn't open memory stream\n");
            return 0;
        }
    } else {
        if (mpg123_open(mh, file) != MPG123_OK) {
            output_log("Couldn't open file\n");
            return 0;
        }
    }

    long decoded_rate;
    if (mpg123_getformat(mh, &decoded_rate, &audio_channels, &encoding) != MPG123_OK) {
        output_log("Couldn't get format\n");
        return 0;
    }

    rate = decoded_rate;
    buffSize = MP3_BUF_SIZE * audio_channels;

    return 1;
}

u32 decode_mp3(void* buffer) {
    size_t done = 0;
    mpg123_read(mh, (unsigned char *)(buffer), buffSize, &done);
    return done / (sizeof(int16_t));
}

float calculate_amplitude(float power) {
    if (state.practice_mode && !settingsState.practiceMusicSync) return 0.0f;
    if (game_state == STATE_MAIN_MENU) return 0.5f;

    static float prev = 0.0f;
    static float pulse = 0.0f;
    static float avg_delta = 0.0f;
    static float prev_power = 0.0f;

    float delta = power - prev;
    float abs_delta = fabsf(delta);

    // Low-pass filter the delta
    avg_delta = avg_delta + ((abs_delta - avg_delta) * 0.1f);

    // Detect note change: large RMS increase indicates a new note
    float rms_delta = power - prev_power;
    float abs_rms_delta = fabsf(rms_delta);
    float rms_thresh = avg_delta * POWER_THRESH_MULTIPLIER;

    if (abs_rms_delta > rms_thresh && rms_delta > 0.0f) {
        // Note changed, do pulse
        pulse = AMP_MAX;
    }

    pulse *= AMP_I_DECAY;

    if (pulse > AMP_MAX) pulse = AMP_MAX;
    if (pulse < AMP_MIN) pulse = AMP_MIN;

    prev = power;
    prev_power = power;

    return pulse;
}

float calculate_power(int16_t *samples, size_t frames, int channels) {
    uint64_t sum_squares = 0;
    uint32_t count = 0;

    for (size_t i = 0; i < frames; i++) {
        int16_t mono;

        if (channels == 2) {
            int16_t left  = samples[i*2];
            int16_t right = samples[i*2 + 1];
            mono = (left + right) / 2;
        } else {
            mono = samples[i];
        }

        sum_squares += mono * mono;
        count++;
    }

    if (count == 0) return 0.0f;

    return ((float)sum_squares / count) / (32768.0f * 32768.0f);
}

void audio_thread(void *const file) {
    skip = false;

    if (!mp3_init(file) || !audio_init()) {
        LightEvent_Signal(&startupEvent);
        return;
    }

    if (seek_target > 0) {   
        seek_mp3(seek_target);    
        seek_target = -1;
    }
    audio_started = true;
    LightEvent_Signal(&startupEvent);

    while (!quit && !skip) {
        for (int i = 0; i < NUM_BUFS; i++) {
            ndspWaveBuf *buf = &waveBuf[i];

            // Seek resets these same buffers. Keep the status check, decode and
            // submission together so a seek cannot queue pre-seek audio.
            LightLock_Lock(&decoderLock);
            if (!decoder_eof && (buf->status == NDSP_WBUF_DONE || buf->status == NDSP_WBUF_FREE)) {
                size_t read = decode_mp3(buf->data_pcm16);
                if (read == 0 && looping && mpg123_seek(mh, 0, SEEK_SET) >= 0)
                    read = decode_mp3(buf->data_pcm16);

                if (read > 0) {
                    size_t frames = read / channels_mp3();

                    float rms = calculate_power((int16_t*)buf->data_pcm16,
                                            frames,
                                            channels_mp3());

                    amplitude = calculate_amplitude(rms);
                    buf->nsamples = frames;
                    ndspChnWaveBufAdd(MUSIC_CHANNEL, buf);
                } else {
                    decoder_eof = true;
                    amplitude = calculate_amplitude(0);
                }
            }
            LightLock_Unlock(&decoderLock);
        }

        if (!quit && !skip) LightEvent_Wait(&soundEvent);
    }
}

// Play an mp3 file defined by a path
/*
Wii U menu music: where the menus play menuLoop, tv.mp3 plays on the TV and
gamepad.mp3 on the GamePad, each on its own speakers (Settings can turn it
off). Both are short loops, kept in RAM as 48 kHz stereo PCM.
*/
#define MENU_TV_CHANNEL  8
#define MENU_DRC_CHANNEL 9
static ndspWaveBuf menu_bufs[2];
static s16 *menu_pcm[2];
static bool menu_dual_playing;

static bool load_menu_track(int i, const char *path) {
    if (menu_pcm[i]) return true;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    s16 *pcm = size > 0 ? linearAlloc(size) : NULL;
    if (pcm && fread(pcm, 1, size, f) == (size_t)size) {
        menu_pcm[i] = pcm;
        memset(&menu_bufs[i], 0, sizeof(menu_bufs[i]));
        menu_bufs[i].data_vaddr = pcm;
        menu_bufs[i].nsamples = size / (2 * sizeof(s16));
        menu_bufs[i].looping = true;
    } else {
        linearFree(pcm);
    }
    fclose(f);
    return menu_pcm[i] != NULL;
}

static bool is_menu_loop(const char *path) {
    const char *name = strrchr(path, '/');
    return name && !strcmp(name, "/menuLoop.mp3");
}

static bool wiiu_menu_music_start(void) {
    if (!settingsState.wiiuMenuMusic) return false;
    if (menu_dual_playing) return true;
    if (!load_menu_track(0, "romfs:/songs/wiiu_tv.pcm") ||
        !load_menu_track(1, "romfs:/songs/wiiu_gamepad.pcm"))
        return false;
    for (int i = 0; i < 2; i++) {
        int ch = i ? MENU_DRC_CHANNEL : MENU_TV_CHANNEL;
        ndspChnReset(ch);
        ndspChnSetInterp(ch, NDSP_INTERP_POLYPHASE);
        ndspChnSetRate(ch, 48000);
        ndspChnSetFormat(ch, NDSP_FORMAT_STEREO_PCM16);
        ndspChnSetWiiUDevice(ch, i ? NDSP_WIIU_DRC : NDSP_WIIU_TV);
        menu_bufs[i].status = NDSP_WBUF_FREE;
        ndspChnWaveBufAdd(ch, &menu_bufs[i]);
    }
    menu_dual_playing = true;
    apply_volume_settings();
    amplitude = 0.5f;
    return true;
}

static void wiiu_menu_music_stop(void) {
    if (!menu_dual_playing) return;
    ndspChnReset(MENU_TV_CHANNEL);
    ndspChnReset(MENU_DRC_CHANNEL);
    menu_dual_playing = false;
}

// Settings: the option was changed while a menu plays its music
void wiiu_menu_music_refresh(void) {
    bool normal_menu = threadId && looping && !menu_dual_playing;
    if (!menu_dual_playing && !normal_menu) return;
    stop_mp3();
    play_mp3("romfs:/songs/menuLoop.mp3", true, 0);
}

int play_mp3(char *path, bool loop, float seek) {
    if (is_menu_loop(path) && wiiu_menu_music_start()) return 1;
    stop_mp3();
    if (access(path, F_OK) != 0) return 0;

    LightEvent_Init(&startupEvent, RESET_ONESHOT);
    LightEvent_Init(&soundEvent, RESET_ONESHOT);
    audio_started = false;
    decoder_eof = false;
    quit = false;
    looping = loop;

    seek_target = seek;

    int32_t priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    // ... then subtract 1, as lower number => higher actual priority ...
    priority -= 1;
    // ... finally, clamp it between 0x18 and 0x3F to guarantee that it's valid.
    priority = priority < 0x18 ? 0x18 : priority;
    priority = priority > 0x3F ? 0x3F : priority;

    threadId = threadCreate(audio_thread, path,
                                          THREAD_STACK_SZ, priority,
                                          THREAD_AFFINITY, true);

    if (!threadId) return 0;
    LightEvent_Wait(&startupEvent);
    if (audio_started) return 1;
    stop_mp3();
    return 0;
}

void seek(u32 location) {
    if (location <= mpg123_length(mh)) {
        mpg123_seek(mh, location, SEEK_SET);
    } else {
        mpg123_seek(mh, 0, SEEK_SET);
    }
}

// Set position in seconds
void seek_mp3(float time) {
    if (!audioBuffer) return;
    if (time < 0) time = 0;

    int location = time * samplerate_mp3();
    if (!quit) {
        LightLock_Lock(&decoderLock);
        bool oldstate = ndspChnIsPaused(MUSIC_CHANNEL);
        ndspChnSetPaused(MUSIC_CHANNEL, true);
        // Flush old audio
        ndspChnReset(MUSIC_CHANNEL);
        ndspSetOutputMode(NDSP_OUTPUT_STEREO);
        ndspChnSetInterp(MUSIC_CHANNEL, NDSP_INTERP_POLYPHASE);
        ndspChnSetRate(MUSIC_CHANNEL, samplerate_mp3());
        ndspChnSetFormat(MUSIC_CHANNEL, channels_mp3() == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
        ndspSetCallback(audioCallback, NULL);

        seek(location);
        decoder_eof = false;

        for (int i = 0; i < NUM_BUFS; i++) {
            memset(&waveBuf[i], 0, sizeof(ndspWaveBuf));
            waveBuf[i].data_vaddr = audioBuffer + i * buffsize_mp3() * channels_mp3();
        }
        ndspChnSetPaused(MUSIC_CHANNEL, oldstate); //once the seeking is done, playback can continue.
        apply_volume_settings();
        LightLock_Unlock(&decoderLock);
        LightEvent_Signal(&soundEvent);
    }
}

// Pause or unpause playback
void toggle_playback_mp3() {
    paused = !ndspChnIsPaused(MUSIC_CHANNEL);
    ndspChnSetPaused(MUSIC_CHANNEL, paused);
}

void pause_playback_mp3() {
    paused = true;
    ndspChnSetPaused(MUSIC_CHANNEL, paused);
}

void unpause_playback_mp3() {
    paused = false;
    ndspChnSetPaused(MUSIC_CHANNEL, paused);
    if (threadId) LightEvent_Signal(&soundEvent);
}

void fade_to_amplitude(float new_amplitude) {
    amplitude = calculate_amplitude(new_amplitude);
}

// Play an mp3 from a pre-loaded memory buffer
int play_mp3_buf(void *buf, size_t sz, bool loop, float seek) {
    if (!buf || sz == 0) return 0;

    stop_mp3();

    LightEvent_Init(&startupEvent, RESET_ONESHOT);
    LightEvent_Init(&soundEvent, RESET_ONESHOT);
    audio_started = false;
    decoder_eof = false;
    quit = false;
    looping = loop;
    seek_target = seek;

    song_buf = buf;
    song_sz = sz;
    song_pos = 0;

    int32_t priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    priority -= 1;
    priority = priority < 0x18 ? 0x18 : priority;
    priority = priority > 0x3F ? 0x3F : priority;

    threadId = threadCreate(audio_thread, NULL, THREAD_STACK_SZ, priority, THREAD_AFFINITY, true);
    if (!threadId) {
        free(song_buf);
        song_buf = NULL;
        song_sz = 0;
        song_pos = 0;
        return 0;
    }

    LightEvent_Wait(&startupEvent);
    if (audio_started) return 1;
    stop_mp3();
    return 0;
}

// Stop playback
void stop_mp3() {
    wiiu_menu_music_stop();
    if (!quit && threadId) {
        quit = true;
        
        LightEvent_Signal(&soundEvent);
        
        threadJoin(threadId, U64_MAX);
        
        threadId = NULL;
        audio_exit();
    }

    if (song_buf) {
        free(song_buf);
        song_buf = NULL;
    }
    song_sz = 0;
    song_pos = 0;
    paused = false;
}
