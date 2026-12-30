// macOS: Audio Queues, that convert to 16,000 samples by themselves, and the volume of the loudspeakers.
#include "sound.h"
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudio/CoreAudio.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

enum { RING = 16000 * 60, BLOCK = 320, BLOCKS = 16 };

static struct {
    pthread_mutex_t lock;
    pthread_cond_t came;
    AudioQueueRef in, out;
    int16_t *ring;
    uint64_t from, to;
} M = { .lock = PTHREAD_MUTEX_INITIALIZER, .came = PTHREAD_COND_INITIALIZER };

static AudioStreamBasicDescription form(double rate) {
    return (AudioStreamBasicDescription){ .mSampleRate = rate, .mFormatID = kAudioFormatLinearPCM, .mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked, .mBytesPerPacket = 2, .mFramesPerPacket = 1, .mBytesPerFrame = 2, .mChannelsPerFrame = 1, .mBitsPerChannel = 16 };
}

static void on_sound(void *unused, AudioQueueRef q, AudioQueueBufferRef b, const AudioTimeStamp *at, UInt32 packets, const AudioStreamPacketDescription *d) {
    (void)unused; (void)at; (void)packets; (void)d;
    const int16_t *s = b->mAudioData;
    pthread_mutex_lock(&M.lock);
    if (M.ring) {
        for (UInt32 i = 0; i < b->mAudioDataByteSize / 2; i++) M.ring[M.to++ % RING] = s[i];
        if (M.to - M.from > RING) M.from = M.to - RING;
    }
    pthread_cond_signal(&M.came);
    pthread_mutex_unlock(&M.lock);
    AudioQueueEnqueueBuffer(q, b, 0, NULL);
}

static AudioObjectPropertyAddress of(AudioObjectPropertySelector what, AudioObjectPropertyScope where) { return (AudioObjectPropertyAddress){ what, where, kAudioObjectPropertyElementMain }; }
static CFStringRef word_of(AudioObjectID d, AudioObjectPropertySelector what) {
    AudioObjectPropertyAddress a = of(what, kAudioObjectPropertyScopeGlobal);
    CFStringRef s = NULL;
    UInt32 n = sizeof s;
    return AudioObjectGetPropertyData(d, &a, 0, NULL, &n, &s) == noErr ? s : NULL;
}
// Calls `each` with every microphone, until it answers true.
static void microphones(bool (^each)(AudioObjectID d, NSString *name)) {
    AudioObjectPropertyAddress a = of(kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal), hears = of(kAudioDevicePropertyStreams, kAudioObjectPropertyScopeInput);
    AudioObjectID all[128];
    UInt32 n = sizeof all;
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, NULL, &n, all) != noErr) return;
    for (UInt32 i = 0; i < n / sizeof *all; i++) {
        UInt32 streams = 0;
        if (AudioObjectGetPropertyDataSize(all[i], &hears, 0, NULL, &streams) != noErr || !streams) continue;
        NSString *name = CFBridgingRelease(word_of(all[i], kAudioObjectPropertyName));
        if (name.length && each(all[i], name)) return;
    }
}

// As `dictation_sound_open` answers. The first time, waits for what the person says: nobody speaks to a question on the screen,
// so what comes next would be the end of a sentence at best.
static int32_t allowed(void) {
    AVAuthorizationStatus s = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
    if (s != AVAuthorizationStatusNotDetermined) return s == AVAuthorizationStatusAuthorized ? 0 : 2;
    dispatch_semaphore_t said = dispatch_semaphore_create(0);
    __block bool yes = false;
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL ok) { yes = ok; dispatch_semaphore_signal(said); }];
    dispatch_semaphore_wait(said, DISPATCH_TIME_FOREVER);
    return yes ? 3 : 2;
}

int32_t dictation_sound_open(const uint8_t *name, uint64_t len) {
    if (M.in) return 0;
    @autoreleasepool {
        int32_t why = allowed();
        if (why) return why;
        AudioObjectPropertyAddress a = of(kAudioHardwarePropertyDefaultInputDevice, kAudioObjectPropertyScopeGlobal);
        AudioObjectID any = kAudioObjectUnknown;
        UInt32 n = sizeof any;
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, NULL, &n, &any) != noErr || any == kAudioObjectUnknown) return 1;
        AudioStreamBasicDescription f = form(16000);
        if (AudioQueueNewInput(&f, on_sound, NULL, NULL, NULL, 0, &M.in) != noErr) { M.in = NULL; return 1; }
        NSString *want = len ? [[NSString alloc] initWithBytes:name length:len encoding:NSUTF8StringEncoding] : nil;
        if (want) microphones(^bool(AudioObjectID d, NSString *is) {
            if (![is isEqualToString:want]) return false;
            CFStringRef id_ = word_of(d, kAudioDevicePropertyDeviceUID);
            if (id_) { AudioQueueSetProperty(M.in, kAudioQueueProperty_CurrentDevice, &id_, sizeof id_); CFRelease(id_); }
            return true;
        });
        pthread_mutex_lock(&M.lock);
        if (!M.ring) M.ring = malloc(RING * 2);
        M.from = M.to = 0;
        bool good = M.ring != NULL;
        pthread_mutex_unlock(&M.lock);
        for (int i = 0; i < BLOCKS && good; i++) {
            AudioQueueBufferRef b;
            good = AudioQueueAllocateBuffer(M.in, BLOCK * 2, &b) == noErr && AudioQueueEnqueueBuffer(M.in, b, 0, NULL) == noErr;
        }
        if (good && AudioQueueStart(M.in, NULL) == noErr) return 0;
        dictation_sound_close();
        return 1;
    }
}

