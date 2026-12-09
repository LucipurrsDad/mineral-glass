// Optical profile and dispersion adapted from liquidGL by NaughtyDuk (MIT).
import { mineralByKey, materialRenderer, amberInclusionDefaults } from "../mineralGL/profiles.js";
import { mineralDetail } from "../mineralGL/mineral-detail-settings.js";

const VERTEX = `#version 300 es
precision highp float;
layout(location=0) in vec4 aRect;
layout(location=1) in float aRadius;
layout(location=2) in float aSeed;
uniform vec2 uSize;
out vec2 screen;
out vec2 point;
flat out vec2 halfBox;
flat out float radius;
flat out float seed;
void main() {
  vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
  screen = aRect.xy + corner * aRect.zw;
  halfBox = aRect.zw * .5;
  point = (corner - .5) * aRect.zw;
  radius = aRadius;
  seed = aSeed;
  gl_Position = vec4(screen / uSize * vec2(2., -2.) + vec2(-1., 1.), 0., 1.);
}`;

const BACKDROP = `#version 300 es
precision highp float;
in vec2 screen;
uniform vec2 uSize;
uniform sampler2D uMedia;
uniform vec2 uCover;
uniform float uParallax;
uniform bool uHasMedia;
uniform float uTime;
uniform float uDim;
uniform float uBloom;
uniform float uParticles;
uniform float uAurora;
uniform float uGrain;
uniform float uVignette;
out vec4 color;

float hash(vec2 cell) {
  return fract(52.9829189 * fract(dot(cell, vec2(.06711056, .00583715))));
}

vec3 media(vec2 uv) {
  if (!uHasMedia) return vec3(.115, .13, .16);
  return texture(uMedia, uv).rgb;
}

void main() {
  vec2 viewportUV = screen / uSize;
  vec2 uv = .5 + (viewportUV - .5) * uCover * (1. - abs(uParallax)) + vec2(0., uParallax * .47);
  vec3 col = media(uv);
  if (uBloom > 0.) {
    vec2 d = 20. * uCover / uSize;
    vec3 halo = (media(uv + d) + media(uv - d) +
      media(uv + d * vec2(1., -1.)) + media(uv + d * vec2(-1., 1.))) * .25;
    col += uBloom * .45 * max(halo - .34, vec3(0.));
  }
  if (uAurora > 0.) {
    float fold = sin(viewportUV.x * 5.5 + uTime * .24) * .12
      + sin(viewportUV.x * 12. - uTime * .31) * .055;
    float y = viewportUV.y - fold;
    float green = exp(-pow(abs(y - .31) * 9., 2.));
    float purple = exp(-pow(abs(y - .45) * 11., 2.));
    col += uAurora * (green * vec3(.035, .31, .21) + purple * vec3(.23, .05, .30));
  }
  if (uParticles > 0.) {
    vec2 field = (screen + vec2(-uTime * 5., uTime * 9.)) / 84.;
    vec2 cell = floor(field);
    vec2 star = vec2(hash(cell), hash(cell.yx + 71.)) * .76 + .12;
    float dust = 1. - smoothstep(.008, .035, distance(fract(field), star));
    col += dust * uParticles * vec3(.39, .61, .74);
  }
  col *= 1. - uVignette * .72 * smoothstep(.18, .70, length(viewportUV - .5));
  if (uGrain > 0.) col += (hash(floor(screen)) - .5) * .18 * uGrain;
  color = vec4(mix(col, vec3(12., 14., 18.) / 255., uDim), 1.);
}`;

