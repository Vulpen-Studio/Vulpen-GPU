#!/usr/bin/env python3
"""Write what the Plasma plugin draws from the wallpapers' own files, so nothing is kept twice:
each scene's compute shader as a fragment shader Qt Quick loads, and its params from view.vlp.

  python3 build-shaders.py <the plugin's contents folder>

install.sh runs it on a copy of the plugin. A scene's code is taken as it is: what changes is
where its params come from, Qt's uniform block, and main(), which draws one dot of a canvas of
any size where the compute shader stores a canvas of 320 by 180.
"""
import json, re, shutil, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
SCENES = HERE.parent / "wallpapers"
LAYOUT = '#include "baseclasses/GpuLayout.glsl"\n'
HEAD = """#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 color;
"""
# The lowest 180 rows are the scene as the compute shader draws it; a canvas higher than
# 16 by 9 gets more sky, a wider one more of both sides.
MAIN = """
void main() {
  const uint into = pass.frame_index % max(pass.frames_per_loop, 1u);
  const float phase = float(into) / float(max(pass.frames_per_loop, 1u));
  const ivec2 at = ivec2(floor(qt_TexCoord0 * pass.canvas));
  const vec2 p =
      vec2(at) + 0.5 - vec2(floor(0.5 * pass.canvas.x), pass.canvas.y - rows);
  color = vec4(picture(p, at, phase), 1.0) * pass.qt_Opacity;
}
"""


def swap(text: str, pattern: str, to: str, what: str) -> str:
    text, count = re.subn(pattern, lambda _: to, text, flags=re.S | re.M)
    if count != 1:
        sys.exit(f"build-shaders.py: {count} times {what}, where one is expected")
    return text


def included(text: str) -> str:
    return re.sub(r'^#include "(shared/\w+\.glsl)"\n',
                  lambda name: included((SCENES / name[1]).read_text(encoding="utf-8")), text, flags=re.M)


def fragment(scene: str) -> str:
    text = (SCENES / scene / f"{scene.capitalize()}.comp").read_text(encoding="utf-8")
    text = swap(text, "^" + re.escape(LAYOUT), HEAD, "the layout's include")
    text = swap(text, r"^layout\(set = 1, binding = 0\) uniform Pass \{\n",
                "layout(std140, binding = 0) uniform Pass {\n  mat4 qt_Matrix;\n"
                "  float qt_Opacity;\n  uint frame_index;\n", "the Pass block")
    text = swap(text, r"^  Image canvas;", "  vec2 canvas;", "the canvas")
    # Qt counts frames that are held already.
    text = swap(text, r"^  uint hold;\n", "", "the frames held")
    text = included(text)
    text = swap(text, r"^layout\(local_size_x[^\n]*\n", "", "the local size")
    text = swap(text, r"^void main\(\) \{.*?^\}\n", "", "main()")
    # At exactly half a loop this sin() is all but 0, which leaves places on the very edge of a
    # noise cell, where some drivers flash one frame of another picture: so never quite there.
    circle = "vec2(cos(turn * phase), sin(turn * phase))"
    text = swap(text, re.escape(circle), circle.replace("phase", "(phase + 1e-5)"), "living()'s circle")
    return text.replace("frame.index", "pass.frame_index") + MAIN


def params() -> dict[str, dict[str, str]]:
    """Each scene's params, in the manifest's order: a scene is a node with frames_per_loop."""
    nodes: dict[str, dict[str, str]] = {}
    params_of: dict[str, str] = {}
    for line in (SCENES / "view.vlp").read_text(encoding="utf-8").splitlines():
        if section := re.fullmatch(r"\[(\w+)(?: \"([\w.]+)\")?\]", line):
            params_of = nodes.setdefault(section[2], {}) if section[1] == "node" else {}
        elif param := re.fullmatch(r"param\s*=\s*(\w+)=(\S+)", line):
            params_of[param[1]] = param[2]
    return {name: node for name, node in nodes.items() if "frames_per_loop" in node}


def main() -> None:
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    contents = Path(sys.argv[1])
    qsb = shutil.which("qsb") or shutil.which("qsb-qt6") or shutil.which("/usr/lib/qt6/bin/qsb")
    if not qsb:
        sys.exit("build-shaders.py: qsb not found. It is in qt6-shadertools (Arch), "
                 "qt6-qtshadertools (Fedora), qt6-shader-baker (Debian, Ubuntu)")
    drawn = (contents / "ui/Scene.qml").read_text(encoding="utf-8")
    scenes = params()
    (contents / "shaders").mkdir(exist_ok=True)
    for scene in scenes:
        text = fragment(scene)
        block = re.search(r"uniform Pass \{(.*?)\}", text, re.S)[1]
        for name in re.findall(r"^  \w+ (\w+);", block, re.M):
            if not name.startswith("qt_") and not re.search(rf"property \w+ {name}:", drawn):
                sys.exit(f"build-shaders.py: {scene} has a param Scene.qml does not set: {name}")
        file = contents / "shaders" / f"{scene}.frag"
        file.write_text(text, encoding="utf-8")
        subprocess.run([qsb, "--glsl", "300 es,150", "-o", f"{file}.qsb", str(file)], check=True)
        file.unlink()
    (contents / "ui/params.js").write_text(
        f".pragma library\nconst scenes = {json.dumps(scenes, indent=2)};\n", encoding="utf-8")


if __name__ == "__main__":
    main()
