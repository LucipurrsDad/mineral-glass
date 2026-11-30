// SPDX-License-Identifier: GPL-3.0-only
// The host supplies one opaque backdrop; the material comes from shaders/.
export async function showcase({ shader, fragment, uniforms, title, subtitle, caption, panes, setMaterial }) {
  const canvas = document.querySelector("#preview");
  const { width, height } = canvas;
  const surface = canvas.getContext("2d");
  const background = document.createElement("canvas");
  const layer = document.createElement("canvas");
  for (const target of [background, layer]) {
    target.width = width;
    target.height = height;
  }
  const backdrop = background.getContext("2d", { alpha: false });
  const gl = layer.getContext("webgl2", { premultipliedAlpha: false, antialias: false });
  const status = document.querySelector("#status");
  const showFallback = () => {
    canvas.hidden = true;
    document.querySelector(".controls").hidden = true;
    document.querySelector("#fallback").hidden = false;
    status.textContent = "Live rendering is unavailable. Here’s a recording of the same demo.";
  };

  let program;
  try {
    if (!gl) throw new Error("WebGL 2 is unavailable");
    const response = await fetch(shader);
    if (!response.ok) throw new Error(`Could not load ${shader} (${response.status})`);
    const source = await response.text();
    program = gl.createProgram();
    const stages = [
      [gl.VERTEX_SHADER, `#version 300 es
        void main() {
          vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
          gl_Position = vec4(p * 2. - 1., 0., 1.);
        }`],
      [gl.FRAGMENT_SHADER, `#version 300 es
        precision highp float;
        precision highp int;
        uniform sampler2D backdrop;
        uniform vec2 sceneSize, paneOrigin, paneSize;
        uniform float radius;
        out vec4 color;
        ${fragment.replace("@material@", source)}
        void main() {
          vec2 p = vec2(gl_FragCoord.x, sceneSize.y - gl_FragCoord.y);
          color = materialColor(p, p - paneOrigin);
        }`],
    ];
    for (const [kind, text] of stages) {
      const stage = gl.createShader(kind);
      gl.shaderSource(stage, text);
      gl.compileShader(stage);
      if (!gl.getShaderParameter(stage, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(stage));
      gl.attachShader(program, stage);
      gl.deleteShader(stage);
    }
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program));
  } catch (error) {
    console.error(error);
    showFallback();
    return { draw() {} };
  }

  gl.useProgram(program);
  const keys = ["backdrop", "sceneSize", "paneOrigin", "paneSize", "radius", ...uniforms];
  const bindings = Object.fromEntries(keys.map(name => [name, gl.getUniformLocation(program, name)]));
  gl.uniform2f(bindings.sceneSize, width, height);
  gl.uniform1i(bindings.backdrop, 0);
  gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, width, height);
  for (const property of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) {
    gl.texParameteri(gl.TEXTURE_2D, property, gl.LINEAR);
  }
  for (const axis of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) {
    gl.texParameteri(gl.TEXTURE_2D, axis, gl.CLAMP_TO_EDGE);
  }

  const motion = document.querySelector("#motion");
  let frame = 0;
  let origin = 0;
  let elapsed = 0;
  function draw() {
    const angle = elapsed / 6000 * Math.PI * 2;
    const sway = Math.sin(angle);
    backdrop.fillStyle = "#0a101d";
    backdrop.fillRect(0, 0, width, height);
    for (const [x, y, color] of [[235 + 64 * sway, 304, "#2d3875"], [740, 283 + 65 * sway, "#17495c"]]) {
      const glow = backdrop.createRadialGradient(x, y, 0, x, y, 440);
      glow.addColorStop(0, color);
      glow.addColorStop(1, "transparent");
      backdrop.fillStyle = glow;
      backdrop.fillRect(0, 0, width, height);
    }
    const colors = ["#a88bff", "#78cfed", "#f2c295", "#8bded1"];
    for (let i = -5; i <= 15; i++) {
      const y = 115 + i * 23 + 28 * Math.sin(angle + i * .19);
      backdrop.strokeStyle = colors[(i + 8) % colors.length];
      backdrop.globalAlpha = i % 4 === 0 ? .76 : .40;
      backdrop.lineWidth = i % 4 === 0 ? 3 : 1.25;
      backdrop.beginPath();
      backdrop.moveTo(-10, y + 44);
      backdrop.bezierCurveTo(230, y - 95 * sway, 430, y - 100, 617, y + 10);
      backdrop.bezierCurveTo(755, y + 80, 890, y - 35 * sway, width + 10, y - 55);
      backdrop.stroke();
    }
    backdrop.globalAlpha = 1;

    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, gl.RGBA, gl.UNSIGNED_BYTE, background);
    gl.clear(gl.COLOR_BUFFER_BIT);
    const plates = panes();
    plates.forEach((pane, index) => {
      const { x, y, w, h, radius } = pane;
      gl.viewport(x, height - y - h, w, h);
      gl.uniform2f(bindings.paneOrigin, x, y);
      gl.uniform2f(bindings.paneSize, w, h);
      gl.uniform1f(bindings.radius, radius);
      setMaterial(gl, bindings, pane, index, angle);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
    });

    surface.drawImage(background, 0, 0);
    surface.drawImage(layer, 0, 0);
    surface.fillStyle = "#0a101dea";
    surface.fillRect(0, 0, width, 122);
    surface.fillRect(0, height - 66, width, 66);
    surface.fillStyle = "#f4f8ff";
    surface.font = "700 48px system-ui";
    surface.fillText(title, 42, 61);
    surface.fillStyle = "#b8cae7";
    surface.font = "650 14px system-ui";
    surface.fillText(subtitle, 45, 91);
    for (const pane of plates) {
      surface.fillStyle = "#0a101de8";
      surface.beginPath();
      surface.roundRect(pane.x + 13, pane.y + pane.h - 49, pane.w - 26, 36, 10);
      surface.fill();
      surface.fillStyle = "#f4f8ff";
      surface.font = "700 17px system-ui";
      surface.fillText(pane.title, pane.x + 24, pane.y + pane.h - 25);
    }
    surface.fillStyle = "#b8cae7";
    surface.font = "16px system-ui";
    const captions = plates.map(pane => pane.subtitle).filter(Boolean);
    surface.fillText(captions.length ? captions.join("    /    ") : caption, 44, height - 26);
  }

  function tick(time) {
    elapsed = time - origin;
    draw();
    frame = requestAnimationFrame(tick);
  }
  function setMotion(moving) {
    if (frame) cancelAnimationFrame(frame);
    frame = 0;
    motion.textContent = moving ? "Pause motion" : "Resume motion";
    if (moving) {
      origin = performance.now() - elapsed;
      frame = requestAnimationFrame(tick);
    }
  }
  motion.addEventListener("click", () => setMotion(!frame));
  layer.addEventListener("webglcontextlost", () => {
    setMotion(false);
    showFallback();
  });
  document.querySelector(".controls").hidden = false;
  draw();
  setMotion(!matchMedia("(prefers-reduced-motion: reduce)").matches);
  return { draw };
}
