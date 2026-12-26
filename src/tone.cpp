// The sounds that go with a held gesture. Metal Gear Online has three, and none of them is a recording: they are plain tones, that its
// sound engine makes from a few numbers. So they are made here from the same numbers, and nothing of its files is needed. They
// play next to the game's own sound, and only you hear them.
#include "common.h"
#include <math.h>
#include <mmsystem.h>
#include <atomic>
struct Tone { float hz, gain, attack, decay, level, release, stop; int wave; }; // the levels are in decibels, the times in seconds. stop: how long it fades when the button is let go. wave: 0 sine, 2 square, 3 saw
static const Tone TONES[] = { { 440, -9, .02f, .4f, -3, .25f, .4f, 0 }, { 220, -10, .01f, .2f, -6, .25f, .4f, 3 }, { 110, -2, .01f, .2f, -11, .1f, .15f, 2 } };
static std::atomic<bool> s_run, s_down; static std::atomic<float> s_note; static std::atomic<int> s_kind; static std::atomic<DWORD> s_used;
enum { RATE = 48000, PART = 480, PARTS = 5 };
static float edge(float t, float d) { if (t < d) { t /= d; return t + t - t * t - 1; } if (t > 1 - d) { t = (t - 1) / d; return t * t + t + t + 1; } return 0; } // takes the harsh part off a square or a saw
static DWORD WINAPI play(void *)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); WAVEFORMATEX w = { WAVE_FORMAT_PCM, 2, RATE, RATE * 4, 4, 16, 0 }; HWAVEOUT o; HANDLE ev = CreateEventW(0, FALSE, FALSE, 0);
    if (const MMRESULT r = waveOutOpen(&o, WAVE_MAPPER, &w, (DWORD_PTR)ev, 0, CALLBACK_EVENT)) { static bool said; if (!said) put("! gestures: no sound (%u)", r); said = true; CloseHandle(ev); s_run = false; return 0; }
    static int16_t data[PARTS][PART * 2]; WAVEHDR h[PARTS] = {}; for (int i = 0; i < PARTS; i++) { h[i].lpData = (LPSTR)data[i]; h[i].dwBufferLength = sizeof data[i]; waveOutPrepareHeader(o, &h[i], sizeof h[i]); h[i].dwFlags |= WHDR_DONE; }
    float phase = 0, note = 0, amp = 0, held = 0, fade = 0; bool was = false; static bool said; if (!said) put("gestures: sound opened"); said = true;
    while (GetTickCount() - s_used < 3000) {
        for (int b = 0; b < PARTS; b++) {
            if (!(h[b].dwFlags & WHDR_DONE)) continue;
            const Tone &t = TONES[std::max(0, std::min(2, s_kind.load()))]; const bool down = s_down; const float to = s_note, volume = g_set.tone_volume; auto db = [](float d) { return powf(10, d / 20); };
            if (down && !was) { held = 0; if (amp < .001f) { note = to; phase = 0; } }
            was = down;
            for (int i = 0; i < PART; i++) {
                const float dt = 1.f / RATE; note += std::max(-1.f, std::min(1.f, to - note)) * 15 * dt; // it slides from one note to the next
                float want; if (down) { held += dt; want = held < t.attack ? held / t.attack : held < t.attack + t.decay ? db(t.level * (held - t.attack) / t.decay) : db(t.level); amp += (want - amp) * std::min(1.f, dt * 400); fade = amp / (t.stop * RATE); } else amp = std::max(0.f, amp - fade);
                const float hz = t.hz * powf(2, (note + 2) / 12), d = hz * dt; phase += d; if (phase >= 1) phase -= 1;
                float v = t.wave == 0 ? sinf(phase * 6.2831853f) : t.wave == 3 ? 2 * phase - 1 - edge(phase, d) : (phase < .5f ? 1 : -1) + edge(phase, d) - edge(fmodf(phase + .5f, 1), d);
                v *= amp * db(t.gain) * volume * sqrtf(volume); const int16_t s = (int16_t)(std::max(-1.f, std::min(1.f, v)) * 32000); data[b][i * 2] = data[b][i * 2 + 1] = s;
            }
            h[b].dwFlags &= ~WHDR_DONE; waveOutWrite(o, &h[b], sizeof h[b]);
        }
        WaitForSingleObject(ev, 50);
    }
    waveOutReset(o); for (auto &x : h) waveOutUnprepareHeader(o, &x, sizeof x);
    waveOutClose(o); CloseHandle(ev); s_run = false; return 0;
}
void tone_set(bool down, float note) // while a gesture is held, over and over
{
    if (!g_set.tone) { s_down = false; return; }
    s_kind = g_set.tone - 1; if (down) s_note = note; s_down = down; s_used = GetTickCount(); if (!s_run.exchange(true)) { if (HANDLE t = CreateThread(0, 0, play, 0, 0, 0)) CloseHandle(t); else s_run = false; }
}
void tone_off() { s_down = false; }
