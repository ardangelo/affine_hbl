"""Build one Doorway profile. Make tracks the shared inputs and products."""
import argparse
from pathlib import Path

from . import generate_demo_assets as demo

OUTPUTS = {"cartridge": demo.HEADER.parent,
           "exposure": Path("build/exposure/game/generated"),
           "multiboot": Path("build/longplay/game/generated")}


def build(profile):
    demo.generate(demo.ROOT / "maps/doorway.json", demo.ASSET_MAP, demo.ART,
                  profile=profile, out=OUTPUTS[profile])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=OUTPUTS)
    build(parser.parse_args().profile)
