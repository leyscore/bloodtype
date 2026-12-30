// Linux: PulseAudio's simple interface, that PipeWire answers too. Found as the program runs: none is needed to build it,
// nor to start it.
#include "sound.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { RING = 16000 * 60, BLOCK = 320 };
typedef struct { int format; uint32_t rate; uint8_t channels; } Spec;
typedef struct { uint32_t max, target, pre, min, fragment; } Attr;

static struct {
    void *(*make)(const char *, const char *, int, const char *, const char *, const Spec *, const void *, const Attr *, int *);
    int (*read)(void *, void *, size_t, int *);
    int (*write)(void *, const void *, size_t, int *);
    void (*free)(void *);
    int (*drain)(void *, int *);
    pthread_mutex_t lock;
    pthread_cond_t came;
    pthread_t thread, player;
    void *in;
    int16_t *ring;
    uint64_t from, to;
    bool closing, played;
} M = { .lock = PTHREAD_MUTEX_INITIALIZER, .came = PTHREAD_COND_INITIALIZER };

static bool ready(void) {
    if (M.make) return true;
    void *l = dlopen("libpulse-simple.so.0", RTLD_NOW);
    if (!l) return false;
    *(void **)&M.read = dlsym(l, "pa_simple_read");
    *(void **)&M.write = dlsym(l, "pa_simple_write");
    *(void **)&M.free = dlsym(l, "pa_simple_free");
    *(void **)&M.drain = dlsym(l, "pa_simple_drain");
    *(void **)&M.make = dlsym(l, "pa_simple_new");
    return M.make && M.drain && M.read && M.write && M.free;
}

// The loudspeakers, open since the first sound.
static struct { pthread_mutex_t one; void *to; } Out = { .one = PTHREAD_MUTEX_INITIALIZER };
static void rest(void) {
    int e;
    pthread_mutex_lock(&Out.one);
    if (Out.to) { M.drain(Out.to, &e); M.free(Out.to); Out.to = NULL; }
    pthread_mutex_unlock(&Out.one);
}

static void *pump(void *unused) {
    (void)unused;
    int16_t b[BLOCK];
    int e;
    while (!M.closing && M.read(M.in, b, sizeof b, &e) >= 0) {
        pthread_mutex_lock(&M.lock);
        for (int i = 0; i < BLOCK; i++) M.ring[M.to++ % RING] = b[i];
        if (M.to - M.from > RING) M.from = M.to - RING;
        pthread_cond_signal(&M.came);
        pthread_mutex_unlock(&M.lock);
    }
    return NULL;
}

int32_t dictation_sound_open(const uint8_t *name, uint64_t len) {
    if (M.in) return 0;
    if (!ready()) return 1;
    // 3: 16 bits, little-endian; 2: a recording.
    Spec s = { 3, 16000, 1 };
    Attr a = { UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, BLOCK * 2 };
    char source[256] = "";
    if (len && len < sizeof source) { memcpy(source, name, len); source[len] = 0; }
    int e = 0;
    M.in = M.make(NULL, "Bloodtype", 2, *source ? source : NULL, "Dictation", &s, NULL, &a, &e);
    if (!M.in && *source) M.in = M.make(NULL, "Bloodtype", 2, NULL, "Dictation", &s, NULL, &a, &e);
    if (!M.in) return e == 1 ? 2 : 1;
    if (!M.ring) M.ring = malloc(RING * 2);
    M.from = M.to = 0;
    M.closing = false;
    if (!M.ring || pthread_create(&M.thread, NULL, pump, NULL) != 0) { M.free(M.in); M.in = NULL; return 1; }
    return 0;
}

uint64_t dictation_sound_read(int16_t *to, uint64_t cap, uint64_t least, uint32_t ms) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_sec += ms / 1000;
    t.tv_nsec += (long)(ms % 1000) * 1000000;
    if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; }
    uint64_t n = 0;
    if (!M.ring) return 0;
    pthread_mutex_lock(&M.lock);
    while (M.to - M.from < least) if (pthread_cond_timedwait(&M.came, &M.lock, &t) != 0) break;
    while (n < cap && M.from < M.to) to[n++] = M.ring[M.from++ % RING];
    pthread_mutex_unlock(&M.lock);
    return n;
}

