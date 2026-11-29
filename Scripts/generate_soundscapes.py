"""Generate the original stereo soundscapes for town and the ruins."""
import math
import random
import struct
import wave
from pathlib import Path


RATE = 22050
TAU = math.tau
SOURCE = Path(__file__).resolve().parents[1] / "Data" / "AudioSource"


def hearth(t, noise):
    swell = 0.6 + 0.4 * math.sin(TAU * t / 7.3)
    drone = (
        0.11 * math.sin(TAU * 73.416 * t)
        + 0.06 * math.sin(TAU * 110 * t)
        + 0.026 * math.sin(TAU * 146.832 * t)
    ) * swell
    notes = 0.0
    for at, frequency in ((2.1, 220), (4.0, 293.665), (7.4, 261.626),
                          (11.3, 196), (14.7, 220), (17.4, 165)):
        age = t - at
        if 0 <= age < 2.8:
            env = min(age / 0.11, 1) * math.exp(-2.1 * age) * min((2.8 - age) / 0.3, 1)
            notes += env * (math.sin(TAU * frequency * age) + 0.22 * math.sin(TAU * frequency * 2 * age))
    return drone + 0.065 * notes + 0.09 * noise


def ruins(t, pan):
    low = (0.12 * math.sin(TAU * 48.999 * t) + 0.062 * math.sin(TAU * 73.21 * t)
           + 0.056 * math.sin(TAU * 98.7 * t)) * (0.7 + 0.3 * math.sin(TAU * t / 6.9))
    drips = 0.0
    for at, frequency, side in ((2.6, 865, -1), (6.9, 700, 1), (10.6, 940, 1),
                                (15.9, 630, -1), (20.2, 782, -1)):
        for delay, strength in ((0, 1), (0.095, 0.38), (0.215, 0.18)):
            age = t - at - delay
            if 0 <= age < 0.65:
                env = min(age / 0.004, 1) * math.exp(-12 * age) * min((0.65 - age) / 0.08, 1)
                drips += strength * env * (0.55 + 0.28 * side * pan) * (
                    math.sin(TAU * (frequency + 120 * math.exp(-20 * age)) * age)
                    + 0.2 * math.sin(TAU * frequency * 1.67 * age))
    return low + 0.17 * drips


def generate(name, duration, seed, is_ruins):
    rng = random.Random(seed)
    length, overlap = RATE * duration, RATE * 2
    channels = [[], []]
    mid = [0.0, 0.0]
    low = [0.0, 0.0]
    for frame in range(length + overlap):
        t = frame / RATE
        for channel, pan in enumerate((-1, 1)):
            noise = rng.uniform(-1, 1)
            mid[channel] += 0.026 * (noise - mid[channel])
            low[channel] += 0.0017 * (mid[channel] - low[channel])
            wind = (1.3 * mid[channel] + 6.0 * low[channel]) * (0.72 + 0.28 * math.sin(TAU * t / 5.3 + pan))
            if is_ruins:
                sample = ruins(t, pan) + wind * 0.29
            else:
                sample = hearth(t - pan * 0.006, noise * max(0, abs(noise) - 0.92)) + 0.18 * wind
            channels[channel].append(sample)

    # Blend the extension into the beginning, keeping the wrap from the last sample continuous.
    for channel in channels:
        for index in range(overlap):
            weight = 0.5 - 0.5 * math.cos(math.pi * index / (overlap - 1))
            channel[index] = weight * channel[index] + (1 - weight) * channel[length + index]
        del channel[length:]

    peak = max(abs(value) for channel in channels for value in channel)
    rms = math.sqrt(sum(value * value for channel in channels for value in channel) / (2 * length))
    gain = min(0.27 / peak, 0.055 / rms)
    SOURCE.mkdir(parents=True, exist_ok=True)
    with wave.open(str(SOURCE / f"S_ARAtmosphere_{name}.wav"), "wb") as output:
        output.setparams((2, 2, RATE, length, "NONE", "not compressed"))
        output.writeframes(b"".join(struct.pack("<hh", round(left * gain * 32767), round(right * gain * 32767))
                                    for left, right in zip(*channels)))
    print(f"{name}: {duration}s, peak={peak * gain:.3f}, RMS={rms * gain:.3f}")


if __name__ == "__main__":
    generate("Town", 20, 490031, False)
    generate("Ruins", 24, 490032, True)
