#!/usr/bin/env python3
"""
Generate all sound assets for Neon Arena procedurally (no third-party audio,
so there are no licensing questions). Needs: python3 + numpy.
Run from the repo root:   python3 tools/gen_assets.py

[AI-assisted: Claude (Anthropic), Dec 2026 - synth design. Output is plain 16-bit
 mono WAV; the team must listen to it and tune the notes if desired.]
"""
import os
import wave
import numpy as np

SR = 22050
OUT = os.path.join(os.path.dirname(__file__), "..", "assets")


def save(name, samples):
    samples = np.clip(samples, -1.0, 1.0)
    data = (samples * 32767 * 0.8).astype("<i2")
    with wave.open(os.path.join(OUT, name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(data.tobytes())


def tone(freq, dur, kind="square", vol=0.5, slide=0.0):
    t = np.arange(int(SR * dur)) / SR
    f = freq + slide * t / max(dur, 1e-6)          # linear pitch slide (Hz over the note)
    phase = 2 * np.pi * np.cumsum(f) / SR
    wave_ = np.sign(np.sin(phase)) if kind == "square" else np.sin(phase)
    env = np.minimum(1.0, (dur - t) / 0.05) * np.minimum(1.0, t / 0.005)   # click-free fade
    return wave_ * env * vol


def seq(notes):
    return np.concatenate([tone(*n) for n in notes])


def main():
    os.makedirs(OUT, exist_ok=True)
    save("eat.wav", seq([(660, 0.05), (990, 0.08)]))
    save("booster.wav", seq([(440, 0.06), (660, 0.06), (880, 0.06), (1320, 0.12)]))
    save("shield.wav", tone(300, 0.35, "sine", 0.6, slide=500))
    save("ai_down.wav", tone(500, 0.30, "square", 0.45, slide=-380))
    save("win.wav", seq([(523, 0.1), (659, 0.1), (784, 0.1), (1047, 0.3)]))
    save("lose.wav", seq([(392, 0.15), (330, 0.15), (262, 0.15), (196, 0.45)]))

    # Background music: 8-bar arpeggio loop (Am - F - C - G), ~16 s, loops seamlessly.
    chords = [(220, 261.6, 329.6), (174.6, 220, 261.6), (261.6, 329.6, 392), (196, 246.9, 293.7)]
    beat = 0.25
    parts = []
    for _ in range(2):
        for ch in chords:
            for i in range(8):
                note = ch[[0, 1, 2, 1][i % 4]] * (2 if i >= 4 else 1)
                parts.append(tone(note, beat, "square", 0.18))
    bass = np.concatenate([tone(c[0] / 2, beat * 8, "sine", 0.35) for c in chords * 2])
    bgm = np.concatenate(parts)
    bgm[: len(bass)] += bass[: len(bgm)]
    save("bgm.wav", bgm * 0.7)
    print("assets written to", os.path.abspath(OUT))


if __name__ == "__main__":
    main()
