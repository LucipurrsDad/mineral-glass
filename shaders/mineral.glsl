// MineralGL core. The host supplies vec3 sampleMineralBackdrop(vec2 uv).
// Positions, pane dimensions and radius are in logical pixels, y down.
const int JADE = 0;
const int PATINA = 1;
const int SAPPHIRE = 2;
const int AMBER = 3;
const int LABRADORITE = 4;
const int OBSIDIAN = 5;
const int FLUORITE = 6;
const int AGATE = 7;
const int RUBY = 8;

// Shared gemstone optics. Keep this block in sync with OpalGL and Tahoe.
// Settings: grain size (0.5–1.5), size randomness, iridescence, inclusions.
float gemGrainSize(float seed, vec4 settings) {
  return clamp(settings.x, .5, 1.5) * (1. + .30 * settings.y * (2. * seed - 1.));
}

vec3 gemFleckFlash(float view, float seed, bool ruby) {
  float alignment = 1. - smoothstep(.035, .29, abs(view - (.79 * seed - .39)));
  vec3 low = ruby ? vec3(.31,.012,.028) : vec3(.037,.04,.29);
  vec3 high = ruby ? vec3(.57,.075,.18) : vec3(.036,.21,.44);
  return mix(low, high, smoothstep(-.45, .45, view + .26 * seed)) * alignment;
}

vec3 gemSeed(vec2 cell) {
  vec3 p = fract(mod(cell, 289.).xyx * vec3(.1031,.1030,.0973));
  p += dot(p, p.yxz + 33.33);
  return fract((p.xxy + p.yzz) * p.zyx);
}

vec4 gemInclusionPlane(vec2 point, float pixelWidth, float view, float amount,
                       float depth, vec3 tint) {
  vec2 grid = point / 38.;
  vec3 seed = gemSeed(floor(grid));
  if (seed.x >= amount * mix(.63, .38, depth)) return vec4(0.);
  vec3 shape = gemSeed(floor(grid) + vec2(37., 91.));
  vec2 offset = (fract(grid) - mix(vec2(.21), vec2(.79), seed.yz)) * 38.;
  float size = mix(1.2, 3.05, shape.x) * mix(1., .69, depth);
  float softness = .23 + .42 * depth + .54 * pixelWidth;
  float extent = 1.34 * size + softness;
  if (dot(offset, offset) > extent * extent) return vec4(0.);
  float angle = 6.2831853 * shape.y;
  vec2 axis = vec2(cos(angle), sin(angle));
  vec2 p = vec2(dot(offset, axis), dot(offset, vec2(-axis.y, axis.x))) / size;
  float distanceToChip;
  if (shape.z < .23) {
    distanceToChip = length(p) - .43; // mineral pinpoint
  } else if (shape.z > .89) {
    distanceToChip = max(abs(p.y) - .12 * (1. - .6 * p.x), abs(p.x) - 1.); // needle
  } else {
    distanceToChip = max(max(p.x - .62, -.85 - p.x),
      max(abs(dot(p, vec2(.35,.94)) + .13 * shape.x) - .44,
          abs(dot(p, vec2(.79,-.61))) - .62));
  }
  float coverage = 1. - smoothstep(-softness, softness, distanceToChip * size);
  float plane = depth + .14 * (shape.x - .5);
  float visibility = coverage * (1. - .49 * plane);
  float facing = view + .32 * axis.x - .72 * (shape.x - .5);
  float flash = (1. - smoothstep(.04, .27, abs(facing))) *
    smoothstep(-.24, .26, dot(p, vec2(.63,-.78)));
  return vec4(tint * visibility * (.083 + .47 * flash), .30 * visibility);
}

