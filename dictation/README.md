# Bloodtype

Hold one or two keys anywhere, speak, and the words are written in the app in front. No voice and no word leaves the
computer. Once a day it asks GitHub for the number of the last version, which a setting turns off (`app/renew.blood`). The
language is recognised, and only its pack is fetched (30 to 39 MB, plus 6 MB that every language needs). Another model can
be chosen instead of TinyASR: Parakeet, Whisper, Canary (`app/model_data.blood`, made by `tools/models.py`). Those that Hex,
Handy, MacWhisper, VoiceInk, Buzz or OpenWhispr have already fetched are used where they are, or kept (`app/others.blood`).

Without arguments it stays by the clock, with its keys, its icon and its bubble, and opens its window as a second process.
A new version is fetched by itself, checked against `SHA256SUMS` and, on a Mac, against who signed it, and takes the place of
the old one when the app opens or when asked. So a release keeps its file names and its tag `vX.Y.Z`.
It was seen working on Linux, on Windows 11 and on a Mac M4, whose app is made by `tools/mac-app.sh OUT_DIR`.
It is also a command:

    bloodtype transcribe FILE... [--language fr] [--model parakeet-v3] [--speakers] [--download] [--json]
    bloodtype history [WORDS]
    bloodtype learn < MESSAGE

Names that are put right after a dictation are learned (`app/learn.blood`), and kept in `learned.json` with nothing around them.
Grammar and numbers teach nothing, and an ordinary word only counts the second time. What changed is seen in three places:

- "Fix a word", under each dictation in the window.
- The field where the words were just written, on a Mac and on Windows, once "Learn from my corrections" is on; it is off at
  first. For two minutes, or until another app is in front, only the place of these words is read again, and 64 letters more
  at most. A field that hides a password is never read, nor one whose letters before the cursor are not those just written.
  Chrome and the browsers made from it show their text only to an app that says it reads for somebody (`AXEnhancedUserInterface`,
  on a Mac): Bloodtype says so for that time only, and takes it back.
- The messages sent to a coding agent, whose terminal says little of what it holds. `bloodtype learn` reads one on its input,
  compares it with the dictations of the last 15 minutes, and writes nothing. For Claude Code, in `~/.claude/settings.json`,
  with the whole path of the program:

      { "hooks": { "UserPromptSubmit": [{ "hooks": [{ "type": "command", "command": "bloodtype learn" }] }] } }

What is where:

In dictation, Settings > "Say who speaks" does the same live: alone, nothing changes; as soon as a second person is heard, each
line begins with who speaks. `ears.live` follows the people, `app/engine.blood` gives them the words.

- `ears`: the engine that hears. It and the whole app are under the Apache License 2.0.
- `reach`: the system's side in C: keys, icon, bubble, typing in the app in front.
- `sound`: the microphone, what is played, and the music lowered meanwhile. The recordings are in `app/sound_data.blood`,
  made by `tools/sounds.py`; credits in `app/sounds.NOTICE`. The drop that says the microphone listens is computed (`drop` in
  `app/sounds.blood`), and has its own setting; the microphone hears it too, so it stays under 1,000 Hz.
- `art`: the liquid, drawn on the processor; `art/look` draws it to files.
- `app/bubble.blood`: the bubble, and the drop it becomes when the keys are let go. The page of Bloodtype draws the same: they change together. The
  drop flies to the cursor of the app; one that does not tell where that is, and every app under Linux, is aimed at where the mouse is.
- `logo`: the logo and the icons; `tools/logo.js` puts them in `app/logo_data.blood`.
- `app`: the app. `whole.blood` hears a file, `hearing.blood` a live voice through `engine.blood`, a process that holds the models and leaves, `output.blood` turns what was heard into what is
  written.

    BLOOD_CPU=x86-64-v3 blood build dictation.app.main --release -o bloodtype
    blood test dictation.app

What people download is smaller than that: `tools/lean.py` has all but the hearing and the bubble compiled for size, for
Linux (`tools/build-linux.sh`), Windows and the Mac's kit; `tools/build-wgpu.sh` makes Linux's graphics library with only what is
used. `measure` is for trials of speed: the language guesser, a live dictation, the bubble.

For trials, `BLOODTYPE_HOME` puts the app's folder elsewhere, and `BLOODTYPE_MICROPHONE=voice.wav` is heard, at the speed it
was said, each time the keys are held. Under Linux, the file `BLOODTYPE_FIELD` stands for the field that is read again.
