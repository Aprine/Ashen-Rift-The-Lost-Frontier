"""Check for all three warning waveforms in UE4's offline Warden recording."""
from pathlib import Path
import argparse
import math
import wave

import numpy as np


RATE = 12000
SOURCES = Path(__file__).resolve().parents[1] / "Data" / "AudioSource"
WARNING_BANDS = {"Slam": (35, 165), "Sweep": (340, 2200), "Punch": (110, 270)}


def read_wave(path):
    with wave.open(str(path), "rb") as source:
        rate = source.getframerate()
        channels = source.getnchannels()
        if source.getsampwidth() != 2:
            raise ValueError(f"{path}: expected PCM16")
        pcm = np.frombuffer(source.readframes(source.getnframes()), dtype="<i2").reshape(-1, channels)
    mono = pcm.mean(axis=1) / 32768
    frames = np.arange(int(mono.size * RATE / rate)) * rate / RATE
    return np.interp(frames, np.arange(mono.size), mono), np.abs(pcm.astype(float)).max() / 32768


def bandpass(signal, band):
    frequencies = np.fft.rfftfreq(signal.size, 1 / RATE)
    spectrum = np.fft.rfft(signal)
    spectrum[(frequencies < band[0]) | (frequencies > band[1])] = 0
    return np.fft.irfft(spectrum, signal.size)


def best_match(mix, cue):
    # Use the full cue, normalising by the energy of each equal-length recording window.
    size = 1 << (mix.size + cue.size - 2).bit_length()
    dot = np.fft.irfft(np.fft.rfft(mix, size) * np.fft.rfft(cue[::-1], size), size)
    dot = dot[cue.size - 1:mix.size]
    mix_energy = np.concatenate(([0.0], np.cumsum(mix * mix)))
    window_energy = mix_energy[cue.size:] - mix_energy[:-cue.size]
    cue_energy = cue @ cue
    correlation = dot / np.sqrt(np.maximum(window_energy, 1e-12) * cue_energy)
    start = int(correlation.argmax())
    gain = dot[start] / cue_energy
    matched_energy = dot[start] * gain
    residual = max(window_energy[start] - matched_energy, 1e-12)
    return start / RATE, correlation[start], gain, 10 * math.log10(max(matched_energy, 1e-12) / residual)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recording", type=Path)
    args = parser.parse_args()
    mix, peak = read_wave(args.recording)
    if not .005 < peak < .98:
        parser.exit(1, "The recording is silent or close to clipping.\n")
    print(f"Mix peak {20 * math.log10(peak):.1f} dBFS")
    previous = -1
    failed = False
    for name, band in WARNING_BANDS.items():
        cue, _ = read_wave(SOURCES / f"S_AR_Warden{name}.wav")
        if mix.size < cue.size:
            parser.exit(1, "The recording is shorter than a warning cue.\n")
        at, match, gain, cue_to_mix = best_match(bandpass(mix, band), bandpass(cue, band))
        print(f"{name}: {at:.3f}s, correlation {match:.3f}, gain {gain:.3f}, cue/residual {cue_to_mix:+.1f} dB")
        failed |= match < .80 or gain < .05 or at <= previous
        previous = at
    if failed:
        parser.exit(1, "One or more warnings did not match in sequence at the required level.\n")


if __name__ == "__main__":
    main()