vec3 gemEmbeddedInclusions(vec3 color, vec2 local, float pixelWidth, float view,
                           float amount, vec3 tint) {
  if (amount <= 0.) return color;
  vec2 parallax = vec2(5. + 9. * view, -3.);
  vec4 near = gemInclusionPlane(local + .21 * parallax, pixelWidth, view, amount, .23, tint);
  vec4 far = gemInclusionPlane(mat2(.94,.34,-.34,.94) * (local + .78 * parallax) +
    vec2(41., 63.), pixelWidth, view, amount, .78, tint.zxy * .67 + tint * .33);
  return (color * (1. - far.a) + far.rgb) * (1. - near.a) + near.rgb;
}
// End shared gemstone optics.

struct MineralOptics {
  vec3 body;        // Substrate color in display space.
  vec3 absorption;  // Wavelength-dependent extinction.
  vec3 sheen;       // Reflecting interface in approximate linear light.
  float ior;
  float fill;
  float scatter;
  float bevel;
};

MineralOptics mineralOptics(int profile) {
  switch (profile) {
    case JADE: return MineralOptics(vec3(.75,.90,.79), vec3(.57,.28,.49),
      vec3(.75,1.,.87), 1.54,.79,.47,18.);
    case PATINA: return MineralOptics(vec3(.31,.23,.18), vec3(.58,1.27,1.64),
      vec3(1.,.48,.24), 1.53,.68,.24,14.);
    case SAPPHIRE: return MineralOptics(vec3(.07,.15,.35), vec3(2.45,1.55,.39),
      vec3(.43,.68,1.), 1.76,.55,.04,22.);
    case RUBY: return MineralOptics(vec3(.32,.034,.085), vec3(.37,2.55,1.97),
      vec3(1.,.47,.60), 1.76,.55,.04,22.);
    case AMBER: return MineralOptics(vec3(.55,.30,.10), vec3(.24,.86,2.53),
      vec3(1.,.79,.45), 1.54,.54,.095,18.);
    case LABRADORITE: return MineralOptics(vec3(.10,.17,.19), vec3(1.49,1.19,.92),
      vec3(.48,.92,1.), 1.56,.68,.16,17.);
    case FLUORITE: return MineralOptics(vec3(.77,.86,.87), vec3(.56,.35,.48),
      vec3(.88,.79,1.), 1.43,.66,.10,20.);
    case AGATE: return MineralOptics(vec3(.85,.73,.62), vec3(.35,.69,.95),
      vec3(1.,.79,.64), 1.54,.76,.33,14.);
    default: return MineralOptics(vec3(.065,.073,.087), vec3(2.02,1.86,1.65),
      vec3(.84,.90,1.), 1.49,.54,0.,12.); // Obsidian
  }
}

float mineralHash(vec2 cell) {
  vec3 p = fract(vec3(cell.xyx) * .1031);
  p += dot(p, p.yzx + 33.33);
  return fract((p.x + p.y) * p.z);
}

float mineralGrain(vec2 p) {
  vec2 cell = floor(p);
  vec2 f = fract(p);
  vec2 w = f * f * (3. - 2. * f);
  return mix(mix(mineralHash(cell), mineralHash(cell + vec2(1.,0.)), w.x),
    mix(mineralHash(cell + vec2(0.,1.)), mineralHash(cell + 1.), w.x), w.y);
}

const vec3 amberInclusionDefaults = vec3(1., 1., .72); // density, size, depth

struct AmberInclusion {
  vec3 transmission;
  vec3 scatter;
  vec2 bend;
};

float amberStroke(vec2 p, vec2 start, vec2 end, float root, float tip) {
  vec2 axis = end - start;
  float t = clamp(dot(p - start, axis) / dot(axis, axis), 0., 1.);
  return length(p - start - t * axis) - mix(root, tip, t);
}

float amberOval(vec2 p, vec2 radii) {
  return (length(p / radii) - 1.) * min(radii.x, radii.y);
}

float amberCoverage(float distance, float softness) {
  return 1. - smoothstep(-softness, softness, distance);
}

