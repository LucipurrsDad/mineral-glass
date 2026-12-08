"""Bake Plasma widget shaders with the shared KWin glass functions."""

import argparse
from pathlib import Path
import re
import subprocess


WIDGETS = Path(__file__).resolve().parent
SHADERS = WIDGETS / "common/shaders"
EFFECT_SHADERS = WIDGETS.parent / "effect/shaders"


def expand(path):
    def include(match):
        for root in (SHADERS, WIDGETS, EFFECT_SHADERS):
            candidate = root / match[1]
            if candidate.is_file():
                return expand(candidate)
        raise FileNotFoundError(match[1])

    return re.sub(r'^#include "([^"]+)"$', include, path.read_text(), flags=re.MULTILINE)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qsb")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for shader in sorted(SHADERS.glob("*.frag")):
        source = args.output / shader.name
        source.write_text(expand(shader))
        subprocess.run([args.qsb, "--qsbversion", "64", "--glsl", "300 es,150,330",
                        "-o", str(source) + ".qsb", str(source)], check=True)
