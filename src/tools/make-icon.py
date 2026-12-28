#!/usr/bin/env python3
"""Draw Vulpen's icon with Vulpen: the logo project, headless, its disc filling the icon.

Writes src/runtime/icon/vulpen.png, 512 px, which a Linux desktop shows (run.sh
--install-desktop), and vulpen.ico, 16 to 256 px, which Windows shows from vulpen.exe
(vulpen.rc.in). Each size shows as many of the light's dots, up to 32 across, as fall on
whole pixels of it, so a small one stays sharp: one dot is one pixel at 16, 24 and 32. The
run stands in a copy of the views it needs, so it leaves nothing in the tree but the two
files. Run it again after a change to projects/logo and commit what it writes; the build
never runs it, so a build needs no Pillow. The bytes follow the Vulkan driver, so take
them on lavapipe (VK_DRIVER_FILES), as the README's pictures are.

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
VIEWS = [CLI.parents[1], Path("projects/logo")]  # the cli and the library, and the logo
LARGEST = 512
ICO_SIZES = [16, 24, 32, 48, 64, 128, 256]
DOTS = [16, 24, 32]  # across the disc, a picture each
SIDE = 768           # a picture's, in pixels: every dot of each takes whole ones
FINE = 4             # the circle is drawn at this many times the size, then scaled down
WAIT = 10            # frames from a dot size to its picture, so it has drawn
# The logo hosted by the cli, its window taken as an image, as it needs no display; its
# disc fills the picture, and its lamp holds still.
SETUP = ["view add logo projects/logo/view.vlp",
         f"node add cli.snapshot recipe=snapshot param=wait={WAIT}",
         "connect snapshot logo: cli.snapshot.picture",
         "logo: param set dawn disc 1",
         "logo: param set dawn frames_per_loop 0"]


def pictures(binary: Path, into: Path) -> dict[int, Image.Image]:
    """The logo by how many dots lie across it."""
    tree = into / "tree"
    for view in VIEWS:  # without what a person's runs keep beside a view, hidden
        shutil.copytree(ROOT / view, tree / view, ignore=shutil.ignore_patterns(".*"))
    files = {dots: into / f"{dots}.png" for dots in DOTS}
    vulpen = Live(binary, cli(tree / "setup.txt", SETUP, f"{SIDE}x{SIDE}"), cwd=tree)
    try:
        for dots, file in files.items():
            vulpen.send(f"logo: param set dawn dots {dots}",
                        f": param set cli.snapshot file {file.as_posix()}")
            vulpen.wait(file.exists)
    except Ended as why:
        sys.exit(f"{why}:\n" + "\n".join(vulpen.tail()))
    code = vulpen.end(force=True)
    if code != 0 or vulpen.wrong:
        sys.exit(f"vulpen exited {code}:\n" + "\n".join(vulpen.wrong))
    return {dots: Image.open(file).convert("RGB") for dots, file in files.items()}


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
        taken = pictures(binary, Path(folder))
    icon(taken, LARGEST).save(FOLDER / "vulpen.png", optimize=True)
    drawn = [icon(taken, size) for size in ICO_SIZES]
    drawn[-1].save(FOLDER / "vulpen.ico", sizes=[(s, s) for s in ICO_SIZES],
                   append_images=drawn[:-1])
    print(f"wrote {FOLDER / 'vulpen.png'} and {FOLDER / 'vulpen.ico'}")


if __name__ == "__main__":
    main()