float amberTwig(vec2 p, float shape) {
  vec2 kink = vec2(-.25, .22 * (shape - .5));
  vec2 joint = vec2(.27, -.18 + .18 * shape);
  float branch = min(amberStroke(p, vec2(-.94,-.12), kink, .12, .09),
    min(amberStroke(p, kink, joint, .09, .065),
      amberStroke(p, joint, vec2(.94,.17), .065, .018)));
  if (shape > .37) {
    vec2 fork = vec2(.32,.39 + .16 * shape);
    branch = min(branch, min(amberStroke(p, kink, fork, .064, .044),
      amberStroke(p, fork, vec2(.59,.67), .044, .012)));
  }
  return branch;
}

float amberInsect(vec2 p, float shape) {
  float body = min(amberOval(p - vec2(.33,0.), vec2(.42,.23)),
    min(amberOval(p + vec2(.15,0.), vec2(.15,.19)),
        amberOval(p + vec2(.42,0.), vec2(.125,.137))));
  // Mirror the three articulated legs and one antenna. The slight skew
  // gives the two sides different silhouettes without changing their count.
  vec2 side = vec2(p.x + .23 * (shape - .5) * p.y, abs(p.y));
  float front = min(amberStroke(side, vec2(-.24,.075), vec2(-.49,.30), .043, .031),
                    amberStroke(side, vec2(-.49,.30), vec2(-.68,.53), .031, .013));
  float middle = min(amberStroke(side, vec2(-.11,.133), vec2(-.15,.40), .043, .032),
                     amberStroke(side, vec2(-.15,.40), vec2(.02,.66), .032, .015));
  float hind = min(amberStroke(side, vec2(.05,.14), vec2(.24,.40), .048, .035),
                   amberStroke(side, vec2(.24,.40), vec2(.56,.60), .035, .017));
  float antenna = min(amberStroke(side, vec2(-.48,.087), vec2(-.69,.21), .027, .021),
                      amberStroke(side, vec2(-.69,.21), vec2(-.95,.37), .021, .009));
  return min(body, min(min(front, middle), min(hind, antenna)));
}

float amberFragment(vec2 p, float shape) {
  // An intersection of asymmetric half planes gives a chipped convex polygon.
  float sides = max(p.x - .56, -.78 - p.x);
  float crowns = max(dot(p, vec2(-.36,.93)) - (.39 + .18 * shape),
                     dot(p, vec2(.22,-.97)) - .43);
  float cuts = max(dot(p, vec2(.71,.70)) - .46, dot(p, vec2(-.71,-.70)) - .52);
  return max(sides, max(crowns, cuts));
}

float amberLeaf(vec2 p, float shape) {
  p.y += .13 * p.x * p.x;
  float width = (.33 + .14 * shape) * (1. - p.x * p.x);
  // Uneven margins and a broken tip on one side.
  width *= .94 + .09 * sin(p.x * 23. + shape * 5.);
  return max(abs(p.y) - width, max(p.x - .83, -.90 - p.x + .36 * p.y));
}

