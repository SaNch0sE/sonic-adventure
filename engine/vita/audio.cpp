/* the sound's thread, on core 2. the game's calls reach the mixer through the engine's names, which the link wraps: the
 * stubs give those names to the rest of the slice */
#include "audio.h"

#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <string.h>

#include "sound.h"

namespace {

constexpr uint32_t GRAIN = 512; /* frames a block */
constexpr uint32_t BLOCK_US = GRAIN * 10000 / 441; /* 11,609 us */

pc::Sound sound;
bool opened;
volatile bool leaving;
int thread = -1, port = -1;
FILE *record;
uint32_t recorded;
struct {
    uint32_t blocks, late, refused_by_port;
    unsigned long long spent, most;
    uint32_t spread[12]; /* blocks by the ms they took */
} told;

uint64_t clock_us()
{
    return sceKernelGetSystemTimeWide();
}

void wav_head(uint32_t bytes)
{
    const uint32_t riff = 36 + bytes, format = 16, rate = SA_PC_SOUND_RATE, speed = rate * 4;
    const uint16_t kind[2] = {1, 2}, unit[2] = {4, 16};

    fwrite("RIFF", 1, 4, record);
    fwrite(&riff, 4, 1, record);
    fwrite("WAVEfmt ", 1, 8, record);
    fwrite(&format, 4, 1, record);
    fwrite(kind, 2, 2, record);
    fwrite(&rate, 4, 1, record);
    fwrite(&speed, 4, 1, record);
    fwrite(unit, 2, 2, record);
    fwrite("data", 1, 4, record);
    fwrite(&bytes, 4, 1, record);
}

int play(SceSize, void *)
{
    alignas(64) static int16_t blocks[2][GRAIN * 2];

    __asm__ volatile("vmsr fpscr, %0" : : "r"(1U << 24)); /* to nearest, tiny numbers as zero */
    for (uint32_t at = 0; !leaving; at ^= 1) {
        unsigned long long before = sceKernelGetSystemTimeWide(), took;

        sound.render(blocks[at], GRAIN);
        took = sceKernelGetSystemTimeWide() - before;
        told.blocks++;
        told.spent += took;
        told.most = took > told.most ? took : told.most;
        told.late += took > BLOCK_US;
        told.spread[took / 1000 < 11 ? took / 1000 : 11]++;
        if (record) {
            recorded += static_cast<uint32_t>(fwrite(blocks[at], 1, sizeof blocks[at], record));
        }
        if (sceAudioOutOutput(port, blocks[at]) < 0) {
            told.refused_by_port++;
            sceKernelDelayThread(BLOCK_US);
        }
    }
    return 0;
}

} // namespace

extern "C" int audio_open(const char *wav, int echo)
{
    sound.echo = echo != 0;
    sound.master = 0.25F;
    sound.clock = clock_us;
    /* only this kind of port takes the sound chip's rate */
    port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, GRAIN, SA_PC_SOUND_RATE, SCE_AUDIO_OUT_MODE_STEREO);
    if (port < 0 || !sound.create()) {
        fprintf(stderr, "sound: no port or no memory: %#x\n", static_cast<unsigned>(port));
        return 0;
    }
    if (wav && wav[0] && (record = fopen(wav, "wb"))) {
        setvbuf(record, nullptr, _IOFBF, 1U << 18);
        wav_head(0);
    }
    /* ahead of the rest of its core, as a late block is heard */
    thread = sceKernelCreateThread("sound", play, 0x10000100 - 0x20, 0x20000, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr);
    if (thread < 0 || sceKernelStartThread(thread, 0, nullptr) < 0) {
        fprintf(stderr, "sound: no thread\n");
        return 0;
    }
    opened = true;
    return 1;
}

