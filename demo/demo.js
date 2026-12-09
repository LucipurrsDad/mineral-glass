// SPDX-License-Identifier: AGPL-3.0-or-later
// Every Mineral Glass material on one moving backdrop. The renderer, the shader
// cores and the RetroGL games are the files FabGUI ships (see
// sync-from-fabgui.sh); this page only lays out tiles and supplies settings.
import { LiquidGlass } from "./liquidGL/fabgui-glass.js";
import { minerals } from "./mineralGL/profiles.js";
import { slimeEyePose } from "./mineralGL/slime-eyes.js";
import { riptideRanges, riptideChecks } from "./mineralGL/riptide-settings.js";
import { retroRanges } from "./mineralGL/retro-settings.js";
import { jadeRanges, patinaRanges } from "./mineralGL/mineral-detail-settings.js";
import { createArcade } from "./mineralGL/retro-games.js";

const WIDTH = 1200, HEIGHT = 760;
const status = document.querySelector("#status");
const stage = document.querySelector("#stage");
const frame = document.querySelector("#frame");

// FabGUI's defaults for the materials whose ranges it does not export.
const initial = (ranges) => Object.fromEntries(Object.values(ranges).flat().map((range) => [range[0], range[6]]));
const gem = { grainSize: 1, grainSizeRandomness: 0, iridescence: 0, inclusions: 0 };
const base = {
  glassEnabled: true, material: "liquid", mineralProfile: "jade",
  tint: 24, glassFrost: 6, refractionIndex: 1.5, refractionStrength: .65, thickness: 24, bevelWidth: .18,
  curvature: .68, dispersion: .2, specular: .8, caustics: .3, colorBleed: 0,
  opalRefraction: .86, opalDensity: 1, opalScattering: .48, opalSpectrum: .84, opalScale: 62, opalDepth: 1,
  rubyTransparency: 0,
  gemstones: { sapphire: { ...gem }, ruby: { ...gem, grainSizeRandomness: .25, iridescence: .35, inclusions: .44 },
    "milky-opal": { ...gem, iridescence: .35 }, "black-opal": { ...gem, iridescence: .35 } },
  slimeTransparency: .30, slimeRefraction: .2, slimeMotion: .65, slimeSwirl: .63, slimeViscosity: .69, slimeDrips: .55,
  slimeBubbles: .62, slimeBubbleSize: 1, slimeBubbleRandomness: .74, slimeGlow: .57, slimeEyeActivity: .7,
  ...initial(riptideRanges), ...riptideChecks, oceanRefraction: .25,
  ...initial(retroRanges), retroRefraction: 0, ...initial(jadeRanges), ...initial(patinaRanges),
  dim: 0, bloom: 0, particles: 0, aurora: 0, grain: 0, vignette: 0,
};

const materials = [
  { name: "LiquidGL", note: "Liquid lens", settings: { material: "liquid" } },
  { name: "Milky OpalGL", note: "Play of colour, light body", settings: { material: "opal" }, night: 0, light: true },
  { name: "Black OpalGL", note: "Play of colour, dark body", settings: { material: "opal" }, night: 1 },
  ...minerals.filter((profile) => !profile.renderer).map((profile) => ({
    name: profile.name, note: profile.variant, light: profile.light,
    settings: { material: "mineral", mineralProfile: profile.key },
  })),
  { name: "SlimeGL", note: "Living ectoplasm", kind: "slime", settings: { material: "mineral", mineralProfile: "slime" } },
  { name: "RiptideGL", note: "Living ocean", kind: "riptide", settings: { material: "mineral", mineralProfile: "riptide" } },
  { name: "RetroGL", note: "An arcade inside", kind: "retro", settings: { material: "mineral", mineralProfile: "retro" } },
];

