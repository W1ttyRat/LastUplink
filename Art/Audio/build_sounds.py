# Synthesises the combat feedback, step and gun sounds as WAV files next to this script. Run with: python build_sounds.py (needs numpy)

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


def shot(t, boom, crack, body, tail):
    """Gunshot: a deep thump, a sharp crack and a rumble that dies away"""
    thump = sweep(t, boom * 3.2, boom, 28) * np.exp(-t * 11)
    sharp = noise(t, crack, 11000) * np.exp(-t * 75)
    rumble = noise(t, 70, body) * np.exp(-t * 16)
    echo = noise(t, 120, 900) * np.exp(-t * tail) * (1 - np.exp(-t * 40))
    return np.tanh(2.2 * (thump + 0.9 * sharp + 0.9 * rumble + 0.28 * echo))


def clack(t, at, pitch, level):
    """Metal parts meeting at a moment"""
    after = np.clip(t - at, 0, None)
    ring = sum(np.sin(2 * np.pi * pitch * k * after) / k for k in (1, 1.47, 2.09)) * np.exp(-after * 75)
    return level * (t > at) * (ring + 1.3 * noise(t, 700, 6500) * np.exp(-after * 95))


def slide(t, start, end, level):
    """Metal sliding on metal"""
    return level * noise(t, 1500, 5200) * np.exp(-((t - (start + end) / 2) / ((end - start) / 2.5)) ** 4)


# The pump and bolt are heard when AUplinkCharacter::UpdateCycling moves them. The times are parts of the time between two shots
t, beat = clock(1.15), 1 / 1.1
save("S_Shotgun", shot(t, 48, 900, 1500, 5.5) + slide(t, 0.32 * beat, 0.48 * beat, 0.07) + clack(t, 0.47 * beat, 820, 0.13)
     + slide(t, 0.55 * beat, 0.75 * beat, 0.07) + clack(t, 0.74 * beat, 1050, 0.17), 0.95)
t, beat = clock(1.6), 1 / 0.8
save("S_Sniper", shot(t, 62, 2200, 2600, 3.2) + clack(t, 0.3 * beat, 1700, 0.07) + slide(t, 0.32 * beat, 0.48 * beat, 0.045) + clack(t, 0.47 * beat, 1250, 0.09)
     + slide(t, 0.55 * beat, 0.75 * beat, 0.045) + clack(t, 0.74 * beat, 1400, 0.1) + clack(t, 0.86 * beat, 1900, 0.09), 0.95)
