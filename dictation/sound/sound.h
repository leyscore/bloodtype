// The microphone, and short sounds. Used by `sound.blood`; one file for each system.
#pragma once
#include <stdint.h>

// Opens the microphone called `name`, or the system's own when it is empty: 16,000 samples a second, one channel, of 16
// bits. 0: it hears; 1: there is none; 2: the system does not allow it; 3: the
// system asked, and the person said yes: it opens the next time.
int32_t dictation_sound_open(const uint8_t *name, uint64_t len);
// What was heard since the last time, waiting `ms` at most for `least` samples. Answers how many.
uint64_t dictation_sound_read(int16_t *to, uint64_t cap, uint64_t least, uint32_t ms);
// Lets go of the loudspeakers too, once what was played is over: the app stays open all day.
void dictation_sound_close(void);
// The names of the microphones, one a line. Answers their length.
uint64_t dictation_sound_names(uint8_t *to, uint64_t cap);
// Plays samples of 16 bits, 44,100 a second, one channel, without waiting. One at a time: a new one cuts the last.
void dictation_sound_play(const int16_t *from, uint64_t n);
// What the computer plays: 1 lowers it, 0 gives it back as it was, unless the person changed it meanwhile. Neither
// waits; 2 waits until it is done, before the program ends.
void dictation_sound_hush(uint32_t what);