const shaders = [
  ["opalGL/opal.glsl", "prepareOpal"], ["mineralGL/mineral.glsl", "prepareMineral"],
  ["mineralGL/slime.glsl", "prepareSlime"], ["mineralGL/riptide.glsl", "prepareRiptide"],
  ["mineralGL/retro.glsl", "prepareRetro"],
];

// The moving backdrop: ribbons and discs with hard edges, so bending shows.
const art = document.createElement("canvas");
art.width = WIDTH;
art.height = HEIGHT;
const pen = art.getContext("2d", { alpha: false });
const COLORS = ["#6e9cc8", "#a484c6", "#68c4ae", "#ca9c76", "#e6c15a", "#76bae4", "#d490b0", "#84d09c"];
function drawBackdrop(time) {
  const sky = pen.createLinearGradient(0, 0, WIDTH, HEIGHT);
  sky.addColorStop(0, "#141a2c");
  sky.addColorStop(.55, "#2a2140");
  sky.addColorStop(1, "#0e2a33");
  pen.fillStyle = sky;
  pen.fillRect(0, 0, WIDTH, HEIGHT);
  for (let i = 0; i < 9; i++) {
    const x = (i * 157 + time * (12 + i * 3)) % (WIDTH + 240) - 120;
    const y = HEIGHT * (.2 + .6 * ((i * .37) % 1)) + Math.sin(time * .4 + i) * 40;
    pen.fillStyle = COLORS[i % COLORS.length] + "55";
    pen.beginPath();
    pen.arc(x, y, 34 + (i % 4) * 22, 0, 6.2832);
    pen.fill();
  }
  pen.lineWidth = 5;
  pen.lineCap = "round";
  for (let i = 0; i < COLORS.length; i++) {
    pen.strokeStyle = COLORS[i];
    pen.beginPath();
    for (let x = -20; x <= WIDTH + 20; x += 20) {
      const y = HEIGHT * (i + .7) / (COLORS.length + .4)
        + Math.sin(x * .008 + time * (.5 + i * .07) + i * 1.7) * 46 + Math.sin(x * .021 - time * .3 + i) * 14;
      if (x < 0) pen.moveTo(x, y); else pen.lineTo(x, y);
    }
    pen.stroke();
  }
}

function fit() {
  stage.style.transform = `scale(${frame.clientWidth / WIDTH})`;
}