extern "C" void audio_close(void)
{
    if (!opened) {
        return;
    }
    opened = false;
    leaving = true;
    sceKernelWaitThreadEnd(thread, nullptr, nullptr);
    if (record) {
        rewind(record);
        wav_head(recorded);
        fclose(record);
    }
    const sa_pc_sound_stats stats = sound.stats();

    fprintf(stderr, "sound: %u blocks of %u frames; %.2f ms a block of %.2f, most %.2f, %u late: %.1f%% of core 2\n",
            static_cast<unsigned>(told.blocks), static_cast<unsigned>(GRAIN),
            static_cast<double>(told.spent) / 1000 / told.blocks, BLOCK_US / 1000.0, static_cast<double>(told.most) / 1000,
            static_cast<unsigned>(told.late), static_cast<double>(told.spent) * 100 / told.blocks / BLOCK_US);
    fprintf(stderr, "sound: a block's voices %.2f ms, streams %.2f, echo %.2f\n", static_cast<double>(sound.voices_took) / 1000 / told.blocks,
            static_cast<double>(sound.streams_took) / 1000 / told.blocks, static_cast<double>(sound.echo_took) / 1000 / told.blocks);
    fprintf(stderr, "sound: blocks by ms:");
    for (uint32_t n : told.spread) {
        fprintf(stderr, " %u", static_cast<unsigned>(n));
    }
    fprintf(stderr,
            "\nsound: at most %u voices and %u queued; %u refused, %u notes unplayed, %u blocks the port refused, "
            "%u frames a stream waited for its bytes\n",
            static_cast<unsigned>(stats.most_voices), static_cast<unsigned>(stats.most_queued),
            static_cast<unsigned>(stats.refused), static_cast<unsigned>(stats.unplayed),
            static_cast<unsigned>(told.refused_by_port), static_cast<unsigned>(stats.starved));
}

static FILE *command_log;
extern "C" unsigned long native_vsyncs;

extern "C" void audio_log_open(const char *path)
{
    static char held[1 << 16];

    if ((command_log = fopen(path, "w"))) {
        setvbuf(command_log, held, _IOFBF, sizeof held);
    }
}

extern "C" void audio_log_flush(void)
{
    if (command_log) {
        fflush(command_log);
    }
}

extern "C" void audio_dolphin_tick(void)
{
    static uint32_t next;
    const uint32_t channel = next % 15, port = next / 15 % 2;
    const uint32_t midi[][3] = {{0xb0, 32, 1}, {0xc0, 8, 0}, {0xb0, 10, 64}, {0xe0, 0, 64}, {0xb0, 1, 127},
                                {0x90, 60, 127}, {0xb0, 7, 106}};
    sa_audio_command c[sizeof midi / sizeof midi[0]] = {};

    for (uint32_t i = 0; i < sizeof midi / sizeof midi[0]; i++) {
        c[i].head.kind = SA_REC_AUDIO;
        c[i].head.size = sizeof c[i];
        c[i].kind = SA_AUDIO_MIDI;
        c[i].key.space = SA_SPACE_VALUE;
        c[i].key.id = port;
        c[i].value = static_cast<int32_t>((midi[i][0] | channel) | midi[i][1] << 8 | midi[i][2] << 16);
    }
    next++;
    sound.submit(c, sizeof midi / sizeof midi[0]);
}

extern "C" sa_result __wrap_sa_audio_submit(sa_engine *, const sa_audio_command *commands, uint32_t count)
{
    for (uint32_t i = 0; command_log && i < count; i++) {
        const sa_audio_command &c = commands[i];

        fprintf(command_log, "%lu kind %u key %u sound %ld value %08lx priority %ld updates %ld\n", native_vsyncs,
                static_cast<unsigned>(c.kind), static_cast<unsigned>(c.key.id), static_cast<long>(c.sound),
                static_cast<unsigned long>(static_cast<uint32_t>(c.value)), static_cast<long>(c.priority),
                static_cast<long>(c.updates));
    }
    return sound.submit(commands, count);
}

extern "C" sa_result __wrap_sa_audio_load(sa_engine *, const sa_audio_bank *bank)
{
    return sound.load(*bank);
}

extern "C" sa_result __wrap_sa_audio_stream(sa_engine *, uint32_t stream, const void *data, uint32_t bytes)
{
    return sound.stream(stream, data, bytes);
}

extern "C" sa_result __wrap_sa_audio_stream_part(sa_engine *, uint32_t stream, const void *data, uint32_t bytes,
                                                 uint32_t total)
{
    return sound.stream(stream, data, bytes, total);
}

extern "C" sa_result __wrap_sa_audio_stream_more(sa_engine *, uint32_t stream, const void *data, uint32_t bytes)
{
    return sound.stream_more(stream, data, bytes);
}

extern "C" sa_result __wrap_sa_audio_stream_room(sa_engine *, uint32_t stream, uint32_t *room)
{
    return sound.stream_room(stream, *room);
}