AmberInclusion amberLayer(vec2 local, float pixelWidth, float viewAngle, vec3 settings,
                           bool deep) {
  AmberInclusion result = AmberInclusion(vec3(1.), vec3(0.), vec2(0.));
  float pitch = deep ? 88. : 104.;
  float layer = deep ? .78 : .23;
  // Parallax is tied to coordinates and view angle, never to backdrop motion.
  vec2 projected = local + vec2(8. + 15. * viewAngle, -7.) * layer * settings.z;
  if (deep) projected = mat2(.94,.34,-.34,.94) * projected + vec2(41.,63.);
  vec2 grid = projected / pitch;
  vec2 cell = floor(grid) + (deep ? vec2(21.,17.) : vec2(5.,11.));
  if (mineralHash(cell) >= min(.90, settings.x * (deep ? .35 : .43))) return result;

  float kind = mineralHash(cell + vec2(31.,7.));
  float shape = mineralHash(cell + vec2(14.,53.));
  float scaleSeed = mineralHash(cell + vec2(67.,8.));
  float baseSize = kind >= .957 ? mix(17., 22., scaleSeed) : mix(5.5, 12.5, scaleSeed);
  baseSize *= deep ? .78 : 1.;
  float size = baseSize * settings.y;
  float plane = .12 + settings.z * (layer + .13 * (scaleSeed - .5));
  float softness = (.32 + .90 * plane + .53 * pixelWidth) / size;
  // Reserve room for the maximum size so the jittered centers stay put as
  // inclusion size, anti-aliasing, or display scaling changes.
  float margin = (1.13 * baseSize * 1.55 + 4.) / pitch;
  vec2 jitter = vec2(mineralHash(cell + vec2(8.,24.)), mineralHash(cell + vec2(16.,4.)));
  vec2 origin = mix(vec2(margin), vec2(1. - margin), jitter);
  vec2 delta = (fract(grid) - origin) * (pitch / size);
  // Each inclusion fits within its own cell at the supported size range.
  // Reject surrounding pixels before the expensive shape work.
  float extent = 1.13 + 2. * softness;
  if (dot(delta, delta) > extent * extent) return result;
  float angle = 6.2831853 * mineralHash(cell + vec2(39.,16.));
  float c = cos(angle);
  float s = sin(angle);
  mat2 rotation = mat2(c,-s,s,c);
  vec2 p = rotation * delta;
  float visibility = exp(-1.37 * plane);
  vec3 tint = mix(vec3(.35,.24,.14), vec3(.58,.41,.22), plane);
  float mask;

  if (kind < .28) {
    vec2 axes = vec2(.58 + .29 * shape, .91 - .25 * shape);
    vec2 normal = p / axes;
    float r = length(normal);
    float edge = 1. - smoothstep(.025, .19 + softness, abs(r - 1.));
    float facing = dot(normal, normalize(rotation * vec2(-.54,-.84)));
    float glow = smoothstep(-.05, .9, facing);
    result.transmission -= visibility * edge * (1. - glow) * vec3(.31,.37,.39);
    result.scatter = visibility * edge * glow * vec3(.59,.35,.14);
    // Refract the same backdrop sampled by the surrounding resin.
    float lens = 1. - smoothstep(.72, 1. + softness, r);
    result.bend = -delta * size * .30 * lens * visibility;
    if (deep) result.bend = transpose(mat2(.94,.34,-.34,.94)) * result.bend;
    return result;
  }

  if (kind < .64) {
    if (shape > .68) {
      float fiber = min(amberStroke(p, vec2(-.90,.15), vec2(-.06,-.28), .06, .046),
                        amberStroke(p, vec2(-.06,-.28), vec2(.80,-.01), .046, .012));
      fiber = min(fiber, amberStroke(p, vec2(-.49,.40), vec2(.58,.14), .04, .012));
      mask = .68 * amberCoverage(fiber, softness);
    } else {
      mask = .79 * amberCoverage(amberLeaf(p, shape), softness);
      float vein = amberStroke(p, vec2(-.88,.0), vec2(.66,-.05), .047, .012);
      result.scatter = visibility * mask * amberCoverage(vein, softness) * vec3(.17,.092,.031);
    }
    tint = mix(vec3(.34,.33,.14), vec3(.61,.44,.22), shape);
  } else if (kind < .795) {
    mask = amberCoverage(amberTwig(p, shape), softness);
  } else if (kind < .957) {
    mask = amberCoverage(amberFragment(p, shape), softness) * mix(.50, .96, shape);
    float facet = smoothstep(-.16, .045, dot(p, vec2(.67,-.74)));
    tint = mix(vec3(.43,.58,.51), vec3(.67,.31,.14), shape);
    result.scatter = mask * visibility * facet * mix(vec3(.04,.079,.064), vec3(.27,.13,.037), shape);
  } else {
    mask = amberCoverage(amberInsect(p, shape), softness);
    tint = vec3(.19,.11,.063);
    if (shape > .40) {
      vec2 wing = vec2(p.x, abs(p.y)) - vec2(.19,.31);
      wing.y -= .49 * wing.x;
      float membrane = amberCoverage(amberOval(wing, vec2(.50,.21)), softness) * (1. - mask);
      result.scatter = membrane * visibility * vec3(.11,.081,.043);
      result.transmission -= membrane * visibility * vec3(.12,.16,.16);
    }
  }
  result.transmission *= mix(vec3(1.), tint, mask * visibility);
  return result;
}