async function start() {
  const output = document.querySelector("#backdrop").getContext("bitmaprenderer");
  if (typeof OffscreenCanvas !== "function" || !output) throw new Error("Offscreen canvas compositing is unavailable");
  const renderer = new LiquidGlass(new OffscreenCanvas(1, 1), output);
  for (const [url, prepare] of shaders) {
    const response = await fetch(new URL(url, import.meta.url));
    if (!response.ok) throw new Error(`Could not load ${url} (${response.status})`);
    renderer[prepare](await response.text());
  }
  renderer.resize(WIDTH, HEIGHT, Math.min(2, devicePixelRatio || 1));

  for (const [index, material] of materials.entries()) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = material.light ? "tile light" : "tile";
    const layer = document.createElement("canvas");
    layer.setAttribute("aria-hidden", "true");
    const label = document.createElement("span");
    label.innerHTML = `<b></b><small></small>`;
    label.firstChild.textContent = material.name;
    label.lastChild.textContent = material.note;
    button.append(layer, label);
    button.addEventListener("click", () => select(focused === index ? -1 : index));
    stage.append(button);
    Object.assign(material, { button, layer, context: layer.getContext("bitmaprenderer"), seed: 17 + index * 7 });
  }

  let focused = -1;
  const allButton = document.querySelector("#all");
  function select(index) {
    focused = index;
    allButton.hidden = index < 0;
    layout();
  }
  allButton.addEventListener("click", () => select(-1));

  // Grid of five by three, or one large pane for the close-up.
  function layout() {
    for (const [index, material] of materials.entries()) {
      const shown = focused < 0 || focused === index;
      material.button.hidden = !shown;
      material.button.classList.toggle("focus", focused === index);
      if (!shown) continue;
      const box = focused === index ? [150, 110, 900, 540, 44]
        : [30 + (index % 5) * 232, 26 + Math.floor(index / 5) * 244, 212, 220, 26];
      const [x, y, w, h, radius] = box;
      material.box = [x, y, w, h, radius, material.seed];
      const { scaleX, scaleY } = renderer;
      const cx = Math.floor(x * scaleX), cy = Math.floor(y * scaleY);
      const cw = Math.ceil((x + w) * scaleX) - cx, ch = Math.ceil((y + h) * scaleY) - cy;
      material.crop = [cx, cy, cw, ch];
      Object.assign(material.button.style, { left: `${x}px`, top: `${y}px`, width: `${w}px`, height: `${h}px`,
        borderRadius: `${radius}px` });
      Object.assign(material.layer.style, { left: `${cx / scaleX - x}px`, top: `${cy / scaleY - y}px`,
        width: `${cw / scaleX}px`, height: `${ch / scaleY}px` });
      material.layer.width = cw;
      material.layer.height = ch;
    }
  }
  layout();
  fit();
  addEventListener("resize", fit);

  const arcade = createArcade(2026);
  const motion = document.querySelector("#motion");
  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
  let running = !reduced.matches, clock = 0, last = null, due = 0, request = 0;
  motion.textContent = running ? "Pause motion" : "Play motion";
  motion.addEventListener("click", () => {
    running = !running;
    last = null;
    motion.textContent = running ? "Pause motion" : "Play motion";
    schedule();
  });
  document.addEventListener("visibilitychange", () => { last = null; schedule(); });
  function schedule() {
    if (!request && !document.hidden) request = requestAnimationFrame(render);
  }

  function render(now) {
    request = 0;
    if (running) schedule();
    if (now < due) return;
    due = now + 1000 / 30 - 2;                     // 30 updates per second
    const elapsed = running && last !== null ? Math.min(.1, (now - last) / 1000) : 0;
    last = now;
    clock += elapsed;
    drawBackdrop(clock);
    renderer.upload(art, WIDTH, HEIGHT);
    renderer.compose(base, true, clock, 0);
    if (arcade.step(elapsed, { genre: 8, speed: 1, density: .6 }) || !renderer.frameSize)
      renderer.uploadFrame(arcade.frame, arcade.width, arcade.height);
    for (const [index, material] of materials.entries()) {
      if (focused >= 0 && focused !== index) continue;
      const settings = { ...base, ...material.settings };
      const [, , w, h] = material.box;
      // In the close-up one game field fills the pane.
      if (material.kind === "retro" && focused === index) settings.retroPixel = h / arcade.height;
      const plate = { box: material.box, crop: material.crop, context: material.context };
      let animation;
      if (material.kind === "slime") {
        const radius = Math.min(24, h * .16, w / 11);
        plate.eyeHost = [w * .5, h * .42, radius];
        animation = { time: clock, flow: clock * settings.slimeMotion,
          eyes: slimeEyePose(clock * settings.slimeEyeActivity * 2, settings.slimeEyeActivity) };
      } else if (material.kind === "riptide") {
        plate.wildlifeHost = true;
        animation = { moving: running, phases: [clock * settings.oceanMotion,
          clock * settings.oceanMotion * settings.oceanCausticMotion, clock * settings.oceanMotion * settings.oceanCurrentSpeed] };
      }
      renderer.paint(settings, [], [plate], clock, material.night ?? 0, animation);
    }
  }

  document.querySelector(".controls").hidden = false;
  status.textContent = "Click a material for a close-up. The games in RetroGL play themselves; nothing here is a recording.";
  schedule();
}

start().catch((error) => {
  console.error(error);
  status.textContent = `Live rendering is unavailable in this browser: ${error.message}. The demo needs WebGL 2 and offscreen canvas compositing.`;
});
