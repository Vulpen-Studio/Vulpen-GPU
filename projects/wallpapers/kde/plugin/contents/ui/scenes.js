.pragma library
.import "params.js" as Params // each scene's params, which build-shaders.py takes from view.vlp

const names = Object.keys(Params.scenes);
const ramp = ["core", "amber", "ember", "violet", "night", "ink"];
const rows = 180; // of a picture, as in Look.glsl, and its columns where it is 16 by 9
const columns = 320;
const loop_seconds = 12;

function known(scene) { return names.includes(scene) ? scene : names[0]; }

// What a person set, kept as one line, "seed=3;neon=0.30,0.90,1.00": only what is not the
// scene's own.
function changes(line) {
    const all = {};
    for (const part of (line || "").split(";")) {
        const [name, to] = part.split("=").map(word => word.trim());
        if (to !== undefined) all[name] = to;
    }
    return all;
}

function own(scene, name) { return Params.scenes[known(scene)][name] ?? "0"; }

function value(scene, line, name) { return changes(line)[name] ?? own(scene, name); }

function numbers(scene, line, name) { return value(scene, line, name).split(",").map(Number); }

function changed(scene, line, name, to) {
    const all = changes(line);
    if (to === own(scene, name)) delete all[name]; else all[name] = to;
    return Object.keys(all).map(key => key + "=" + all[key]).join(";");
}

// The first change the scene cannot take, or "".
function refused(scene, line) {
    const all = changes(line);
    const fits = (name) => name in Params.scenes[scene]
        && /^\d*\.?\d+(,\d*\.?\d+)*$/.test(all[name])
        && all[name].split(",").length === own(scene, name).split(",").length;
    return Object.keys(all).find(name => !fits(name)) ?? "";
}

// The scene's colors: the ramp, then its own beside it, as the city's neon.
function colors(scene) {
    const rest = Object.keys(Params.scenes[known(scene)])
        .filter(name => own(scene, name).split(",").length === 3 && !ramp.includes(name));
    return ramp.concat(rest);
}

// Slower takes more frames, not longer ones, so it stays smooth.
function frames_per_loop(fps, speed) {
    return Math.max(1, Math.round(fps * loop_seconds * 100 / speed));
}

// Screen pixels a dot: as many whole ones as still show the whole scene, so dots stay sharp
// on every screen. An upright screen shows the middle of the scene, with more sky.
function dot(width, height, wanted) {
    if (wanted > 0) return wanted;
    const upright_rows = 240;
    const fit = width >= height ? Math.min(width / columns, height / rows) : height / upright_rows;
    return Math.max(1, Math.floor(fit + 0.01)); // a scaled screen may come out a pixel short
}

// Dots that cover a length. At a fractional scale the length may be a logical pixel over: that
// one is off the screen and takes no dot.
function dots(length, dot, ratio) {
    return Math.max(1, Math.ceil((length - (ratio % 1 ? ratio + 0.5 : 0)) / dot));
}

// A screen's length in its own pixels, that rounding undone: every mode's is a multiple of 8.
function physical(length, ratio) {
    return ratio % 1 ? 8 * Math.round(length * ratio / 8) : Math.round(length * ratio);
}
