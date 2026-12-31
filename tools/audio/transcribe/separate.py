"""Separate Caught Brady into aligned stereo float WAVs for transcription.

Use FFmpeg and the HTDemucs setup from music/create-bass-tab/references/usage.md.
Tested with Demucs 4.1.0, torch/torchaudio 2.10.0 CPU and SciPy 1.17.1.
Run python -m tools.audio.transcribe.separate --model /path/to/955717e8-8726e21a.th
"""

import argparse
import hashlib
from pathlib import Path
import random
import runpy

import numpy as np
import torch
from demucs.apply import apply_model
from demucs.states import load_model
from scipy.io import wavfile

HERE = Path(__file__).resolve().parent
MUSIC = HERE.parents[2] / "music"
# Share the supplied skill's decoder and trusted model digests.
HELPER = runpy.run_path(str(MUSIC / "create-bass-tab/scripts/separate.py"))
RATE = HELPER["RATE"]
CHECKPOINT = "955717e8-8726e21a.th"


@torch.inference_mode()
def separate(model, song):
    mix = HELPER["decode"](MUSIC / f"{song}.mp3")
    out = HERE.parents[2] / "build/audio/caught/stems"
    out.mkdir(parents=True, exist_ok=True)
    wavfile.write(out / "mix.wav", RATE, mix)
    print(f"{song}: {len(mix)} frames ({len(mix) / RATE:.6f} s)", flush=True)

    # Reproduce the skill's seed, normalization and overlap for every stem.
    random.seed(42)
    audio = torch.from_numpy(mix.T.copy())
    mono = audio.mean(0)
    scale = mono.std()
    if scale < 1e-8:
        raise ValueError(f"Silent mix in {song}")
    sources = apply_model(
        model, ((audio - mono.mean()) / scale)[None],
        shifts=1, split=True, overlap=0.33, progress=True,
    )[0]
    for name, source in zip(model.sources, sources):
        stem = (source * scale).T.contiguous().numpy()
        if stem.shape != mix.shape or not np.isfinite(stem).all() or abs(stem).max() < 1e-7:
            raise ValueError(f"Invalid {song}/{name} stem")
        wavfile.write(out / f"{name}.wav", RATE, stem)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model", type=Path, required=True)
    path = parser.parse_args().model
    if path.name != CHECKPOINT or hashlib.sha256(path.read_bytes()).hexdigest() != HELPER["WEIGHTS"][CHECKPOINT]:
        parser.error(f"Expected verified {CHECKPOINT}")
    torch.set_num_threads(min(6, torch.get_num_threads()))
    model = load_model(path).eval()
    separate(model, "caught-brady")


if __name__ == "__main__":
    main()
