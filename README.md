<h1 align="center">
  <img src="docs/hero.webp" width="100%" alt="Bloodtype. Speak, and it's written. In every app, on your computer, offline.">
</h1>

<p align="center">
  <strong>Hold a key anywhere, speak, let go. The words are written in the app in front of you.</strong><br />
  A small dictation app for Mac, Windows and Linux, written in <a href="https://github.com/anomalyco/blood">Blood</a>. Your voice never leaves your computer.
</p>

<p align="center">
  <a href="LICENSE"><img alt="license: Apache 2.0" src="https://img.shields.io/badge/license-Apache%202.0-B5101A?style=flat-square&labelColor=121214"></a>
  <a href="https://github.com/anomalyco/blood"><img alt="written in: Blood" src="https://img.shields.io/badge/written%20in-Blood-B5101A?style=flat-square&labelColor=121214"></a>
  <a href="#what-it-needs"><img alt="runs on: Mac, Windows, Linux" src="https://img.shields.io/badge/runs%20on-Mac,%20Windows,%20Linux-B5101A?style=flat-square&labelColor=121214"></a>
  <a href="#how-it-works"><img alt="account: none" src="https://img.shields.io/badge/account-none-B5101A?style=flat-square&labelColor=121214"></a>
</p>

<p align="center">
  <a href="https://github.com/leyscore/bloodtype/releases/latest/download/bloodtype-mac-arm64.dmg"><img src="docs/get-mac.webp" width="32%" alt="Download for Mac"></a>
  <a href="https://github.com/leyscore/bloodtype/releases/latest/download/bloodtype-windows-x64.exe"><img src="docs/get-windows.webp" width="32%" alt="Download for Windows"></a>
  <a href="https://github.com/leyscore/bloodtype/releases/latest/download/bloodtype-linux-x64.tar.gz"><img src="docs/get-linux.webp" width="32%" alt="Download for Linux"></a>
</p>

<p align="center">
  <img src="docs/numbers.webp" width="100%" alt="4.4 MB, the whole app on a Mac. 100 ms for 12 s of voice with TinyASR, the default. 23 MB of memory at rest, 2 minutes after a dictation. 0 words sent away: no account, no server.">
</p>

<p align="center">
  <a href="https://bloodtype.kalka.design"><img src="docs/film.webp" width="100%" alt="The film of Bloodtype: a dictation on a Mac, its speed next to Hex and Handy, its size, its memory and its models."></a>
</p>

<a id="how-it-works"></a>

<br />

<h2 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/title-how-dark.webp">
    <img src="docs/title-how.webp" width="245" alt="How it works">
  </picture>
</h2>

<table>
  <tr>
    <td width="50%" valign="top"><img src="docs/keys.webp" alt="A keyboard drawn in 3D, with Option and Command chosen"><br /><strong>Choose your key</strong><br />One key, or two together. Held while you speak, or pressed once to start and once to stop.</td>
    <td width="50%" valign="top"><img src="docs/listen.webp" alt="Bloodtype listening, with English recognised"><br /><strong>Speak your language</strong><br />It is recognised by itself, out of 74, and only its pack is downloaded: 30 to 40 MB, once.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Clean text</strong><br />"Um", "uh" and words said twice are left out. Your own names are spelled your way. Each app can have its manner: all lowercase, no period at the end, or exactly what you said.</td>
    <td width="50%" valign="top"><strong>Out of the way</strong><br />It stays in the menu bar, or near the clock. The model leaves memory 90 seconds after your last dictation. Your dictations are kept on your computer, for as long as you choose.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Whisper</strong><br />Speak very low on a train or in an open office: the words come all the same.</td>
    <td width="50%" valign="top"><strong>Who speaks</strong><br />Turn it on for a meeting: as soon as a second person is heard, each line begins with who said it, up to eight people.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Learns your names</strong><br />Turn it on, correct a name after a dictation, and it is spelled your way from then on. What it learns stays on your computer.</td>
    <td width="50%" valign="top"><strong>As plain as you like</strong><br />A small drop says that the microphone listens. It can be turned off, and Reduce effects gives a quiet bubble without the blood.</td>
  </tr>
</table>

<a id="how-fast"></a>

<br />

<h2 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/title-fast-dark.webp">
    <img src="docs/title-fast.webp" width="184" alt="How fast">
  </picture>
</h2>

<p align="center">
  <img src="docs/speed.webp" width="100%" alt="12 s of voice: Bloodtype 100 ms with TinyASR and 222 ms with Parakeet v3, Hex 4 beta 213 ms, Hex 3.9.1 471 ms, Handy 493 ms. 59 s of voice: Bloodtype 270 and 559 ms, Hex 4 beta 679 ms, Hex 3.9.1 1,223 ms, Handy 1,333 ms.">
</p>

With the same Parakeet file, Bloodtype and the Hex 4 beta take about the same time on a short dictation, and Bloodtype takes 18% less on a long one. TinyASR is faster still, but it makes more mistakes than Parakeet.

<details>
<summary><strong>How it was measured</strong></summary>

A French voice, the model read from disk each time, median of nine, on 27 December 2026. Handy's time includes starting its app.
Bloodtype was timed just before 0.1.0. Hex 4 is 4.0.0-beta.5, Handy is 0.10.3.

