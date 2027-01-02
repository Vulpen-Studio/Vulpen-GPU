#!/usr/bin/env python3
"""Draw Vulpen's icon with Vulpen: the logo project, headless, its disc filling the icon.

Writes src/runtime/icon/vulpen.png, 512 px, which a Linux desktop shows (run.sh
--install-desktop), and vulpen.ico, 16 to 256 px, which Windows shows from vulpen.exe
(vulpen.rc.in); and docs/images/logo.avif, the same disc as its light swells once round,
which the README shows over vulpen.png where a browser plays AVIF. Each size shows as
many of the light's dots, up to 32 across, as fall on whole pixels of it, so a small one
stays sharp: one dot is one pixel at 16, 24 and 32. The runs stand in a copy of the
views they need, so they leave nothing in the tree but the three files. Run it again
after a change to projects/logo and commit what it writes; the build never runs it, so a
build needs no Pillow, which writes AVIF from 11.3 on. The bytes follow the Vulkan
driver, so take them on lavapipe (VK_DRIVER_FILES), as the README's pictures are; the
AVIF's follow its encoder's version too.

Usage: python3 src/tools/make-icon.py --binary out/build/release/vulpen
"""

import argparse
import shutil
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent / "tests"))
from harness import CLI, Ended, Live, cli  # noqa: E402 (tests is no package)

ROOT = Path(__file__).resolve().parents[2]
FOLDER = ROOT / "src" / "runtime" / "icon"
LOOP = ROOT / "docs" / "images" / "logo.avif"
VIEWS = [CLI.parents[1], Path("projects/logo")]  # the cli and the library, and the logo
LARGEST = 512
ICO_SIZES = [16, 24, 32, 48, 64, 128, 256]
DOTS = [16, 24, 32]  # across the disc, a picture each
SIDE = 768           # a picture's, in pixels: every dot of each takes whole ones
FINE = 4             # the circle is drawn at this many times the size, then scaled down
WAIT = 10            # frames from a dot size to its picture, so it has drawn
LOOP_SIDE = 384      # the loop's, in pixels: twelve a dot
LOOP_RATE = 20       # frames a second
LOOP_FRAMES = 6 * LOOP_RATE  # once round in six seconds, as the project runs
LOOP_QUALITY = 60    # of 100, about 40 KB
# The logo hosted by the cli, its window taken as an image, as it needs no display; its
# disc fills the picture.
SETUP = ["view add logo projects/logo/view.vlp",
         f"node add cli.snapshot recipe=snapshot param=wait={WAIT}",
         "connect snapshot logo: cli.snapshot.picture",
         "logo: param set dawn disc 1"]


def take(binary: Path, tree: Path, side: int, loop: int,
         pictures: list[tuple[list[str], Path]]) -> None:
    """A run of the logo in a copy of its own, side pixels a side, its lamp swelling once
    in loop frames, 0 holding it still: the lines before each picture, and the file whose
    coming ends it."""
    for view in VIEWS:  # without what a person's runs keep beside a view, hidden
        shutil.copytree(ROOT / view, tree / view, ignore=shutil.ignore_patterns(".*"))
    setup = [*SETUP, f"logo: param set dawn frames_per_loop {loop}"]
    vulpen = Live(binary, cli(tree / "setup.txt", setup, f"{side}x{side}"), cwd=tree)
    try:
        for lines, file in pictures:
            vulpen.send(*lines)
            vulpen.wait(file.exists)
    except Ended as why:
        sys.exit(f"{why}:\n" + "\n".join(vulpen.tail()))
    code = vulpen.end(force=True)
    if code != 0 or vulpen.wrong:
        sys.exit(f"vulpen exited {code}:\n" + "\n".join(vulpen.wrong))


def stills(binary: Path, into: Path) -> dict[int, Image.Image]:
    """The logo held still, by how many dots lie across it."""
    files = {dots: into / f"{dots}.png" for dots in DOTS}
    take(binary, into / "still", SIDE, 0,
         [([f"logo: param set dawn dots {dots}",
            f": param set cli.snapshot file {file.as_posix()}"], file)
          for dots, file in files.items()])
    return {dots: Image.open(file).convert("RGB") for dots, file in files.items()}


def loop(binary: Path, into: Path) -> list[Image.Image]:
    """The logo's light once round, a picture a frame, clear outside the disc."""
    files = [into / f"loop-{at:0{len(str(LOOP_FRAMES))}}.png"
             for at in range(1, LOOP_FRAMES + 1)]
    take(binary, into / "moving", LOOP_SIDE, LOOP_FRAMES,
         [([f": param set cli.snapshot frames {LOOP_FRAMES}",
            f": param set cli.snapshot file {(into / 'loop.png').as_posix()}"], files[-1])])
    clear = circle(LOOP_SIDE)
    drawn = [Image.open(file).convert("RGB") for file in files]
    for picture in drawn:
        picture.putalpha(clear)
    return drawn


def circle(size: int) -> Image.Image:
    """What the disc covers of a size-by-size square, its edge smoothed."""
    large = Image.new("L", (size * FINE, size * FINE), 0)
    ImageDraw.Draw(large).ellipse((0, 0, size * FINE - 1, size * FINE - 1), fill=255)
    return large.resize((size, size), Image.Resampling.BOX)


def icon(taken: dict[int, Image.Image], size: int) -> Image.Image:
    """The icon at one size, clear outside the disc."""
    dots = max(count for count in DOTS if size % count == 0)
    drawn = taken[dots].resize((size, size), Image.Resampling.BOX)
    drawn.putalpha(circle(size))
    return drawn


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--binary", type=Path, required=True,
                        help="the release build's vulpen, to run")
    binary = parser.parse_args().binary.resolve()
    with tempfile.TemporaryDirectory(prefix="vulpen-icon-") as folder:
        taken = stills(binary, Path(folder))
        moving = loop(binary, Path(folder))
    icon(taken, LARGEST).save(FOLDER / "vulpen.png", optimize=True)
    drawn = [icon(taken, size) for size in ICO_SIZES]
    drawn[-1].save(FOLDER / "vulpen.ico", sizes=[(s, s) for s in ICO_SIZES],
                   append_images=drawn[:-1])
    moving[0].save(LOOP, save_all=True, append_images=moving[1:],
                   duration=1000 // LOOP_RATE, quality=LOOP_QUALITY, subsampling="4:4:4")
    print(f"wrote {FOLDER / 'vulpen.png'}, {FOLDER / 'vulpen.ico'} and {LOOP}")


if __name__ == "__main__":
    main()
