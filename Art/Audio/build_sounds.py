# Cuts and mixes the game's sounds from the CC0 recordings listed in SOUNDS.md, as WAV files next to this script.
# Run with: python build_sounds.py <folder with the extracted downloads> (needs numpy and ffmpeg)

import glob
import os
import subprocess
import sys
import wave
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RATE = 48000
rng = np.random.default_rng(7)  # same files every time


def cut(name, start, seconds, hum=False, speed=1.0, folder=sys.argv[1]):
    """Left channel of a part of a recording, at full level, with short fades. hum takes out a tone in the recording, speed below 1 makes it deeper"""
    found = glob.glob(f"{glob.escape(folder)}/**/{name}", recursive=True)
    assert len(found) == 1, f"{name}: found {len(found)} files"
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", found[0], "-af", "pan=mono|c0=c0", "-ar", str(RATE), "-f", "f32le", "-"], capture_output=True, check=True).stdout
    sound = np.frombuffer(raw, "<f4")[int(start * RATE):int((start + seconds) * RATE)].astype(float)
    assert len(sound) > 0, f"{name}: nothing at {start} s"
    spectrum = np.fft.rfft(sound)
    freq = np.fft.rfftfreq(len(sound), 1 / RATE)
    spectrum[freq < 30] = 0
    if hum:
        spectrum[(freq > 750) & (freq < 1050)] *= 0.05
    sound = np.fft.irfft(spectrum, len(sound))
    sound = np.interp(np.arange(0, len(sound), speed), np.arange(len(sound)), sound)
    fade = RATE // 500
    sound[:fade] *= np.linspace(0, 1, fade)
    tail = len(sound) // 3
    sound[-tail:] *= np.linspace(1, 0, tail) ** 2
    return sound / np.abs(sound).max()


def trim(sound):
    """Starts a sound 2 ms before it is first heard"""
    return sound[max(np.argmax(np.abs(sound) > 0.1) - RATE // 500, 0):]


def mix(*layers):
    """Adds (sound, seconds, level) layers together"""
    total = np.zeros(max(int(at * RATE) + len(sound) for sound, at, _ in layers))
    for sound, at, level in layers:
        total[int(at * RATE):][:len(sound)] += sound * level
    return total


def shot(sound, boom):
    """Gunshot with its first moment pressed for punch, its echo held back, and a low thump of boom Hz that the recordings lack"""
    t = np.arange(len(sound)) / RATE
    press = 1 + 7 * np.exp(-(t / 0.07) ** 2)
    thump = np.sin(2 * np.pi * np.cumsum(boom * (1 + 1.5 * np.exp(-t * 30))) / RATE) * np.exp(-t * 18)
    return np.tanh(sound * press + 0.9 * thump)


def tick(pitch, ring, seconds=0.35):
    """Short synthetic ping that cuts through the gunshots"""
    t = np.arange(int(RATE * seconds)) / RATE
    click = rng.standard_normal(len(t)) * np.exp(-t * 400) * 0.4
    return (np.sin(2 * np.pi * pitch * t) + 0.35 * np.sin(2 * np.pi * pitch * 2.76 * t) * np.exp(-t * ring)) * np.exp(-t * ring) * np.linspace(1, 0, len(t)) + click


def save(name, sound, loudness):
    """loudness is the loudest 50 ms in dB. Peaks that would clip are squashed until the sound is that loud"""
    window = RATE // 20
    for drive in np.geomspace(0.1, 30, 60):
        pressed = np.tanh(sound / np.abs(sound).max() * drive)
        pressed *= 0.95 / np.abs(pressed).max()
        level = 10 * np.log10(np.convolve(pressed ** 2, np.ones(window) / window).max())
        if level >= loudness:
            break
    sound = pressed * 10 ** (min(loudness - level, 0) / 20)
    with wave.open(f"{HERE}/{name}.wav", "wb") as file:
        file.setnchannels(1)
        file.setsampwidth(2)
        file.setframerate(RATE)
        file.writeframes((sound * 32767).astype("<i2").tobytes())


# Gunshots, all recorded close to the gun
save("S_Rifle", shot(trim(cut("D_32P.wav", 0.65, 1.2)), 65), -4)
save("S_Pistol", shot(trim(cut("X_39P.wav", 1.36, 1.0)), 90), -5)

# The pump and bolt are heard when AUplinkCharacter::UpdateCycling moves them. The times are parts of the time between two shots
beat = 1 / 1.1
save("S_Shotgun", mix((shot(trim(cut("O_21P.wav", 0.38, 1.6)), 48), 0, 1), (cut("Rack.mp3", 0.6, 0.19), 0.32 * beat - 0.02, 0.15),
                      (cut("Rack.mp3", 0.79, 0.3), 0.55 * beat, 0.17)), -3.5)
beat = 1 / 0.8
save("S_Sniper", mix((shot(trim(cut("M_21P.wav", 0.98, 2.2)), 55), 0, 1), (cut("reload.wav", 0.07, 0.15, True, 0.8), 0.2 * beat, 0.07),
                     (cut("reload.wav", 1.01, 0.165, True, 0.8), 0.48 * beat - 0.19, 0.12), (cut("reload.wav", 1.175, 0.3, True, 0.8), 0.75 * beat - 0.04, 0.15),
                     (cut("reload.wav", 0.63, 0.25, True, 0.8), 0.87 * beat - 0.04, 0.1)), -3.5)

# These two are made from the finished gunshots: a shorter, higher pistol, and a deeper rifle with the sniper's crack before its bolt is heard
save("S_Smg", cut("S_Pistol.wav", 0, 0.45, speed=1.15, folder=HERE), -6)
save("S_Marksman", mix((cut("S_Rifle.wav", 0, 1.1, speed=0.85, folder=HERE), 0, 1), (cut("S_Sniper.wav", 0, 0.24, folder=HERE), 0, 0.6)), -4)

# Reload sounds, played by AUplinkCharacter::UpdateReloadView
save("S_MagazineOut", mix((trim(cut("reload.wav", 0.07, 0.15, hum=True)), 0, 0.6), (cut("assaultriflereload1_0.wav", 0.13, 0.32), 0.03, 1)), -17)
save("S_MagazineIn", trim(cut("reload.wav", 0.57, 0.35, hum=True)), -16)
save("S_Shell", trim(cut("Subsequent Shells.mp3", 1.02, 0.35)), -20)
save("S_Rack", trim(cut("reload.wav", 1.02, 0.45, hum=True)), -16)

# Combat feedback: a recorded punch with a ping on top
save("S_Hit", mix((trim(cut("hit10.mp3.flac", 0, 0.3)), 0, 0.8), (tick(2100, 60, 0.15), 0, 0.5)), -11)
save("S_Headshot", mix((trim(cut("hit11.mp3.flac", 0.1, 0.35)), 0, 0.8), (tick(2900, 16), 0, 0.6)), -10)
save("S_Kill", mix((trim(cut("hit23.mp3.flac", 0, 0.5)), 0, 0.9), (tick(1250, 30), 0, 0.4), (tick(1870, 15), 0.08, 0.6)), -10)
save("S_Hurt", trim(cut("hit30.mp3.flac", 0, 0.5)), -11)

for number in range(1, 4):
    save(f"S_Step_{number}", trim(cut(f"Fantozzi-SandL{number}.flac", 0, 0.45)), -13)