void dictation_sound_close(void) {
    if (!M.in) return;
    M.closing = true;
    pthread_join(M.thread, NULL);
    M.free(M.in);
    M.in = NULL;
    free(M.ring);
    M.ring = NULL;
    rest();
}

uint64_t dictation_sound_names(uint8_t *to, uint64_t cap) {
    uint64_t n = 0;
    char line[512];
    FILE *f = popen("pactl list short sources 2>/dev/null", "r");
    while (f && fgets(line, sizeof line, f)) {
        char *a = strchr(line, '\t'), *b = a ? strchr(a + 1, '\t') : NULL;
        // What the loudspeakers play is a source too.
        if (!b || strstr(line, ".monitor")) continue;
        uint64_t long_ = (uint64_t)(b - a - 1);
        if (n + long_ + 1 > cap) break;
        memcpy(to + n, a + 1, long_);
        n += long_;
        to[n++] = '\n';
    }
    if (f) pclose(f);
    return n;
}

typedef struct { uint64_t n, turn; int16_t s[]; } Clip;
static _Atomic uint64_t turns;
static void *play(void *arg) {
    Clip *c = arg;
    int e;
    Spec s = { 3, 44100, 1 };
    // Once it is out of sound it stops, and starts again with the next one: at 0 its clock would run on, past them.
    Attr a = { UINT32_MAX, 4096, 2, UINT32_MAX, UINT32_MAX };
    pthread_mutex_lock(&Out.one);
    if (!Out.to) Out.to = M.make(NULL, "Bloodtype", 1, NULL, "Keys", &s, NULL, &a, &e);
    // In small parts: a new sound does not wait for the end of a long one.
    for (uint64_t i = 0; Out.to && i < c->n && c->turn == turns; i += 1024) M.write(Out.to, c->s + i, (c->n - i < 1024 ? c->n - i : 1024) * 2, &e);
    pthread_mutex_unlock(&Out.one);
    free(c);
    return NULL;
}
void dictation_sound_play(const int16_t *from, uint64_t n) {
    if (n == 0 || n > 441000 || !ready()) return;
    Clip *c = malloc(sizeof *c + n * 2);
    pthread_t t;
    if (!c) return;
    c->n = n;
    c->turn = ++turns;
    memcpy(c->s, from, n * 2);
    if (pthread_create(&t, NULL, play, c) == 0) pthread_detach(t); else free(c);
}

// The volume of the loudspeakers, out of a hundred; -1 when it is not known.
static int volume(void) {
    char line[512];
    int v = -1;
    FILE *f = popen("LC_ALL=C pactl get-sink-volume @DEFAULT_SINK@ 2>/dev/null", "r");
    if (!f) return -1;
    if (fgets(line, sizeof line, f)) { char *p = strchr(line, '%'); while (p && p > line && p[-1] >= '0' && p[-1] <= '9') p--; if (p) v = atoi(p); }
    while (fgets(line, sizeof line, f)) {}
    pclose(f);
    return v;
}
static void set_volume(int v) {
    char c[96];
    snprintf(c, sizeof c, "pactl set-sink-volume @DEFAULT_SINK@ %d%% 2>/dev/null", v);
    if (system(c) != 0) return;
}
static struct { pthread_t t; bool going; int was, low; } H;
static void *lower(void *unused) {
    (void)unused;
    if (H.was > 0) return NULL;
    int v = volume();
    if (v < 4) return NULL;
    H.was = v;
    H.low = v * 3 / 10;
    set_volume(H.low);
    return NULL;
}
static void *raise_(void *unused) {
    (void)unused;
    if (H.was > 0 && volume() == H.low) set_volume(H.was);
    H.was = 0;
    return NULL;
}
void dictation_sound_hush(uint32_t what) {
    if (H.going) { pthread_join(H.t, NULL); H.going = false; }
    if (what == 2 || (what == 0 && H.was == 0)) return;
    H.going = pthread_create(&H.t, NULL, what ? lower : raise_, NULL) == 0;
}