const GLASS = `#version 300 es
precision highp float;
in vec2 screen;
in vec2 point;
flat in vec2 halfBox;
flat in float radius;
uniform vec2 uSize;
uniform sampler2D uBackdrop;
uniform float uBevel;
uniform float uCurvature;
uniform float uIOR;
uniform float uThickness;
uniform float uStrength;
uniform float uDispersion;
uniform float uFrost;
uniform float uTint;
uniform float uSpecular;
uniform float uCaustic;
uniform float uBleed;
uniform float uTime;
out vec4 color;

vec3 sampleBackdrop(vec2 pixels) {
  vec2 uv = pixels / uSize;
  return texture(uBackdrop, vec2(uv.x, 1. - uv.y)).rgb;
}

float rayOffset(float incidence, float ior) {
  // Snell's law at the curved air/glass interface.
  float transmitted = asin(sin(incidence) / max(ior, 1.));
  return tan(incidence - transmitted) * uThickness * uStrength;
}

vec2 refractedPoint(vec2 normal, float incidence, float ior) {
  vec2 displaced = screen + normal * rayOffset(incidence, ior);
  vec2 outside = max(-displaced, displaced - uSize);
  // Blend back to the unrefracted scene at the edge of the captured viewport.
  return mix(displaced, screen, smoothstep(0., 8., max(outside.x, outside.y)));
}

void main() {
  vec2 q = abs(point) - halfBox + radius;
  vec2 corner = max(q, 0.);
  float distanceToEdge = length(corner) + min(max(q.x, q.y), 0.) - radius;
  float aa = max(fwidth(distanceToEdge) * .5, .15);
  float mask = 1. - smoothstep(-aa, aa, distanceToEdge);
  if (mask <= 0.) discard;

  // Rounded-box distance and its normal are in CSS pixels. Both the bevel
  // and ray travel stay isotropic on wide panes, at any canvas resolution.
  vec2 normal = dot(corner, corner) > .00001
    ? normalize(corner) : (q.x > q.y ? vec2(1., 0.) : vec2(0., 1.));
  normal *= mix(vec2(-1.), vec2(1.), step(vec2(0.), point));
  float bevel = min(uBevel, min(halfBox.x, halfBox.y) - .5);
  float edge = 1. - smoothstep(0., max(bevel, .5), -distanceToEdge);
  // liquidGL's smooth bevel and steep outer rim, expressed as a normal angle.
  float profile = mix(edge, pow(edge, 10.), .30);
  float incidence = profile * mix(.38, 1.43, uCurvature);
  vec2 samplePoint = refractedPoint(normal, incidence, uIOR);
  vec3 col = sampleBackdrop(samplePoint);

  if (uFrost > 0.) {
    vec2 d = vec2(.67, .30) * uFrost;
    col = .28 * col + .18 * (sampleBackdrop(samplePoint + d) + sampleBackdrop(samplePoint - d)
      + sampleBackdrop(samplePoint + vec2(-d.y, d.x)) + sampleBackdrop(samplePoint + vec2(d.y, -d.x)));
  }
  if (uDispersion > 0. && edge > 0. && uIOR > 1.) {
    float spread = (uIOR - 1.) * uDispersion * .27;
    vec3 shifted = col;
    shifted.r = sampleBackdrop(refractedPoint(normal, incidence, uIOR - spread)).r;
    shifted.b = sampleBackdrop(refractedPoint(normal, incidence, uIOR + spread)).b;
    col = mix(col, shifted, 1. - .065 * uFrost);
  }
  col = mix(col, col * (56. / 255.), uTint);
  if (uBleed > 0.) {
    vec3 ambient = sampleBackdrop(screen - normal * 20.);
    col += uBleed * (.035 + .14 * edge) * max(ambient - min(ambient.r, min(ambient.g, ambient.b)), 0.);
  }
  if (uSpecular > 0.) {
    float reflectance = pow((uIOR - 1.) / (uIOR + 1.), 2.);
    float fresnel = mix(reflectance, 1., pow(1. - cos(incidence), 5.));
    float key = .24 + .76 * max(0., dot(normal, vec2(-.53, -.85)));
    col += uSpecular * key * (fresnel * edge + .10 * pow(edge, 6.));
  }
  if (uCaustic > 0.) {
    float wave = .5 + .5 * sin(dot(screen, vec2(.062, .043)) - uTime * 2.6);
    col += uCaustic * pow(edge, 3.) * pow(wave, 6.) * vec3(.18, .24, .30);
  }
  color = vec4(col, mask);
}`;

