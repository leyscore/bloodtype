#!/usr/bin/env python3
"""models.py LIST.json : writes app/model_data.blood from the engine's list of the models it runs, with their files and what was measured."""
import json, pathlib, sys

# What a person needs to know to choose, in French and in English.
ABOUT = {
    "parakeet-v3": ("Le plus connu, bien plus juste.", "The best known, and far more accurate."),
    "parakeet-v2": ("Seulement pour l'anglais.", "English only."),
    "parakeet-ultra": ("Très juste, dans 25 langues.", "Very accurate, in 25 languages."),
    "canary-1b-v2": ("Très juste, mais lourd.", "Accurate, but heavy."),
    "whisper-base": ("Tout petit, mais il se trompe souvent.", "Very small, but often wrong."),
    "whisper-small": ("Beaucoup de langues, mais lent.", "Many languages, but slow."),
    "whisper-medium": ("Beaucoup de langues, mais il est très lent.", "Many languages, but very slow."),
    "whisper-large-v3-turbo": ("Beaucoup de langues, pour un ordinateur puissant.", "Many languages, for a powerful computer."),
    "cohere-transcribe-2-nano": ("Le plus juste, dans 14 langues, sans le russe.", "The most accurate, in 14 languages, without Russian."),
}
# Megabytes held just after a dictation of 7 s, on Linux, more than the engine's list says once loaded.
HOLDS = {"parakeet-v3": 585, "parakeet-v2": 585, "parakeet-ultra": 585, "canary-1b-v2": 850, "whisper-base": 135, "whisper-small": 275}
# Counted on a part of the voices only: not told until it is counted again.
UNSURE = {"whisper-medium"}
lines = []
for m in json.load(open(sys.argv[1])):
    if not m.get("well_known", True): continue
    where, file = m["url"].rsplit("/", 1)
    wrong = {} if m["id"] in UNSURE else m["wrong_words_percent"]
    fr, en = ABOUT.get(m["id"], ("", ""))
    cells = [m["id"], m["name"], m["author"], m["license"], where + "/", file, m["bytes"], m["sha256"], " ".join(m["languages"]), m["language_setting"],
             " ".join(str(wrong.get(k) or 0) for k in ("fr", "es", "en")), HOLDS.get(m["id"]) or m.get("memory_loaded_mb") or 0, m.get("ms_for_11_8_s") or 0, fr, en]
    assert not any("|" in str(c) or '"' in str(c) or "$" in str(c) for c in cells), m["id"]
    lines.append(" | ".join(map(str, cells)))
out = pathlib.Path(__file__).parent.parent / "app/model_data.blood"
out.write_text('''/// The models that can be chosen, written by `tools/models.py`: name for commands, name, maker, licence, where from, file, bytes,
/// SHA-256, languages, whether it tells the language ("tells") or must be told ("must"), words wrong in 100 in French, Spanish
/// and English (138 recorded voices, 0: not measured), megabytes of memory, milliseconds for 11.8 s of voice on a server with
/// four threads, and what is said of it in French and English.
namespace dictation.app

const MODELS: str = "''' + "\\n".join(lines) + '"\n', encoding="utf8")
