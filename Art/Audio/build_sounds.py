# Synthesises the combat feedback sounds as WAV files next to this script. Run with: python build_sounds.py (needs numpy)

import os
import wave
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RATE = 48000
rng = np.random.default_rng(7)  # same files every time


def clock(seconds):
    return np.arange(int(RATE * seconds)) / RATE


def noise(t, low, high):
    """Noise with only the frequencies between low and high"""
    spectrum = np.fft.rfft(rng.standard_normal(len(t)))
    freq = np.fft.rfftfreq(len(t), 1 / RATE)
    spectrum *= 1 / (1 + (freq / high) ** 4) * (1 - 1 / (1 + (freq / low) ** 4))
    sound = np.fft.irfft(spectrum, len(t))
    return sound / np.abs(sound).max()


def sweep(t, start, end, speed):
    """Sine that falls from start to end Hz"""
    return np.sin(2 * np.pi * np.cumsum(end + (start - end) * np.exp(-t * speed)) / RATE)


def save(name, sound, peak):
    fade = min(len(sound), RATE // 200)
    sound[-fade:] *= np.linspace(1, 0, fade)
    sound = sound / np.abs(sound).max() * peak
    with wave.open(f"{HERE}/{name}.wav", "wb") as file:
        file.setnchannels(1)
        file.setsampwidth(2)
        file.setframerate(RATE)
        file.writeframes((sound * 32767).astype("<i2").tobytes())


t = clock(0.07)
save("S_Hit", np.sin(2 * np.pi * 1900 * t) * np.exp(-t * 70) + 0.5 * noise(t, 2000, 7000) * np.exp(-t * 160), 0.45)

t = clock(0.32)
second = np.clip(t - 0.07, 0, None)
save("S_Kill", np.sin(2 * np.pi * 1250 * t) * np.exp(-t * 30) + (t > 0.07) * np.sin(2 * np.pi * 1870 * second) * np.exp(-second * 16), 0.5)

t = clock(0.22)
save("S_Hurt", sweep(t, 190, 70, 25) * np.exp(-t * 20) + 0.6 * noise(t, 150, 1400) * np.exp(-t * 45), 0.7)

for number in range(1, 4):
    t = clock(0.16)
    heel = sweep(t, 150 + 12 * number, 65, 50) * np.exp(-t * 45)
    scuff = noise(t, 300, 2600) * np.exp(-((t - 0.022) / 0.018) ** 2)
    save(f"S_Step_{number}", heel + 0.55 * scuff, 0.7)