| | Bloodtype 0.1.0 | Hex 4.0.0-beta.5 | Handy 0.10.3 | Hex 3.9.1 |
| --- | ---: | ---: | ---: | ---: |
| App on disk, without a model | **5.6 MB** | 23.1 MB | 33.7 MB | 120.2 MB |
| Download, zipped | **3.2 MB** | 13.1 MB | 15.4 MB | |

Memory of Bloodtype 0.2.0 on the same Mac, all its processes, on 30 December 2026: 14 MB before the first dictation, about
120 MB while speaking, up to 205 MB just after, 23 MB two minutes after.

</details>

<a id="choose-the-model"></a>

<br />

<h2 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/title-models-dark.webp">
    <img src="docs/title-models.webp" width="315" alt="Choose the model">
  </picture>
</h2>

<p align="center">
  <img src="docs/models.webp" width="88%" alt="The Model screen: TinyASR in use, Parakeet v3 and Whisper large v3 turbo found in Hex, others to download">
</p>

**You may already have one.** Models that Hex, Handy, MacWhisper, VoiceInk, Buzz or OpenWhispr downloaded are found and used where
they are. Keep a copy before you remove the other app, or download another here.

| Model | By | File | Languages | French | Spanish | English |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| **TinyASR**, the default | Telegram | 30 to 40 MB | 74 | 8.4 | 4.4 | 8.6 |
| Parakeet v3 | NVIDIA | 485 MB | 25 | 5.3 | 3.2 | 5.0 |
| Parakeet v2 | NVIDIA | 475 MB | English | – | – | 5.1 |
| Parakeet Ultra | Moondream | 486 MB | 25 | 5.3 | 2.5 | 4.5 |
| Whisper base | OpenAI | 59 MB | 99 | 31.5 | 10.6 | 10.1 |
| Whisper small | OpenAI | 172 MB | 99 | 14.9 | 5.8 | 6.9 |
| Whisper medium | OpenAI | 504 MB | 99 | – | – | – |
| Whisper large v3 turbo | OpenAI | 536 MB | 100 | 6.6 | 3.7 | 5.3 |
| Canary 1B v2 | NVIDIA | 735 MB | 25 | 4.9 | 3.5 | 5.1 |
| Cohere Transcribe 2 Nano | Cohere | 335 MB | 14 | 4.5 | 2.7 | 4.5 |

The last three columns are wrong words in 100, over 138 recorded voices: lower is better, – was not measured.

The engine that runs them is written in Blood too. It is in [dictation/ears](dictation/ears). To use it in your own app: [blood-stt](https://github.com/forktheseguys/blood-stt).

<a id="in-the-terminal"></a>

<br />

<h2 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/title-cmd-dark.webp">
    <img src="docs/title-cmd.webp" width="260" alt="In the terminal">
  </picture>
</h2>

The same app writes down your recordings:

```sh
bloodtype transcribe talk.wav
bloodtype transcribe talk.wav --language fr --model parakeet-v3 --download --json
bloodtype transcribe meeting.wav --speakers
bloodtype history croissant
```

<a id="what-it-needs"></a>

<br />

<h2 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/title-needs-dark.webp">
    <img src="docs/title-needs.webp" width="254" alt="What it needs">
  </picture>
</h2>

| | | |
| --- | --- | --- |
| **Mac** | macOS 15 or later, an Apple processor | Checked by Apple. macOS asks for Accessibility, to hear the key and write, and for the microphone. |
| **Windows** | 10 or 11, 64 bits, a processor of 2013 or later (AVX2) | Not signed yet: Windows may warn. Choose "More info", then "Run anyway". |
| **Linux** | X11 (not Wayland yet), Vulkan, glibc 2.38 or later, AVX2 | |

Zip files and SHA-256 sums are in the [releases](https://github.com/leyscore/bloodtype/releases/latest).

<a id="build-it"></a>

<br />

<h2 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/title-build-dark.webp">
    <img src="docs/title-build.webp" width="151" alt="Build it">
  </picture>
</h2>

With [Blood](https://github.com/anomalyco/blood) 0.0.23:

```sh
# Linux
tools/setup-linux.sh
BLOOD_CPU=x86-64-v3 blood build dictation.app.main --release -o bloodtype
# Smaller, with Clang 19 and lld
dictation/tools/build-linux.sh bloodtype

# Windows, from Linux
dictation/tools/build-windows.sh OUT

# Mac
dictation/tools/mac-app.sh OUT
```

How it is made: [dictation/README.md](dictation/README.md).

<br />

## Licence

Apache License 2.0: see [LICENSE](LICENSE) and [NOTICE](NOTICE). The downloads up to 0.1.2 were made under the GPL, version 3 or later. `pkg/` comes from Blood, under MIT, and was changed in places. The models have
their own licences; what else comes from others is in [dictation/ears/THIRD-PARTY.md](dictation/ears/THIRD-PARTY.md). The voice in
the pictures is from [FLEURS](https://huggingface.co/datasets/google/fleurs), by Google, CC BY 4.0. Bloodtype is not made by the
authors of these models, and they do not endorse it.
