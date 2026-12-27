# What comes from others

pipe-ears is under the GNU General Public License, version 3 or later (`LICENSE`).

## tinyasr

This program is a rewrite in Blood of parts of [tinyasr](https://github.com/dkaraush/tinyasr) 0.1.0, by dkaraush, under
the GNU General Public License, version 3 or later: the recognizer, the live session, the voice detector and the
language detector. It was written with tinyasr's Rust source at hand, follows its methods and constants, and was checked
against its results step by step. It is a derived work, under the same licence.

| Here | In tinyasr |
| --- | --- |
| `ears/linear.blood`, `ears/num.blood`, `ears/par.blood` | `kernels.rs`, `par.rs` |
| `ears/tensors.blood`, `ears/onnx.blood`, `ears/fbank.blood`, `ears/vad.blood` | the readers of the model files, the sound features and the voice detector |
| `ears/zip.blood`, `ears/model.blood` | `model.rs` |
| `ears/zap.blood` | `zapformer.rs` |
| `ears/session.blood`, `ears/text.blood`, `ears/langs.blood` | the live session and its text |
| `ears/lid.blood` | the language detector |

`ears/voice.blood`, `ears/main.blood`, `bench/`, `examples/` and `tests/` come from the Rust version of pipe-ears.

What was left out: the pass over whole files, the capitals and commas put back by a second model, the C, Android and
web interfaces, the language detector's exact mode, and choosing the code by the processor when the program starts.

## Blood

A built program holds parts of Blood's standard library, some of it taken from others: see the `THIRD-PARTY-NOTICES.md`
that comes with Blood.

```
MIT License

Copyright (c) 2026 Anomaly

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## The files of the models

They are **not** in this repository, nor in the program. They are read from where the person put them.

| What | From | Licence |
| --- | --- | --- |
| The recognizers (`*.tzf.gz`) and the language detector (`tinylid.bin.gz`) | [TelegramMessenger/TinyASR](https://huggingface.co/TelegramMessenger/TinyASR) | GPL-3.0-or-later |
| The voice detector (`silero_vad.onnx.gz`) | [Silero VAD](https://github.com/snakers4/silero-vad), Silero Team, in the same place | MIT |
| TranscribePsy2 0.6B and 250M | [QVAC](https://huggingface.co/qvac) | Apache-2.0 |
| Parakeet TDT 0.6B v2 and v3, Canary 1B v2 | NVIDIA, GGUF files by [handy-computer](https://huggingface.co/handy-computer) | CC BY 4.0 |
| Parakeet Ultra | Moondream, GGUF file by handy-computer | CC BY 4.0 |
| Cohere Transcribe 2 Nano | Cohere, GGUF file by handy-computer | Apache-2.0 |
| Whisper | OpenAI, GGUF files by handy-computer | MIT for large-v3-turbo, Apache-2.0 for the others, as their pages say |

Their authors say that the recognizers learned mostly from [YODAS v3](https://huggingface.co/datasets/espnet/yodas3) (CC BY 3.0),
and that the language detector holds the encoder of Whisper tiny (OpenAI). They ask those who ship an app with their
library or models to publish the source code of that app. Read their page before you do.

pipe-ears is not made by Telegram, nor approved by it.