vec3 mineralLinearSample(vec2 point, vec2 size) {
  vec3 c = sampleMineralBackdrop(clamp(point / size, 0., 1.));
  return c * c;
}

vec4 shadeMineral(vec2 local, vec2 halfBox, float radius, vec2 screen, vec2 backdropSize,
                  int profile, float refraction, float viewAngle, vec3 amberSettings,
                  vec4 gemstone, float transparency) {
  vec2 center = local - halfBox;
  vec2 q = abs(center) - halfBox + radius;
  vec2 corner = max(q, 0.);
  float edgeDistance = length(corner) + min(max(q.x, q.y), 0.) - radius;
  float aa = max(.18, fwidth(edgeDistance) * .55);
  float pixelWidth = max(fwidth(local.x), fwidth(local.y));
  float coverage = 1. - smoothstep(-aa, aa, edgeDistance);
  if (coverage <= 0.) return vec4(0.);

  MineralOptics optics = mineralOptics(profile);
  vec2 normal = dot(corner, corner) > .0001 ? normalize(corner)
    : (q.x > q.y ? vec2(1.,0.) : vec2(0.,1.));
  normal *= mix(vec2(-1.), vec2(1.), step(0., center));
  bool ruby = profile == RUBY;
  float edge = 1. - smoothstep(0., clamp(optics.bevel, 1., max(1., min(halfBox.x, halfBox.y))), -edgeDistance);
  float rim = 1. - smoothstep(.35, 1.8, -edgeDistance);
  vec2 p = local / 72.;
  vec2 broadScale = profile == AMBER ? vec2(.66,.86) : vec2(1.);
  float broad = mineralGrain(p * broadScale + vec2(8.,19.));
  float fine = mineralGrain(p * 2.6 + vec2(31.,6.));
  float depth = .76 + .49 * (.68 * broad + .32 * fine);
  vec2 flow = vec2(broad - .5, fine - .5);
  AmberInclusion inclusions = AmberInclusion(vec3(1.), vec3(0.), vec2(0.));
  if (profile == AMBER && amberSettings.x > 0.) {
    vec3 settings = clamp(amberSettings, vec3(0.,.5,0.), vec3(2.,1.55,1.));
    float angle = clamp(viewAngle, -1., 1.);
    AmberInclusion near = amberLayer(local, pixelWidth, angle, settings, false);
    AmberInclusion far = amberLayer(local, pixelWidth, angle, settings, true);
    inclusions = AmberInclusion(near.transmission * far.transmission,
      near.scatter + near.transmission * far.scatter, near.bend + far.bend);
  }
  float incidence = 1.44 * edge * (.75 + .25 * edge);
  float refractedAngle = asin(sin(incidence) / optics.ior);
  vec2 offset = normal * tan(incidence - refractedAngle) * (16. + 8. * depth) + flow * 5.;
  vec2 displaced = screen + max(0., refraction) * (offset + inclusions.bend);
  vec2 overhang = max(-displaced, displaced - backdropSize);
  vec2 lookup = mix(displaced, screen, smoothstep(0., 8., max(overhang.x, overhang.y)));
  vec3 direct = mineralLinearSample(lookup, backdropSize);
  vec3 rear = direct;
  if (optics.scatter > 0.) {
    vec2 d = vec2(4.2, 2.8) * depth;
    vec3 diffuse = .5 * (mineralLinearSample(lookup + d, backdropSize)
      + mineralLinearSample(lookup - d, backdropSize));
    rear = mix(direct, diffuse, optics.scatter);
  }

  vec3 body = optics.body;
  vec3 internal = vec3(0.);
  float fill = optics.fill;
  switch (profile) {
    case JADE: {
      float fibers = mineralGrain(vec2(p.x * 1.1 + .6 * broad, p.y * 7.5));
      float clouds = smoothstep(.21,.83,.71 * broad + .29 * fibers);
      body = mix(vec3(.62,.81,.68), vec3(.90,.97,.80), clouds);
      fill += .08 * clouds;
      break;
    }
    case PATINA: {
      float deposits = mineralGrain(p * 5. + fine);
      float oxide = smoothstep(.35,.64,.70 * broad + .30 * deposits);
      vec3 copper = mix(vec3(.42,.19,.105), vec3(.69,.37,.21), fine);
      vec3 verdigris = mix(vec3(.09,.35,.32), vec3(.24,.60,.49), deposits);
      body = mix(copper, verdigris, oxide);
      optics.sheen = mix(optics.sheen, vec3(.41,.80,.66), oxide * .62);
      fill += .17 * oxide;
      break;
    }
    case SAPPHIRE:
    case RUBY: {
      vec2 lattice = mat2(.94,.34,-.34,.94) * p * 1.52 + .85 * flow;
      vec2 cell = floor(lattice);
      vec2 seed = vec2(mineralHash(cell), mineralHash(cell + 23.));
      vec2 cut = abs((fract(lattice) - .5 - (seed - .5) * .25) * vec2(1.09,.88));
      float facet = max(cut.x, .64 * cut.x + .82 * cut.y);
      float grain = gemGrainSize(seed.y, gemstone);
      float inclusion = (1. - smoothstep(.14 * grain, min(.37, .31 * grain), facet)) *
        smoothstep(.25,.77,seed.x);
      float zoning = .5 + .5 * cos(9. * dot(p,vec2(.54,-.61)) + 1.5 * broad);
      body = mix(ruby ? vec3(.23,.018,.060) : vec3(.055,.14,.36),
                 ruby ? vec3(.68,.068,.13) : vec3(.12,.31,.64),
                 .38 * zoning + .62 * inclusion);
      internal = (ruby ? vec3(.36,.013,.042) : vec3(.018,.064,.39)) * inclusion * fine;
      if (gemstone.z > 0.) {
        float view = viewAngle + .33 * normal.x * edge + .16 * center.x / max(halfBox.x, 1.);
        internal += gemFleckFlash(view, seed.y, ruby) * inclusion * gemstone.z * .28;
      }
      break;
    }
    case AMBER: {
      float ribbons = mineralGrain(vec2(.72 * p.x + .36 * fine, 1.35 * p.y + .25 * p.x));
      float swirls = smoothstep(.12,.88,.72 * broad + .28 * ribbons);
      body = mix(vec3(.60,.28,.075), vec3(.92,.60,.16), swirls);
      body = mix(body, vec3(1.,.78,.28), .54 * smoothstep(.49,.90,swirls));
      optics.absorption = mix(vec3(.34,.95,2.45), vec3(.12,.54,1.71), swirls);
      fill -= .12 * swirls;
      break;
    }
    case LABRADORITE: {
      float groove = mineralGrain(vec2(p.x * 3.4 + p.y * 1.8, p.y * 6.2));
      float lamellae = smoothstep(.33,.67,.67 * broad + .33 * groove);
      float angle = viewAngle + .41 * normal.x * edge + .14 * (fine - .5);
      float flash = 1. - smoothstep(.055,.31,abs(angle - (.42 * broad - .19)));
      vec3 color = mix(vec3(.015,.22,.58), vec3(.015,.55,.34), smoothstep(.17,.65, fine));
      color = mix(color, vec3(.63,.38,.025), .56 * smoothstep(.64,.91,groove));
      internal = color * lamellae * flash * .69;
      break;
    }
    case OBSIDIAN: {
      float flowLine = pow(.5 + .5 * sin(5. * p.y + 3.3 * broad + 1.7 * p.x), 6.);
      body += vec3(.08,.075,.07) * flowLine * fine;
      break;
    }
    case FLUORITE: {
      float layers = fract(.61 * p.x - 1.4 * p.y + .24 * broad);
      float stratum = smoothstep(.12,.29,layers) * (1. - smoothstep(.63,.87,layers));
      vec3 pale = mix(vec3(.69,.84,.96), vec3(.86,.96,.76), fine);
      body = mix(pale, vec3(.81,.69,.93), stratum * .88);
      fill -= .14 * (1. - stratum);
      break;
    }
    case AGATE: {
      vec2 origin = vec2(1.7,-.75);
      float ring = length((p - origin) * vec2(.72,1.12)) + .19 * broad + .07 * fine;
      float rings = .5 + .5 * cos(23. * ring);
      float hairline = pow(.5 + .5 * cos(46. * ring + .54), 9.);
      body = mix(vec3(.76,.57,.38), vec3(.94,.89,.82), smoothstep(.19,.83,rings));
      body += .05 * hairline;
      fill -= .20 * (1. - rings);
      break;
    }
  }

  vec3 lightWeights = vec3(.2126,.7152,.0722);
  float illumination = dot(rear, lightWeights);
  vec3 color = body * body * (fill + .19 * illumination) +
    rear * exp(-optics.absorption * depth) * (1. - fill);
  color += internal * (.61 + .39 * illumination);
  if (profile == SAPPHIRE || ruby) {
    color = gemEmbeddedInclusions(color, local, pixelWidth, viewAngle + .33 * normal.x * edge,
      gemstone.w, ruby ? vec3(.85,.15,.31) : vec3(.14,.37,.87));
  }
  if (profile == AMBER) {
    color = color * inclusions.transmission + inclusions.scatter * (.59 + .41 * illumination);
  }
  float f0 = (optics.ior - 1.) / (optics.ior + 1.);
  float fresnel = mix(f0 * f0, 1., pow(1. - cos(incidence), 5.));
  float key = max(0., dot(normal, vec2(-.54,-.84)));
  color += optics.sheen * (.22 + .78 * key * key)
    * (.35 * fresnel * edge + (.34 + .50 * fresnel) * rim);

  bool pale = profile == JADE || profile == FLUORITE || profile == AGATE;
  float lum = dot(color, lightWeights);
  float floorLight = pale ? .36 : .008;
  color += max(0., floorLight - lum);
  lum = max(lum, floorLight);
  if (profile == AMBER) {
    // Compress the resin's luminance gradually, preserving variation in the
    // gold while keeping the interior dark enough for white UI text.
    float excess = max(0., lum - .105);
    float compressed = min(lum, .105) + (.096 + .34 * rim) * (1. - exp(-7.5 * excess));
    color *= min(1., compressed / lum);
  } else {
    float ceiling = pale ? 1. : .155 + .31 * rim;
    color *= min(1., ceiling / lum);
  }
  return vec4(sqrt(clamp(color, 0., 1.)), coverage * (ruby ? 1. - clamp(transparency, 0., 1.) : 1.));
}

vec4 shadeMineral(vec2 local, vec2 halfBox, float radius, vec2 screen, vec2 backdropSize,
                  int profile, float refraction, float viewAngle, vec3 amberSettings) {
  vec4 gemstone = profile == RUBY ? vec4(1., .25, .35, .44) : vec4(1., 0., 0., 0.);
  return shadeMineral(local, halfBox, radius, screen, backdropSize, profile, refraction,
    viewAngle, amberSettings, gemstone, 0.);
}

vec4 shadeMineral(vec2 local, vec2 halfBox, float radius, vec2 screen, vec2 backdropSize,
                  int profile, float refraction, float viewAngle) {
  return shadeMineral(local, halfBox, radius, screen, backdropSize, profile, refraction,
    viewAngle, amberInclusionDefaults);
}