const COPY = `#version 300 es
precision highp float;
in vec2 screen;
uniform vec2 uSize;
uniform sampler2D uBackdrop;
out vec4 color;
void main() {
  vec2 uv = screen / uSize;
  color = texture(uBackdrop, vec2(uv.x, 1. - uv.y));
}`;

function program(gl, fragment, uniforms) {
  const handle = gl.createProgram();
  const stages = [];
  try {
    for (const [type, source] of [[gl.VERTEX_SHADER, VERTEX], [gl.FRAGMENT_SHADER, fragment]]) {
      const shader = gl.createShader(type);
      stages.push(shader);
      gl.shaderSource(shader, source);
      gl.compileShader(shader);
      if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(shader));
      gl.attachShader(handle, shader);
    }
    gl.linkProgram(handle);
    if (!gl.getProgramParameter(handle, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(handle));
    for (const shader of stages) gl.detachShader(handle, shader);
  } catch (error) {
    gl.deleteProgram(handle);
    throw error;
  } finally {
    for (const shader of stages) gl.deleteShader(shader);
  }
  return {
    handle,
    uniforms: Object.fromEntries(uniforms.split(" ").map((name) => [name, gl.getUniformLocation(handle, `u${name}`)])),
  };
}

function texture(gl) {
  const id = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, id);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
  return id;
}

const GLASS_UNIFORMS = {
  Curvature: "curvature", IOR: "refractionIndex", Thickness: "thickness",
  Strength: "refractionStrength", Dispersion: "dispersion", Frost: "glassFrost",
  Specular: "specular", Caustic: "caustics", Bleed: "colorBleed",
};

function opalFragment(source) {
  return `#version 300 es
precision highp float;
in vec2 screen;
in vec2 point;
flat in vec2 halfBox;
flat in float radius;
uniform vec2 uSize;
uniform sampler2D uBackdrop;
uniform vec4 uTintAndNight;
uniform vec4 uOptics;
uniform vec4 uMineral;
uniform vec4 uSurface;
uniform vec4 uGemstone;
out vec4 color;

vec3 sampleOpalBackdrop(vec2 uv) {
  return texture(uBackdrop, vec2(uv.x, 1. - uv.y)).rgb;
}

${source}

void main() {
  color = shadeOpal(point + halfBox, halfBox, radius, screen, uSize,
    OpalMaterial(uTintAndNight, uOptics, uMineral, uSurface), uGemstone, 0.);
  if (color.a <= 0.) discard;
}`;
}

function mineralFragment(source) {
  return `#version 300 es
precision highp float;
in vec2 screen;
in vec2 point;
flat in vec2 halfBox;
flat in float radius;
uniform vec2 uSize;
uniform sampler2D uBackdrop;
uniform int uProfile;
uniform vec3 uAmberSettings;
uniform vec4 uGemstone;
uniform float uTransparency;
uniform mat4 uDetail;
uniform vec4 uDetailExtra;
uniform vec2 uView; // refraction, view angle
flat in float seed;
out vec4 color;

vec3 sampleMineralBackdrop(vec2 uv) {
  return texture(uBackdrop, vec2(uv.x, 1. - uv.y)).rgb;
}

${source}

void main() {
  color = shadeMineral(point + halfBox, halfBox, radius, screen, uSize, uProfile, uView.x, uView.y,
    uAmberSettings, uGemstone, uTransparency, mod(seed, 64.),
    MineralDetail(uDetail[0], uDetail[1], uDetail[2], uDetail[3], uDetailExtra));
  if (color.a <= 0.) discard;
}`;
}

