# Wallpapers on KDE Plasma

The five scenes as a wallpaper of KDE Plasma 6, at the resolution of any screen: drawn live on the GPU, or played from a video you render. It is a Plasma plugin of its own, so it needs no Vulpen running.

```bash
bash projects/wallpapers/kde/install.sh --set lake    # or aurora, city, torii, falls
```

It installs for your user, without sudo. It needs Python 3 and Qt's shader compiler, `qsb`: `qt6-shadertools` on Arch, `qt6-qtshadertools` on Fedora, `qt6-shader-baker` on Debian and Ubuntu. `install.sh --remove` takes it off.

## Make it your own

Right click on the desktop, *Desktop and Wallpaper*, wallpaper type *Vulpen Wallpapers*. The settings show what you change as you change it:

- **Live or a video.** Live needs no file, and takes the size of each screen by itself.
- **The scene, its seed and its colors**, the same params as in [`view.vlp`](../wallpapers/view.vlp).
- **Dot, frames a second and speed.** A dot is a whole number of screen pixels, so it stays sharp. *Fit* takes the largest that shows the whole scene.
- **When it pauses:** under a maximized window, on battery.

## Render a video at your resolution

Pick a resolution in the settings, or type one, and copy the line below it: it renders what the settings show. The same by hand, once it is installed:

```bash
cd ~/.local/share/plasma/wallpapers/vulpen-wallpapers/contents/render
bash render.sh city --size 3440x1440
bash render.sh all --size 1920x1200
bash render.sh lake --size 1080x1920 --params 'seed=3;amber=0.60,0.80,1.00' --speed 50
```

It needs `ffmpeg`, and playing a video as the wallpaper needs Qt's `qt6-multimedia`. `bash render.sh --help` lists the options.

| Resolution | Dot | Dots |
| --- | --- | --- |
| 1920 by 1080 | 6 px | 320 by 180 |
| 1920 by 1200 | 6 px | 320 by 200 |
| 2560 by 1440 | 8 px | 320 by 180 |
| 3440 by 1440 | 8 px | 430 by 180 |
| 3840 by 2160 | 12 px | 320 by 180 |

A screen higher than 16 by 9 gets more sky, a wider one more of both sides: nothing is stretched.

## How it is made

[`build-shaders.py`](build-shaders.py) turns each scene's compute shader into a fragment shader Qt Quick draws, and takes the params from `view.vlp`. `install.sh` runs it, so after a change to a scene, install again.
