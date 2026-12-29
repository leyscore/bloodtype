# Bloodtype

Hold one or two keys anywhere, speak, and the words are written in the app in front. Nothing leaves the computer. The
language is recognised, and only its pack is fetched (30 to 39 MB, plus 6 MB that every language needs). Another model can
be chosen instead of TinyASR: Parakeet, Whisper, Canary (`app/model_data.blood`, made by `tools/models.py`). Those that Hex,
Handy, MacWhisper, VoiceInk, Buzz or OpenWhispr have already fetched are used where they are, or kept (`app/others.blood`).

Without arguments it stays by the clock, with its keys, its icon and its bubble, and opens its window as a second process.
It was seen working on Linux, on Windows 11 and on a Mac M4, whose app is made by `tools/mac-app.sh OUT_DIR`.
It is also a command:

    bloodtype transcribe FILE... [--language fr] [--model parakeet-v3] [--download] [--json]
    bloodtype history [WORDS]

- `ears`: the engine that hears. It and the whole app are under the Apache License 2.0.
- `reach`: the system's side in C: keys, icon, bubble, typing in the app in front.
- `sound`: the microphone, what is played, and the music lowered meanwhile. The recordings are in `app/sound_data.blood`,
  made by `tools/sounds.py`; credits in `app/sounds.NOTICE`.
- `art`: the liquid, drawn on the processor; `art/look` draws it to files.
- `app/bubble.blood`: the bubble, and the drop it becomes when the keys are let go. The page of Bloodtype draws the same: they change together. The
  drop flies to the cursor of the app; one that does not tell where that is, and every app under Linux, is aimed at where the mouse is.
- `logo`: the logo and the icons; `tools/logo.js` puts them in `app/logo_data.blood`.
- `app`: the app. `whole.blood` hears a file, `hearing.blood` a live voice, `output.blood` turns what was heard into what is
  written.

    BLOOD_CPU=x86-64-v3 blood build dictation.app.main --release -o bloodtype
    blood test dictation.app

For trials, `BLOODTYPE_HOME` puts the app's folder elsewhere, and `BLOODTYPE_MICROPHONE=voice.wav` is heard, at the speed it
was said, each time the keys are held.