function animatedFragment(source, uniforms, helpers, shade) {
  return `#version 300 es
precision highp float;
in vec2 screen;
in vec2 point;
flat in vec2 halfBox;
flat in float radius;
flat in float seed;
uniform vec2 uSize;
uniform sampler2D uBackdrop;
uniform vec4 uOptics;
${uniforms}
out vec4 color;

${source}

vec4 compositeAnimated(vec3 rgb, float opacity, vec2 bend) {
  // Refraction replaces only the visible backdrop contribution. At zero
  // strength, use normal alpha compositing with no backdrop texture read.
  if (uOptics.y > 0. && uOptics.x > 0.) {
    vec2 uv = (screen + bend) / uSize;
    vec3 background = texture(uBackdrop, vec2(uv.x, 1. - uv.y)).rgb;
    return vec4(mix(background, rgb, opacity), 1.);
  }
  return vec4(rgb, opacity);
}

${helpers}

void main() {
  vec2 q = abs(point) - halfBox + radius;
  vec2 corner = max(q, 0.);
  float distance = length(corner) + min(max(q.x, q.y), 0.) - radius;
  float aa = max(fwidth(distance) * .65, .35);
  float mask = 1. - smoothstep(-aa, aa, distance);
  if (mask <= 0.) discard;
  vec2 normal = dot(corner, corner) > .00001 ? normalize(corner)
    : (q.x > q.y ? vec2(1., 0.) : vec2(0., 1.));
  normal *= mix(vec2(-1.), vec2(1.), step(vec2(0.), point));
  vec2 local = point + halfBox;
  color = ${shade};
  color.a *= mask;
}`;
}

function slimeFragment(source) {
  return animatedFragment(source, `
uniform vec2 uTime;
uniform vec4 uLayers;
uniform float uGlow;
uniform vec3 uEyeHost;
uniform vec4 uLeftEye;
uniform vec4 uRightEye;
uniform vec4 uEyeShape;`, `
vec4 shadeHostedEye(vec2 local, float eyeRadius, vec4 pose, vec2 shape, float aa) {
  vec2 center = uEyeHost.xy + pose.xy * uEyeHost.z;
  float margin = 1.24 * eyeRadius * shape.y;
  center.y = clamp(center.y, margin, 2. * halfBox.y - margin);
  return slimeEye(local, center, eyeRadius, pose, shape, aa);
}

vec4 shadeAnimatedSlime(vec2 local, vec2 normal, float distance, float aa) {
  SlimeSurface surface = shadeSlime(local, halfBox * 2., normal, distance, aa, seed, uTime, uOptics, uLayers, uGlow);
  vec4 gel = compositeAnimated(surface.gel, surface.opacity, surface.bend);
  if (uEyeHost.z > 0.) {
    float eyeRadius = uEyeHost.z;
    vec4 rightPose = uRightEye * vec4(1.087, 1., 1., 1.);
    vec4 left = shadeHostedEye(local, eyeRadius, uLeftEye, uEyeShape.xy, aa);
    vec4 right = shadeHostedEye(local, eyeRadius * .92, rightPose, uEyeShape.zw, aa);
    float leftAlpha = left.a * (1. - right.a);
    vec4 eye = vec4(left.rgb * leftAlpha + right.rgb * right.a, leftAlpha + right.a);
    float baseOpacity = gel.a * (1. - eye.a);
    gel.a = eye.a + baseOpacity;
    gel.rgb = (eye.rgb + gel.rgb * baseOpacity) / max(.0001, gel.a);
  }
  return gel;
}`, "shadeAnimatedSlime(local, normal, distance, aa)");
}

function riptideFragment(source) {
  return animatedFragment(source, `
uniform vec3 uTime;
uniform vec3 uFinish;
uniform vec4 uWaves;
uniform vec2 uWind;
uniform vec2 uCaustic;
uniform vec2 uFoam;
uniform vec4 uSky;
uniform vec2 uPlankton;
uniform float uWildlifeDensity;
uniform bool uWildlifeHost;`, `
vec4 shadeAnimatedOcean(vec2 local, vec2 normal, float distance, float aa) {
  OceanSettings settings = OceanSettings(uOptics, uFinish, uWaves, uWind, uCaustic,
    uFoam, uSky, uPlankton, uWildlifeHost ? uWildlifeDensity : 0.);
  OceanSurface surface = shadeRiptide(local, halfBox * 2., normal, distance, aa, seed, uTime, settings);
  return compositeAnimated(surface.water, surface.opacity, surface.bend);
}`, "shadeAnimatedOcean(local, normal, distance, aa)");
}

