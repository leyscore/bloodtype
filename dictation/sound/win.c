// Windows: waveIn and waveOut, there since always. They convert to 16,000 samples by themselves.
#include "sound.h"
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <mmsystem.h>
#include <stdbool.h>
#include <string.h>

// A minute, for a slow model that is still being read while the person speaks.
enum { RING = 16000 * 60, BLOCK = 320, BLOCKS = 100 };

static struct {
    SRWLOCK lock;
    CONDITION_VARIABLE came;
    HWAVEIN in;
    WAVEHDR head[BLOCKS];
    int16_t block[BLOCKS][BLOCK];
    int16_t *ring;
    uint64_t from, to;
    bool closing;
    SRWLOCK one;
    HWAVEOUT out;
    WAVEHDR played;
    int16_t *copy;
} M = { .lock = SRWLOCK_INIT, .came = CONDITION_VARIABLE_INIT, .one = SRWLOCK_INIT };

static DWORD WINAPI pump(void *arg) {
    HANDLE told = arg;
    int at = 0;
    while (WaitForSingleObject(told, 200) != WAIT_FAILED && !M.closing) {
        while (M.head[at].dwFlags & WHDR_DONE) {
            AcquireSRWLockExclusive(&M.lock);
            uint64_t n = M.head[at].dwBytesRecorded / 2;
            for (uint64_t i = 0; i < n; i++) M.ring[M.to++ % RING] = M.block[at][i];
            if (M.to - M.from > RING) M.from = M.to - RING;
            ReleaseSRWLockExclusive(&M.lock);
            WakeConditionVariable(&M.came);
            M.head[at].dwFlags &= ~(DWORD)WHDR_DONE;
            waveInAddBuffer(M.in, &M.head[at], sizeof M.head[at]);
            at = (at + 1) % BLOCKS;
        }
    }
    return 0;
}

static HANDLE told, pumping;

static uint64_t narrow(const wchar_t *u, uint8_t *to, uint64_t cap) { int n = WideCharToMultiByte(CP_UTF8, 0, u, (int)wcslen(u), (char *)to, (int)cap, NULL, NULL); return n > 0 ? (uint64_t)n : 0; }

// The loudspeakers, open since the first sound, unless one is still heard.
static void rest(void) {
    AcquireSRWLockExclusive(&M.one);
    if (M.out && M.copy && (M.played.dwFlags & WHDR_DONE)) {
        waveOutUnprepareHeader(M.out, &M.played, sizeof M.played);
        waveOutClose(M.out);
        HeapFree(GetProcessHeap(), 0, M.copy);
        M.out = NULL;
        M.copy = NULL;
    }
    ReleaseSRWLockExclusive(&M.one);
}

int32_t dictation_sound_open(const uint8_t *name, uint64_t len) {
    if (M.in) return 0;
    UINT which = WAVE_MAPPER, all = waveInGetNumDevs();
    if (!all) return 1;
    for (UINT i = 0; i < all && len; i++) {
        WAVEINCAPSW c;
        uint8_t said[128];
        if (waveInGetDevCapsW(i, &c, sizeof c) == 0 && narrow(c.szPname, said, sizeof said) == len && memcmp(said, name, len) == 0) which = i;
    }
    if (!M.ring) M.ring = HeapAlloc(GetProcessHeap(), 0, RING * 2);
    if (!M.ring) return 1;
    WAVEFORMATEX f = { .wFormatTag = WAVE_FORMAT_PCM, .nChannels = 1, .nSamplesPerSec = 16000, .nAvgBytesPerSec = 32000, .nBlockAlign = 2, .wBitsPerSample = 16 };
    told = CreateEventW(NULL, FALSE, FALSE, NULL);
    MMRESULT r = waveInOpen(&M.in, which, &f, (DWORD_PTR)told, 0, CALLBACK_EVENT);
    if (r != 0) { M.in = NULL; CloseHandle(told); return r == MMSYSERR_ALLOCATED || r == MMSYSERR_BADDEVICEID || r == MMSYSERR_NODRIVER ? 1 : 2; }
    M.from = M.to = 0;
    M.closing = false;
    for (int i = 0; i < BLOCKS; i++) {
        M.head[i] = (WAVEHDR){ .lpData = (LPSTR)M.block[i], .dwBufferLength = sizeof M.block[i] };
        waveInPrepareHeader(M.in, &M.head[i], sizeof M.head[i]);
        waveInAddBuffer(M.in, &M.head[i], sizeof M.head[i]);
    }
    pumping = CreateThread(NULL, 0, pump, told, 0, NULL);
    waveInStart(M.in);
    return 0;
}

