#!/usr/bin/env python3
"""Cuts the real recordings the app plays into app/sound_data.blood. Needs numpy and ffmpeg; the recordings are fetched into
the folder given as argument (see app/sounds.NOTICE for where they come from and their licences)."""
import base64, gzip, json, os, re, subprocess, sys, tarfile, urllib.request
import numpy as np

RATE = 44100
FSD = "https://huggingface.co/datasets/Fhrozen/FSD50k/resolve/main/clips/dev/%d.wav"
KEYS = "https://registry.npmjs.org/clackety/-/clackety-%s.tgz"

def get(url, to):
    if not os.path.exists(to):
        with urllib.request.urlopen(url) as r: data = r.read()
        with open(to, "wb") as f: f.write(data)
    return to

def load(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-"], stdout=subprocess.PIPE, check=True).stdout
    return np.frombuffer(raw, "<f4").astype(np.float64)

def keys(dir):
    meta = json.load(urllib.request.urlopen("https://registry.npmjs.org/clackety/latest"))
    pack = get(KEYS % meta["version"], f"{dir}/clackety.tgz")
    with tarfile.open(pack) as t: text = t.extractfile("package/dist/generated/novelkeys-cream.js").read().decode()
    d = json.loads(re.search(r"const pack = (\{.*\});", text, re.S).group(1))
    with open(f"{dir}/cream.mp3", "wb") as f: f.write(base64.b64decode(d["data"].split(",")[-1]))
    x = load(f"{dir}/cream.mp3")
    k = d["keys"]
    out = []
    # Five ways down and one up for most keys, then one pair for the wide ones and one for the space bar.
    for start, n in k["default"]["down"] + k["default"]["up"] + k["Enter"]["down"] + k["Enter"]["up"] + k["Space"]["down"] + k["Space"]["up"]:
        c = x[start:start + n].copy()
        c[-300:] *= np.linspace(1, 0, 300)
        out.append(c)
    return out

def slower(x, k):
    """Thicker: the same sound, slower and lower."""
    return np.interp(np.arange(0, len(x) - 1, k), np.arange(len(x)), x)

def low(x, hz, order=2):
    a = np.exp(-2 * np.pi * hz / RATE)
    for _ in range(order):
        n = 1 << int(np.ceil(np.log2(len(x) * 2)))
        h = (1 - a) * a ** np.arange(min(8192, len(x)))
        x = np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(h, n), n)[:len(x)]
    return x

def shaped(x, points):
    t, v = zip(*points)
    return x * np.interp(np.arange(len(x)) / RATE, t, v)

def high(x, hz): return x - low(x, hz, 1)