function retroFragment(source) {
  return animatedFragment(source, `
uniform sampler2D uFrame;
uniform vec2 uFrameSize;
uniform vec4 uCrt;`, `
vec4 shadeAnimatedRetro(vec2 local) {
  // uOptics: transparency, refraction, pixel size, colour depth.
  // uCrt: scanlines, persistence, curvature, palette.
  RetroSettings settings = RetroSettings(vec4(uOptics.z, uOptics.w, uCrt.w, uOptics.x), vec4(uCrt.xyz, uOptics.y));
  RetroCell cell = retroCell(local, halfBox * 2., seed, settings, uFrameSize);
  RetroSurface surface = shadeRetro(texture(uFrame, cell.uv), cell, local, settings);
  return compositeAnimated(surface.screen, surface.opacity, surface.bend);
}`, "shadeAnimatedRetro(local)");
}

function oceanLightning(time, frequency) {
  if (frequency <= 0) return 0;
  // One pulse in each long slot, with margins that keep adjacent pulses apart.
  const period = 54 - 36 * frequency;
  const slot = Math.floor(time / period);
  const hash = Math.sin(slot * 125.53 + 16.31) * 43758.5453;
  const delay = period * (.22 + .54 * (hash - Math.floor(hash)));
  const age = time - slot * period - delay;
  if (age < 0 || age > 1.8) return 0;
  const fade = Math.min(1, age / .24, (1.8 - age) / .6);
  return fade * fade * (3 - 2 * fade) * Math.exp(-Math.max(0, age - .24) * 2.8);
}

function setGemstone(gl, uniform, settings) {
  const { grainSize = 1, grainSizeRandomness = 0, iridescence = 0, inclusions = 0 } = settings ?? {};
  gl.uniform4f(uniform, grainSize, grainSizeRandomness, iridescence, inclusions);
}

