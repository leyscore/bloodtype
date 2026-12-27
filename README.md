<p align="center"><picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/logo-dark.svg">
  <img src="docs/logo-light.svg" alt="Bloodtype" width="420">
</picture></p>

Hold a key anywhere, speak, and the words are written in the app in front of you. Nothing leaves the computer.
For Mac, Windows and Linux, written in [Blood](https://github.com/anomalyco/blood).

- **One or two keys, of your choice**, held or pressed once.
- **Your language is recognised**, and only its pack is downloaded: 30 to 39 MB, plus 6 MB that every language needs.
- **The model leaves memory** after 90 seconds without a dictation.
- **Other models if you like**: Parakeet, Whisper, Canary, Cohere Transcribe. Those that Hex, Handy, MacWhisper, VoiceInk, Buzz or
  OpenWhispr already downloaded are found.
- **Files too**: `bloodtype transcribe talk.wav --json`

## How fast

From the end of the voice to the words, model read from disk each time, in the app itself. Mac mini M4 in normal use, median of 9.

| Model | 11.8 s of voice | 58.8 s of voice |
| --- | ---: | ---: |
| TinyASR, the default | 88 ms | 262 ms |
| Parakeet v3 | 206 ms | 565 ms |

## What it needs

| | |
| --- | --- |
| Mac | macOS 15 or later, an Apple processor |
| Windows | 10 or 11, 64 bits, a processor of 2013 or later (AVX2) |
| Linux | X11 (not Wayland yet), Vulkan, glibc 2.38 or later, AVX2 |

## Build it

- Linux: `tools/setup-linux.sh`, then `BLOOD_CPU=x86-64-v3 blood build dictation.app.main --release -o bloodtype`
- Windows, from Linux: `dictation/tools/build-windows.sh OUT`
- Mac: `dictation/tools/mac-app.sh OUT`

How it is made: [dictation/README.md](dictation/README.md).

## Licence

GNU General Public License, version 3 or later. `pkg/` comes from Blood, under MIT, and was changed in places. The models have
their own licences; what else comes from others is in [dictation/ears/THIRD-PARTY.md](dictation/ears/THIRD-PARTY.md).