uint64_t dictation_sound_read(int16_t *to, uint64_t cap, uint64_t least, uint32_t ms) {
    uint64_t until = GetTickCount64() + ms, n = 0;
    if (!M.ring) return 0;
    AcquireSRWLockExclusive(&M.lock);
    while (M.to - M.from < least) {
        uint64_t now = GetTickCount64();
        if (now >= until || !SleepConditionVariableSRW(&M.came, &M.lock, (DWORD)(until - now), 0)) break;
    }
    while (n < cap && M.from < M.to) to[n++] = M.ring[M.from++ % RING];
    ReleaseSRWLockExclusive(&M.lock);
    return n;
}

void dictation_sound_close(void) {
    if (!M.in) return;
    M.closing = true;
    SetEvent(told);
    WaitForSingleObject(pumping, 2000);
    CloseHandle(pumping);
    waveInReset(M.in);
    for (int i = 0; i < BLOCKS; i++) waveInUnprepareHeader(M.in, &M.head[i], sizeof M.head[i]);
    waveInClose(M.in);
    CloseHandle(told);
    M.in = NULL;
    AcquireSRWLockExclusive(&M.lock);
    HeapFree(GetProcessHeap(), 0, M.ring);
    M.ring = NULL;
    ReleaseSRWLockExclusive(&M.lock);
    rest();
}

uint64_t dictation_sound_names(uint8_t *to, uint64_t cap) {
    uint64_t n = 0;
    for (UINT i = 0, all = waveInGetNumDevs(); i < all; i++) {
        WAVEINCAPSW c;
        if (waveInGetDevCapsW(i, &c, sizeof c) != 0 || cap - n < 130) continue;
        n += narrow(c.szPname, to + n, cap - n - 1);
        to[n++] = '\n';
    }
    return n;
}

static void play(const int16_t *from, uint64_t n) {
    if (!M.out) {
        WAVEFORMATEX f = { .wFormatTag = WAVE_FORMAT_PCM, .nChannels = 1, .nSamplesPerSec = 44100, .nAvgBytesPerSec = 88200, .nBlockAlign = 2, .wBitsPerSample = 16 };
        if (waveOutOpen(&M.out, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != 0) { M.out = NULL; return; }
    }
    waveOutReset(M.out);
    if (M.copy) { waveOutUnprepareHeader(M.out, &M.played, sizeof M.played); HeapFree(GetProcessHeap(), 0, M.copy); }
    M.copy = HeapAlloc(GetProcessHeap(), 0, n * 2);
    if (!M.copy) return;
    memcpy(M.copy, from, n * 2);
    M.played = (WAVEHDR){ .lpData = (LPSTR)M.copy, .dwBufferLength = (DWORD)(n * 2) };
    waveOutPrepareHeader(M.out, &M.played, sizeof M.played);
    waveOutWrite(M.out, &M.played, sizeof M.played);
}
void dictation_sound_play(const int16_t *from, uint64_t n) {
    if (n == 0 || n > 441000) return;
    AcquireSRWLockExclusive(&M.one);
    play(from, n);
    ReleaseSRWLockExclusive(&M.one);
}

static struct { HANDLE t; float was, low; } H;
// Goes to `to` in an eighth of a second, so that nothing jumps.
static void slide(IAudioEndpointVolume *v, float from, float to) {
    for (int i = 1; i <= 8; i++) { IAudioEndpointVolume_SetMasterVolumeLevelScalar(v, from + (to - from) * (float)i / 8, NULL); if (i < 8) Sleep(15); }
}
static DWORD WINAPI turn(void *down) {
    IMMDeviceEnumerator *all = NULL;
    IMMDevice *d = NULL;
    IAudioEndpointVolume *v = NULL;
    float now = 0;
    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED))) return 0;
    if (SUCCEEDED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void **)&all))
        && SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(all, eRender, eMultimedia, &d))
        && SUCCEEDED(IMMDevice_Activate(d, &IID_IAudioEndpointVolume, CLSCTX_ALL, NULL, (void **)&v))
        && SUCCEEDED(IAudioEndpointVolume_GetMasterVolumeLevelScalar(v, &now))) {
        if (down && H.was == 0 && now > 0.03f) {
            slide(v, now, now * 0.3f);
            // As the device rounded it.
            if (SUCCEEDED(IAudioEndpointVolume_GetMasterVolumeLevelScalar(v, &H.low))) H.was = now;
        } else if (!down && H.was > 0 && now > H.low - 0.01f && now < H.low + 0.01f) slide(v, now, H.was);
    }
    if (!down) H.was = 0;
    if (v) IAudioEndpointVolume_Release(v);
    if (d) IMMDevice_Release(d);
    if (all) IMMDeviceEnumerator_Release(all);
    CoUninitialize();
    return 0;
}
void dictation_sound_hush(uint32_t what) {
    if (H.t) { WaitForSingleObject(H.t, 2000); CloseHandle(H.t); H.t = NULL; }
    if (what == 2 || (what == 0 && H.was == 0)) return;
    H.t = CreateThread(NULL, 0, turn, what ? (void *)1 : NULL, 0, NULL);
}
