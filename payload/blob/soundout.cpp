#include "soundout.h"

#include <stdint.h>
#include <stdio.h>

#include "host_slots.h"
#include "sound.h"
#include "tick.h"

extern "C" void logLine(const char* text);

namespace vp {
namespace {

template <class F> F* at(uint64_t slot) { return *reinterpret_cast<F* const*>(slot); }
#define GAME(type, name) at<type>(VP_SLOT_##name)

constexpr int kSystem = 0xFF, kMain = 0, kStereo16 = 1, kBlock = 256;
constexpr int kMostErrors = 50, kThreadPriority = 500;
constexpr uint32_t kBlockUs = 1000000u * kBlock / kSoundRate;
constexpr uint32_t kAgain = 60, kSlowUs = 250000;

enum class State : int { Closed, Starting, Pending, Open, Failed };
int g_state;
SoundWay g_way;
int g_port = -1;
bool g_thread, g_short;
uint32_t g_wait, g_refused;
uint32_t g_blocks, g_loud, g_errors, g_last_error, g_told;
alignas(64) int16_t g_out[2][kBlock * 2];

State state() {
    return static_cast<State>(__atomic_load_n(&g_state, __ATOMIC_ACQUIRE));
}

void publish(State value) {
    __atomic_store_n(&g_state, static_cast<int>(value), __ATOMIC_RELEASE);
}

bool claim(State from) {
    int was = static_cast<int>(from);
    return __atomic_compare_exchange_n(&g_state, &was, static_cast<int>(State::Starting), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

void* run(void*) {
    while (state() != State::Open)
        GAME(int(uint32_t), sceKernelUsleep)(10000);

    int errors = 0;
    for (int turn = 0;; turn ^= 1) {
        sound_hold(tick_sounds_held());
        if (sound_mix(g_out[turn], kBlock)) __atomic_add_fetch(&g_loud, 1, __ATOMIC_RELAXED);
        const int result = g_way == SoundWay::Play ? GAME(int(int, const void*), sceAudioOutOutput)(g_port, g_out[turn]) : 0;
        if (g_way != SoundWay::Play) GAME(int(uint32_t), sceKernelUsleep)(kBlockUs);
        __atomic_add_fetch(&g_blocks, 1, __ATOMIC_RELAXED);
        if (result >= 0) { errors = 0; continue; }
        __atomic_store_n(&g_last_error, static_cast<uint32_t>(result), __ATOMIC_RELAXED);
        __atomic_add_fetch(&g_errors, 1, __ATOMIC_RELEASE);

        // No hay funcion para cerrar la salida. No abrir otra encima.
        if (errors < kMostErrors) errors++;
        GAME(int(uint32_t), sceKernelUsleep)(errors < kMostErrors ? kBlockUs : kSlowUs);
    }
}

bool fail(const char* what, int code) {
    char line[120];
    snprintf(line, sizeof line, "[sonido] %s: %08x. Los mods no sonaran", what, static_cast<unsigned>(code));
    logLine(line);
    publish(State::Failed);
    return false;
}

// Solo entra el que ha pasado el estado a Starting.
bool start() {
    if (!g_thread) {
        void* thread = nullptr;
        const int made = GAME(int(void**, const void*, void* (*)(void*), void*, const char*), scePthreadCreate)(&thread, nullptr, &run, nullptr, "viceport sonido");
        if (made) {
            if (!g_short) {
                char line[120];
                snprintf(line, sizeof line, "[sonido] no hay hilo todavia: %08x. Se vuelve a intentar", static_cast<unsigned>(made));
                logLine(line);
                g_short = true;
            }
            publish(State::Pending);
            return false;
        }
        GAME(int(void*, int), scePthreadSetprio)(thread, kThreadPriority);
        g_thread = true;
    }

    if (g_way == SoundWay::Play) {
        g_port = GAME(int(int, int, int, uint32_t, uint32_t, uint32_t), sceAudioOutOpen)(kSystem, kMain, 0, kBlock, kSoundRate, kStereo16);
        if (g_port < 0) {
            if (g_refused < 5) {
                char line[120];
                snprintf(line, sizeof line, "[sonido] salida rechazada: %08x. Se vuelve a intentar", static_cast<unsigned>(g_port));
                logLine(line);
                g_refused++;
            }
            g_wait = kAgain;
            publish(State::Pending);
            return false;
        }
    }

    char line[120];
    snprintf(line, sizeof line, "[sonido] %s: salida %#x, %d Hz, trozos de %d", g_way == SoundWay::Play ? "abierto" : "solo se apunta, no suena", static_cast<unsigned>(g_port), kSoundRate, kBlock);
    logLine(line);
    publish(State::Open);
    return true;
}

}

bool soundout_start(SoundWay way) {
    const State current = state();
    if (current == State::Open) return true;
    if (current == State::Pending) {
        if (!claim(State::Pending)) return state() == State::Open;
        if (g_wait) {
            publish(State::Pending);
            return false;
        }
        return start();
    }
    if (current != State::Closed || !claim(State::Closed))
        return state() == State::Open;

    if (way == SoundWay::Off) {
        logLine("[sonido] apagado en mods/viceport.ini");
        publish(State::Failed);
        return false;
    }

    const uint64_t slots[] = {VP_SLOT_sceAudioOutOpen, VP_SLOT_sceAudioOutOutput, VP_SLOT_scePthreadCreate, VP_SLOT_scePthreadSetprio, VP_SLOT_sceKernelUsleep};
    for (const uint64_t slot : slots)
        if (const uint64_t fn = *reinterpret_cast<const uint64_t*>(slot); fn <= 0xffff || fn >> 47) return fail("falta una funcion de la consola", 0);

    g_way = way;
    return start();
}

void soundout_frame() {
    if (state() == State::Pending && claim(State::Pending)) {
        if (g_wait) g_wait--;
        if (g_wait) {
            publish(State::Pending);
            return;
        }
        if (!start()) return;
    }

    if (state() != State::Open) return;
    const uint32_t errors = __atomic_load_n(&g_errors, __ATOMIC_ACQUIRE);
    char line[120];

    if (errors && !(__atomic_fetch_or(&g_told, 1u, __ATOMIC_RELAXED) & 1u)) {
        snprintf(line, sizeof line, "[sonido] la consola rechaza un trozo: %08x", static_cast<unsigned>(__atomic_load_n(&g_last_error, __ATOMIC_RELAXED)));
        logLine(line);
    }

    const uint32_t loud = __atomic_load_n(&g_loud, __ATOMIC_RELAXED);
    if (loud >= 100 && !(__atomic_fetch_or(&g_told, 2u, __ATOMIC_RELAXED) & 2u)) {
        snprintf(line, sizeof line, "[sonido] %u trozos, %u con sonido, %u rechazados",
                 __atomic_load_n(&g_blocks, __ATOMIC_RELAXED), loud, errors);
        logLine(line);
    }
}

}