export class LiquidGlass {
  constructor(canvas, output) {
    this.canvas = canvas;
    this.output = output;
    const gl = canvas.getContext("webgl2", {
      alpha: true, antialias: false, depth: false, stencil: false, premultipliedAlpha: false,
    });
    if (!gl) throw new Error("WebGL 2 is unavailable");
    this.gl = gl;
    this.backdrop = program(gl, BACKDROP, "Size Media Cover Parallax HasMedia Time Dim Bloom Particles Aurora Grain Vignette");
    this.glass = program(gl, GLASS, `Size Backdrop Bevel Tint Time ${Object.keys(GLASS_UNIFORMS).join(" ")}`);
    this.copy = program(gl, COPY, "Size Backdrop");
    this.mediaTexture = texture(gl);
    this.backdropTexture = texture(gl);
    this.framebuffer = gl.createFramebuffer();
    this.maxTexture = gl.getParameter(gl.MAX_TEXTURE_SIZE);
    this.instances = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, this.instances);
    gl.enableVertexAttribArray(0);
    gl.enableVertexAttribArray(1);
    gl.enableVertexAttribArray(2);
    gl.vertexAttribPointer(0, 4, gl.FLOAT, false, 24, 0);
    gl.vertexAttribPointer(1, 1, gl.FLOAT, false, 24, 16);
    gl.vertexAttribPointer(2, 1, gl.FLOAT, false, 24, 20);
    gl.vertexAttribDivisor(0, 1);
    gl.vertexAttribDivisor(1, 1);
    gl.vertexAttribDivisor(2, 1);
  }

  prepareOpal(source) {
    this.opal = program(this.gl, opalFragment(source), "Size Backdrop TintAndNight Optics Mineral Surface Gemstone");
  }

  prepareMineral(source) {
    this.mineral = program(this.gl, mineralFragment(source), "Size Backdrop Profile AmberSettings Gemstone Transparency Detail DetailExtra View");
  }

  prepareSlime(source) {
    this.slime = program(this.gl, slimeFragment(source), "Size Backdrop Time Optics Layers Glow EyeHost LeftEye RightEye EyeShape");
  }

  prepareRiptide(source) {
    this.riptide = program(this.gl, riptideFragment(source), "Size Backdrop Time Optics Finish Waves Wind Caustic Foam Sky Plankton WildlifeDensity WildlifeHost");
  }

  prepareRetro(source) {
    const { gl } = this;
    this.retro = program(gl, retroFragment(source), "Size Backdrop Optics Frame FrameSize Crt");
    // The arcade frame is read one texel per virtual pixel.
    this.frameTexture = texture(gl);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
  }

  uploadFrame(pixels, width, height) {
    const { gl } = this;
    if (!this.frameTexture) return;
    gl.bindTexture(gl.TEXTURE_2D, this.frameTexture);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, width, height, 0, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
    this.frameSize = [width, height];
  }

  resize(width, height, dpr) {
    const { gl, output } = this;
    // Bound framebuffer area on high-DPI/ultrawide displays. Shader units
    // and viewport mapping use CSS pixels, independent of this render scale.
    const scale = Math.min(dpr, 2, Math.sqrt(3_500_000 / (width * height)),
      this.maxTexture / width, this.maxTexture / height);
    const pixelWidth = Math.max(1, Math.floor(width * scale));
    const pixelHeight = Math.max(1, Math.floor(height * scale));
    const resized = width !== this.width || height !== this.height
      || pixelWidth !== output.canvas.width || pixelHeight !== output.canvas.height;
    if (!resized) return false;
    this.width = width;
    this.height = height;
    this.scaleX = pixelWidth / width;
    this.scaleY = pixelHeight / height;
    output.canvas.width = pixelWidth;
    output.canvas.height = pixelHeight;
    gl.bindTexture(gl.TEXTURE_2D, this.backdropTexture);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, pixelWidth, pixelHeight, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.framebuffer);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, this.backdropTexture, 0);
    if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) throw new Error("Backdrop framebuffer incomplete");
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return true;
  }

  upload(source, width, height) {
    const { gl } = this;
    gl.bindTexture(gl.TEXTURE_2D, this.mediaTexture);
    if (width === this.mediaWidth && height === this.mediaHeight) {
      gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, gl.RGBA, gl.UNSIGNED_BYTE, source);
    } else {
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, source);
      this.mediaWidth = width;
      this.mediaHeight = height;
    }
  }

  use({ handle, uniforms }) {
    this.gl.useProgram(handle);
    this.gl.uniform2f(uniforms.Size, this.width, this.height);
    return uniforms;
  }

  draw(boxes) {
    if (!boxes.length) return;
    const { gl } = this;
    const instances = new Float32Array(boxes.length * 6);
    boxes.forEach((box, index) => instances.set(box, index * 6));
    gl.bufferData(gl.ARRAY_BUFFER, instances, gl.STREAM_DRAW);
    gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, boxes.length);
  }

  compose(settings, source, time, parallax) {
    const { gl, width, height, output } = this;
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.framebuffer);
    gl.viewport(0, 0, output.canvas.width, output.canvas.height);
    gl.bindTexture(gl.TEXTURE_2D, this.mediaTexture);
    const u = this.use(this.backdrop);
    const aspect = source ? (width / height) / (this.mediaWidth / this.mediaHeight) : 1;
    gl.uniform2f(u.Cover, Math.min(1, aspect), Math.min(1, 1 / aspect));
    gl.uniform1i(u.HasMedia, Number(source));
    gl.uniform1f(u.Parallax, parallax);
    gl.uniform1f(u.Time, time);
    gl.uniform1f(u.Dim, settings.dim / 100);
    gl.uniform1f(u.Bloom, settings.bloom);
    gl.uniform1f(u.Particles, settings.particles);
    gl.uniform1f(u.Aurora, settings.aurora);
    gl.uniform1f(u.Grain, settings.grain);
    gl.uniform1f(u.Vignette, settings.vignette);
    this.draw([[0, 0, width, height, 0, 0]]);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  }

  paint(settings, boxes, overlays, time, night = 0, animation) {
    const { gl, canvas, output, width, height } = this;
    const w = output.canvas.width;
    const h = output.canvas.height;
    gl.bindTexture(gl.TEXTURE_2D, this.backdropTexture);
    const material = materialRenderer(settings);
    const effect = material === "liquid" ? this.glass : this[material];
    const slime = effect && material === "slime";
    const riptide = effect && material === "riptide";
    if (effect && material === "retro") {
      const u = this.use(effect);
      gl.uniform4f(u.Optics, settings.retroTransparency, settings.retroRefraction, settings.retroPixel, settings.retroDepth);
      gl.uniform4f(u.Crt, settings.retroScanlines, settings.retroPersistence, settings.retroCurvature, settings.retroPalette);
      gl.uniform2fv(u.FrameSize, this.frameSize ?? [1, 1]);
      gl.uniform1i(u.Frame, 1);
      gl.activeTexture(gl.TEXTURE1);
      gl.bindTexture(gl.TEXTURE_2D, this.frameTexture);
      gl.activeTexture(gl.TEXTURE0);
    } else if (effect === this.glass) {
      const u = this.use(effect);
      for (const [uniform, key] of Object.entries(GLASS_UNIFORMS)) gl.uniform1f(u[uniform], settings[key]);
      // Legacy bevelWidth was a fraction. Its reference is now a fixed 80px
      // rather than each lens height, so saved values retain their ordering.
      gl.uniform1f(u.Bevel, settings.bevelWidth * 80);
      gl.uniform1f(u.Tint, settings.tint / 100);
      gl.uniform1f(u.Time, time);
    } else if (effect && settings.material === "opal") {
      const u = this.use(effect);
      gl.uniform4f(u.TintAndNight, 1, 1, 1, night);
      gl.uniform4f(u.Optics, settings.opalDensity, settings.opalIor ?? 1.45, settings.opalRefraction, settings.opalScattering);
      gl.uniform4f(u.Mineral, settings.opalDepth, settings.opalSpectrum, settings.opalScale, settings.opalComplexity ?? .78);
      gl.uniform4f(u.Surface, settings.opalParallax ?? .8, settings.opalReflectivity ?? .8, 18, settings.opalHighlight ?? .88);
      const milky = settings.gemstones["milky-opal"];
      const black = settings.gemstones["black-opal"];
      setGemstone(gl, u.Gemstone, Object.fromEntries(Object.keys(milky).map((key) =>
        [key, milky[key] + night * (black[key] - milky[key])])));
    } else if (slime) {
      const u = this.use(effect);
      gl.uniform2f(u.Time, animation.time, animation.flow);
      gl.uniform4f(u.Optics, settings.slimeTransparency, settings.slimeRefraction, settings.slimeSwirl, settings.slimeViscosity);
      gl.uniform4f(u.Layers, settings.slimeDrips, settings.slimeBubbles, settings.slimeBubbleSize, settings.slimeBubbleRandomness);
      gl.uniform1f(u.Glow, settings.slimeGlow);
      if (animation.eyes) {
        const [left, right] = animation.eyes;
        gl.uniform4f(u.LeftEye, ...left.position, ...left.gaze);
        gl.uniform4f(u.RightEye, ...right.position, ...right.gaze);
        gl.uniform4f(u.EyeShape, left.open, left.stretch, right.open, right.stretch);
      }
    } else if (riptide) {
      const u = this.use(effect);
      const radians = Math.PI / 180;
      const flash = settings.oceanLightning && animation.moving
        ? oceanLightning(animation.phases[0], settings.oceanLightningFrequency) * settings.oceanLightningIntensity : 0;
      gl.uniform3fv(u.Time, animation.phases);
      gl.uniform4f(u.Optics, settings.oceanTransparency, settings.oceanRefraction, settings.oceanDepth, settings.oceanClarity);
      gl.uniform3f(u.Finish, settings.oceanColor, settings.oceanReflection, settings.oceanRoughness);
      gl.uniform4f(u.Waves, settings.oceanWaveHeight, settings.oceanWaveScale, settings.oceanSteepness, settings.oceanTurbulence);
      gl.uniform2f(u.Wind, settings.oceanCurrentDirection * radians, settings.oceanRipples);
      gl.uniform2f(u.Caustic, settings.oceanCaustics, settings.oceanCausticScale);
      gl.uniform2f(u.Foam, settings.oceanFoamDensity, settings.oceanFoamIntensity);
      gl.uniform4f(u.Sky, settings.oceanSunlight, settings.oceanMoonlight, settings.oceanLightDirection * radians, flash);
      gl.uniform2f(u.Plankton, settings.oceanBioluminescence ? settings.oceanPlanktonDensity : 0, settings.oceanPlanktonGlow);
      gl.uniform1f(u.WildlifeDensity, settings.oceanWildlifeDensity);
    } else if (effect) {
      const u = this.use(effect);
      gl.uniform1i(u.Profile, mineralByKey.get(settings.mineralProfile)?.id ?? 0);
      // Jade and Patina scale refraction with their own control.
      const detail = mineralDetail(settings);
      gl.uniform2f(u.View, detail ? 1 : settings.mineralRefraction ?? 1, settings.mineralViewAngle ?? 0);
      if (detail) {
        gl.uniformMatrix4fv(u.Detail, false, detail.slice(0, 16));
        gl.uniform4fv(u.DetailExtra, detail.slice(16));
      }
      if (settings.mineralProfile === "sapphire" || settings.mineralProfile === "ruby") {
        setGemstone(gl, u.Gemstone, settings.gemstones[settings.mineralProfile]);
        gl.uniform1f(u.Transparency, settings.rubyTransparency);
      }
      if (settings.mineralProfile === "amber") {
        gl.uniform3f(u.AmberSettings,
          settings.amberInclusionDensity ?? amberInclusionDefaults.density,
          settings.amberInclusionSize ?? amberInclusionDefaults.size,
          settings.amberInclusionDepth ?? amberInclusionDefaults.depth);
      }
    }
    for (const { box, context, crop, eyeHost, wildlifeHost } of overlays) {
      const [x, y, cropWidth, cropHeight] = crop;
      // Shift the viewport into a tightly sized output. Transfer ownership
      // of its GPU bitmap to the DOM without reading the canvas back to JS.
      canvas.width = cropWidth;
      canvas.height = cropHeight;
      gl.viewport(-x, y + cropHeight - h, w, h);
      gl.clear(gl.COLOR_BUFFER_BIT);
      if (slime) gl.uniform3fv(effect.uniforms.EyeHost, eyeHost ?? [0, 0, 0]);
      if (riptide) gl.uniform1i(effect.uniforms.WildlifeHost, Number(Boolean(wildlifeHost)));
      this.draw([box]);
      context.transferFromImageBitmap(canvas.transferToImageBitmap());
    }
    if (canvas.width !== w) canvas.width = w;
    if (canvas.height !== h) canvas.height = h;
    gl.viewport(0, 0, w, h);
    this.use(this.copy);
    this.draw([[0, 0, width, height, 0, 0]]);
    if (effect) {
      gl.useProgram(effect.handle);
      if (slime) gl.uniform3f(effect.uniforms.EyeHost, 0, 0, 0);
      if (riptide) gl.uniform1i(effect.uniforms.WildlifeHost, 0);
      gl.enable(gl.BLEND);
      gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ZERO, gl.ONE);
      this.draw(boxes);
      gl.disable(gl.BLEND);
    }
    output.transferFromImageBitmap(canvas.transferToImageBitmap());
  }
}