def cues(dir, cream):
    """The opening in four parts, each started by what is seen, so that they never drift from the picture."""
    clip = lambda n: load(get(FSD % n, f"{dir}/{n}.wav"))
    trim = lambda x: x[np.argmax(np.abs(x) > 0.08 * np.abs(x).max()):]
    r = np.random.default_rng(7)
    n = int(0.32 * RATE)
    room = low(r.standard_normal(n), 3200) * np.exp(-np.arange(n) / RATE / 0.075)
    room /= np.sqrt((room ** 2).sum())
    def mix(long_, loud, *parts):
        track = np.zeros(int(long_ * RATE))
        for at, x, v in parts:
            i = int(at * RATE)
            x = x[:len(track) - i]
            track[i:i + len(x)] += x / np.abs(x).max() * v
        # A small room around it, so that it does not sound glued on; no rumble that small loudspeakers cannot give.
        m = 1 << int(np.ceil(np.log2(len(track) + n)))
        track = high(track + 0.16 * np.fft.irfft(np.fft.rfft(track, m) * np.fft.rfft(room, m), m)[:len(track)], 55)
        track = np.tanh(track * 1.3)
        track[-1500:] *= np.linspace(1, 0, 1500)
        return track / np.abs(track).max() * loud
    paddle, drain, pour = clip(316579), clip(137028), clip(162894)
    top = int(np.argmax(np.convolve(pour ** 2, np.ones(RATE), "valid")))
    surge = slower(pour[max(0, top - RATE // 2):top + 2 * RATE], 0.62)
    drops = slower(trim(clip(411034)), 0.82)[int(0.16 * RATE):]
    return [
        # It gathers and stretches, lets go, falls.
        mix(0.95, 0.26,
            (0.00, shaped(low(slower(clip(315931), 0.72), 1500), [(0, 0), (0.25, 1), (0.6, 0.9), (0.72, 0)]), 1.0),
            (0.66, slower(trim(clip(148972)), 0.7)[:int(0.16 * RATE)] * np.linspace(1, 0, int(0.16 * RATE)), 0.7)),
        # It lands: a body, a wet slap, then what flew falls back in drops.
        mix(1.24, 0.80,
            (0.000, slower(trim(clip(361030)), 0.80), 0.80),
            (0.005, low(slower(trim(clip(360942)), 0.86), 5200), 0.55),
            (0.170, shaped(drops, [(0, 0), (0.05, 1), (0.8, 0.5), (1.05, 0)]), 0.20)),
        # A key goes down and up, and the red fills everything.
        mix(2.08, 0.66,
            (0.00, cream[8], 0.85), (0.29, cream[9], 0.45),
            (0.10, shaped(low(surge, 2600), [(0, 0), (0.22, 1), (0.7, 0.6), (1.5, 0.22), (1.95, 0)]), 0.75),
            (0.13, shaped(low(slower(paddle, 0.55), 1500), [(0, 0), (0.12, 1), (0.6, 0.45), (1.2, 0)]), 0.65)),
        # We dive through it, and it runs away downwards.
        mix(1.75, 0.62,
            (0.00, cream[8], 0.85),
            (0.08, shaped(low(slower(paddle[int(0.5 * RATE):], 0.62), 2200), [(0, 0), (0.24, 1), (0.8, 0.5), (1.5, 0)]), 0.65),
            (0.40, shaped(low(slower(drain, 0.78), 3000), [(0, 0.2), (0.3, 1), (0.9, 0.8), (1.2, 0)]), 0.75)),
    ]

STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
MOVES = [-1, -1, -1, -1, 2, 4, 6, 8]

def packed(x):
    """Four bits a sample, IMA ADPCM from silence."""
    at, i, out = 0, 0, []
    for s in np.clip(x * 32767, -32767, 32767).astype(int):
        step, d = STEPS[i], int(s) - at
        n = 8 if d < 0 else 0
        d, move = abs(d), step >> 3
        for bit, part in ((4, step), (2, step >> 1), (1, step >> 2)):
            if d >= part: n |= bit; d -= part; move += part
        at = max(-32768, min(32767, at - move if n & 8 else at + move))
        i = max(0, min(88, i + MOVES[n & 7]))
        out.append(n)
    if len(out) % 2: out.append(0)
    return base64.b64encode(gzip.compress(bytes(out[k] | out[k + 1] << 4 for k in range(0, len(out), 2)), 9, mtime=0)).decode()

def main():
    dir = sys.argv[1]
    os.makedirs(dir, exist_ok=True)
    cream = keys(dir)
    film = cues(dir, cream)
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "app", "sound_data.blood")
    with open(here, "w") as f:
        f.write("/// Recordings, not synthesis: a mechanical keyboard, and liquids for the opening. IMA ADPCM, 44,100 a second, as gzip in base64;\n/// made by `tools/sounds.py`, credits in `sounds.NOTICE`.\nnamespace dictation.app\n\n")
        f.write("/// Five times down and once up, then a wide key down and up, then the space bar.\n")
        f.write("const KEY_SOUNDS: [str; %d] = [%s]\n" % (len(cream), ", ".join('"%s"' % packed(c * 0.72) for c in cream)))
        f.write("/// The opening: the drop, how it lands, the key that floods, the dive.\n")
        f.write("const FILM_SOUNDS: [str; %d] = [%s]\n" % (len(film), ", ".join('"%s"' % packed(c) for c in film)))
    import wave
    for name, x in (("opening", np.concatenate(film)), ("keys", np.concatenate([np.concatenate([c, np.zeros(9000)]) for c in cream]))):
        with wave.open(f"{dir}/{name}.wav", "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE); w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())

main()