uint64_t dictation_sound_read(int16_t *to, uint64_t cap, uint64_t least, uint32_t ms) {
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000 };
    uint64_t n = 0, until = clock_gettime_nsec_np(CLOCK_UPTIME_RAW) + (uint64_t)ms * 1000000;
    pthread_mutex_lock(&M.lock);
    while (M.ring && M.to - M.from < least) {
        uint64_t now = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        if (now >= until) break;
        t.tv_sec = (time_t)((until - now) / 1000000000);
        t.tv_nsec = (long)((until - now) % 1000000000);
        pthread_cond_timedwait_relative_np(&M.came, &M.lock, &t);
    }
    while (M.ring && n < cap && M.from < M.to) to[n++] = M.ring[M.from++ % RING];
    pthread_mutex_unlock(&M.lock);
    return n;
}

void dictation_sound_close(void) {
    if (!M.in) return;
    AudioQueueStop(M.in, true);
    AudioQueueDispose(M.in, true);
    M.in = NULL;
    pthread_mutex_lock(&M.lock);
    free(M.ring);
    M.ring = NULL;
    M.from = M.to = 0;
    pthread_mutex_unlock(&M.lock);
}

uint64_t dictation_sound_names(uint8_t *to, uint64_t cap) {
    __block uint64_t n = 0;
    @autoreleasepool {
        microphones(^bool(AudioObjectID d, NSString *name) {
            (void)d;
            NSData *b = [name dataUsingEncoding:NSUTF8StringEncoding];
            if (n + b.length + 1 > cap) return true;
            memcpy(to + n, b.bytes, b.length);
            n += b.length;
            to[n++] = '\n';
            return false;
        });
    }
    return n;
}

static void played(void *unused, AudioQueueRef q, AudioQueueBufferRef b) { (void)unused; AudioQueueFreeBuffer(q, b); }
void dictation_sound_play(const int16_t *from, uint64_t n) {
    if (n == 0 || n > 441000) return;
    AudioStreamBasicDescription f = form(44100);
    if (!M.out && AudioQueueNewOutput(&f, played, NULL, NULL, NULL, 0, &M.out) != noErr) { M.out = NULL; return; }
    AudioQueueBufferRef b;
    AudioQueueStop(M.out, true);
    if (AudioQueueAllocateBuffer(M.out, (UInt32)(n * 2), &b) != noErr) return;
    memcpy(b->mAudioData, from, n * 2);
    b->mAudioDataByteSize = (UInt32)(n * 2);
    // Stops once it is played: a queue that goes on keeps the loudspeakers, and the Mac, awake.
    if (AudioQueueEnqueueBuffer(M.out, b, 0, NULL) == noErr && AudioQueueStart(M.out, NULL) == noErr) { AudioQueueFlush(M.out); AudioQueueStop(M.out, false); }
}

static struct { pthread_t t; bool going; Float32 was, low; } H;
static void *turn(void *down) {
    AudioObjectPropertyAddress a = of(kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal), v = of(kAudioHardwareServiceDeviceProperty_VirtualMainVolume, kAudioObjectPropertyScopeOutput);
    AudioObjectID d = kAudioObjectUnknown;
    UInt32 n = sizeof d, m = sizeof(Float32);
    Float32 now = 0, to = 0;
    // Some loudspeakers have no volume: a screen, a mixing desk.
    bool known = AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, NULL, &n, &d) == noErr && AudioObjectGetPropertyData(d, &v, 0, NULL, &m, &now) == noErr;
    if (known && down && H.was == 0 && now > 0.03f) to = now * 0.3f;
    else if (known && !down && H.was > 0 && fabsf(now - H.low) < 0.02f) to = H.was;
    if (to > 0) {
        // In an eighth of a second, so that nothing jumps.
        for (int i = 1; i <= 8; i++) { Float32 x = now + (to - now) * (Float32)i / 8; AudioObjectSetPropertyData(d, &v, 0, NULL, sizeof x, &x); if (i < 8) usleep(15000); }
        // As the device rounded it.
        if (down && AudioObjectGetPropertyData(d, &v, 0, NULL, &m, &H.low) == noErr) H.was = now;
    }
    if (!down) H.was = 0;
    return NULL;
}
void dictation_sound_hush(uint32_t what) {
    if (H.going) { pthread_join(H.t, NULL); H.going = false; }
    if (what == 2 || (what == 0 && H.was == 0)) return;
    H.going = pthread_create(&H.t, NULL, turn, what ? (void *)1 : NULL) == 0;
}
