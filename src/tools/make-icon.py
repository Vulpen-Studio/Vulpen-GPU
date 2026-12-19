#!/usr/bin/env python3
"""Draw Vulpen's icon: a circle filled with a gradient and a white V at its center.

Writes src/runtime/icon/vulpen.png, 512 px, which a Linux desktop shows (run.sh
--install-desktop), and vulpen.ico, 16 to 256 px, which Windows shows from vulpen.exe
(vulpen.rc.in). Each size is drawn on its own, its edges at four times the size and
scaled down, so a small one stays sharp. Run it again after a change here and commit
what it writes; the build never runs it, so a build needs no Pillow.

Usage: python3 src/tools/make-icon.py
"""

import pathlib

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parents[2]
FOLDER = ROOT / "src" / "runtime" / "icon"
LARGEST = 512
ICO_SIZES = [16, 24, 32, 48, 64, 128, 256]
FINE = 4  # the edges are drawn at this many times the size, then scaled down

# The gradient's stops along the diagonal from the top left to the bottom right, as
# (where, red, green, blue), in the theme's colors (palette/theme.ini): keyword, highlight
# and type.
STOPS = [
    (0.0, 0.50, 0.30, 0.85),
    (0.55, 0.45, 0.65, 1.00),
    (1.0, 0.15, 0.60, 0.65),
]

# The V, in a circle of radius 1 around 0, y down: two arms of one width, meeting in a
# flat point at the bottom. Its arms' outer and inner edges are parallel.
V = [(-0.46, -0.40), (-0.22, -0.40), (0.0, 0.143), (0.22, -0.40), (0.46, -0.40),
     (0.12, 0.44), (-0.12, 0.44)]


def gradient(u: float, v: float) -> tuple[int, int, int]:
    """The color at (u, v), each 0 to 1 across the square: the stops along its diagonal."""
    where = min(max((u + v) / 2.0, 0.0), 1.0)
    for (at, *low), (to, *high) in zip(STOPS, STOPS[1:]):
        if where <= to:
            t = (where - at) / (to - at)
            t = t * t * (3.0 - 2.0 * t)  # eased, so no stop shows as a crease
            return tuple(round(255 * (a + (b - a) * t)) for a, b in zip(low, high))
    return tuple(round(255 * c) for c in STOPS[-1][1:])


def mask(size: int, shape) -> Image.Image:
    """What shape covers of a size-by-size square, its edges smoothed: drawn at FINE times
    the size, then scaled down."""
    large = Image.new("L", (size * FINE, size * FINE), 0)
    shape(ImageDraw.Draw(large), size * FINE)
    return large.resize((size, size), Image.Resampling.LANCZOS)


def circle(draw: ImageDraw.ImageDraw, side: int) -> None:
    draw.ellipse((0, 0, side - 1, side - 1), fill=255)


def letter(draw: ImageDraw.ImageDraw, side: int) -> None:
    half = side / 2.0
    draw.polygon([(half + x * half, half + y * half) for x, y in V], fill=255)


def icon(size: int) -> Image.Image:
    """The icon at one size: the gradient where the circle is, white where the V is."""
    filled = Image.new("RGB", (size, size))
    filled.putdata([gradient((x + 0.5) / size, (y + 0.5) / size)
                    for y in range(size) for x in range(size)])
    drawn = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    drawn.paste(filled, (0, 0), mask(size, circle))
    drawn.paste((255, 255, 255, 255), (0, 0), mask(size, letter))
    return drawn


def main() -> None:
    FOLDER.mkdir(parents=True, exist_ok=True)
    icon(LARGEST).save(FOLDER / "vulpen.png", optimize=True)
    drawn = [icon(size) for size in ICO_SIZES]
    drawn[-1].save(FOLDER / "vulpen.ico", sizes=[(s, s) for s in ICO_SIZES],
                   append_images=drawn[:-1])
    print(f"wrote {FOLDER / 'vulpen.png'} and {FOLDER / 'vulpen.ico'}")


if __name__ == "__main__":
    main()
