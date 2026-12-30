// The sounds that go with a held gesture. Metal Gear Online has four, and none of them is a recording: they are plain tones, that its
// sound engine makes from a few numbers. So they are made here from the same numbers, and nothing of its files is needed. They
// play next to the game's own sound, and only you hear them.
#include "common.h"
#include <math.h>
#include <mmsystem.h>
#include <atomic>
struct Tone { float hz, gain, attack, decay, level, release, stop; int wave; }; // the levels are in decibels, the times in seconds. stop: how long it fades when the button is let go. wave: 0 sine, 2 square, 3 saw
static const Tone TONES[] = { { 440, -9, .02f, .4f, -3, .25f, .4f, 0 }, { 220, -10, .01f, .2f, -6, .25f, .4f, 3 }, { 110, -2, .01f, .2f, -11, .1f, .15f, 2 } };
static std::atomic<bool> s_run, s_down; static std::atomic<float> s_note; static std::atomic<int> s_kind; static std::atomic<DWORD> s_used;
// The fourth are drums: what is hit depends on the note, six semitones each: kick, snare, hi-hat and cymbal. They ring out by themselves. from, to: the kick falls from one to the other. wave: 1 triangle, 4 white and 5 pink noise
struct Drum { float gain, from, to, decay, level, release; int wave; }; static const Drum DRUMS[] = { { -1, 400, 20, .03f, 0, .04f, 1 }, { 0, 0, 0, .05f, -12, .18f, 5 }, { -2, 0, 0, .02f, -24, .04f, 4 }, { -4, 0, 0, .06f, -18, .55f, 4 } };
static int drum_of(float note) { return note < -6 ? 0 : note < 0 ? 1 : note < 6 ? 2 : 3; }
struct Hit { int drum = -1; float t = 0, phase = 0, pink[3] = {}; uint32_t seed = 0x1234567; };
static float hit(Hit &h) // the next sample of it
{
    if (h.drum < 0) return 0; const Drum &d = DRUMS[h.drum]; const float dt = 1.f / 48000, end = d.decay + d.release, db = h.t < d.decay ? d.level * h.t / d.decay : d.level; float a = powf(10, db / 20); if (h.t > d.decay) a *= 1 - (h.t - d.decay) / d.release; if (h.t >= end) { h.drum = -1; return 0; }
    float v; if (d.wave == 1) { h.phase += d.from * powf(d.to / d.from, h.t / end) * dt; h.phase -= floorf(h.phase); v = 4 * fabsf(h.phase - .5f) - 1; }
    else { h.seed ^= h.seed << 13; h.seed ^= h.seed >> 17; h.seed ^= h.seed << 5; v = (float)(int32_t)h.seed / 2147483648.f; if (d.wave == 5) { h.pink[0] = .99765f * h.pink[0] + v * .0990460f; h.pink[1] = .963f * h.pink[1] + v * .2965164f; h.pink[2] = .57f * h.pink[2] + v * 1.0526913f; v = (h.pink[0] + h.pink[1] + h.pink[2] + v * .1848f) * .25f; } }
    h.t += dt; return v * a * powf(10, d.gain / 20);
}
enum { RATE = 48000, PART = 480, PARTS = 5 };
static float edge(float t, float d) { if (t < d) { t /= d; return t + t - t * t - 1; } if (t > 1 - d) { t = (t - 1) / d; return t * t + t + t + 1; } return 0; } // takes the harsh part off a square or a saw
static DWORD WINAPI play(void *)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); WAVEFORMATEX w = { WAVE_FORMAT_PCM, 2, RATE, RATE * 4, 4, 16, 0 }; HWAVEOUT o; HANDLE ev = CreateEventW(0, FALSE, FALSE, 0);
    if (const MMRESULT r = waveOutOpen(&o, WAVE_MAPPER, &w, (DWORD_PTR)ev, 0, CALLBACK_EVENT)) { static bool said; if (!said) put("! gestures: no sound (%u)", r); said = true; CloseHandle(ev); s_run = false; return 0; }
    static int16_t data[PARTS][PART * 2]; WAVEHDR h[PARTS] = {}; for (int i = 0; i < PARTS; i++) { h[i].lpData = (LPSTR)data[i]; h[i].dwBufferLength = sizeof data[i]; waveOutPrepareHeader(o, &h[i], sizeof h[i]); h[i].dwFlags |= WHDR_DONE; }
    float phase = 0, note = 0, amp = 0, held = 0, fade = 0; bool was = false; int drum = -1; static bool said; if (!said) put("gestures: sound opened"); said = true;
    while (GetTickCount() - s_used < 3000) {
        for (int b = 0; b < PARTS; b++) {
            if (!(h[b].dwFlags & WHDR_DONE)) continue;
            if (s_kind == 3) { // each press is one hit, and so is going over to another drum
                static Hit now; const bool down = s_down; const int which = drum_of(s_note); if (down && (!was || which != drum)) { const uint32_t seed = now.seed; now = Hit(); now.drum = which; now.seed = seed; } was = down; drum = which; amp = 0; const float volume = g_set.tone_volume; for (int i = 0; i < PART; i++) { const int16_t s = (int16_t)(std::max(-1.f, std::min(1.f, hit(now) * volume * sqrtf(volume))) * 32000); data[b][i * 2] = data[b][i * 2 + 1] = s; }
                h[b].dwFlags &= ~WHDR_DONE; waveOutWrite(o, &h[b], sizeof h[b]); continue; }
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
