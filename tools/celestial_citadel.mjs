#!/usr/bin/env node
// 《天穹圣殿 · 炽焰星环大教堂》 (Celestial Citadel) — Showcase blueprint generator for Field-Forge Metal GPU

const vec = (x, y, z) => [x, y, z];

const group = (id, children, opts = {}) => {
  const node = { children };
  if (id) node.id = id;
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.scale !== undefined) node.scale = opts.scale;
  if (opts.repeat) node.repeat = opts.repeat;
  if (opts.op) node.op = opts.op;
  return node;
};

const use = (defName, opts = {}) => {
  const node = { use: defName };
  if (opts.id) node.id = opts.id;
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.scale !== undefined) node.scale = opts.scale;
  if (opts.repeat) node.repeat = opts.repeat;
  return node;
};

const box = (size, mat, opts = {}) => {
  const node = { type: "box", size, mat };
  if (opts.rad !== undefined) node.rad = opts.rad;
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  if (opts.op) node.op = opts.op;
  return node;
};

const roof = (size, top, mat, opts = {}) => {
  const node = { type: "roof", size, top, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  return node;
};

const cyl = (r, height, mat, opts = {}) => {
  const node = { type: "cylinder", r, height, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  return node;
};

const cone = (base_center, height, r_base, r_tip, mat, opts = {}) => {
  const node = { type: "cone", base_center, height, r_base, r_tip, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  return node;
};

const sphere = (r, mat, opts = {}) => {
  const node = { type: "sphere", r, mat };
  if (opts.at) node.at = opts.at;
  if (opts.repeat) node.repeat = opts.repeat;
  return node;
};

const ellipsoid = (radii, mat, opts = {}) => {
  const node = { type: "ellipsoid", radii, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  return node;
};

const oct = (size, mat, opts = {}) => {
  const node = { type: "octahedron", size, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  return node;
};

const torus = (major_r, minor_r, mat, opts = {}) => {
  const node = { type: "torus", major_r, minor_r, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  return node;
};

const hex = (radius, half_height, mat, opts = {}) => {
  const node = { type: "hex_prism", radius, half_height, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  return node;
};

const tcap = (a, b, ra, rb, mat, opts = {}) => {
  const node = { type: "tapered_capsule", a, b, ra, rb, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  return node;
};

const tri = (a, b, c, half_thickness, mat, opts = {}) => {
  const node = { type: "membrane_tri", a, b, c, half_thickness, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  return node;
};

const cape = (anchor, drop_len, top_hw, bot_hw, mat, opts = {}) => ({
  type: "cape_sheet",
  anchor,
  drop_len,
  top_hw,
  bot_hw,
  z_curve_amp: opts.z_curve_amp ?? 0.24,
  wave_amp: opts.wave_amp ?? 0.08,
  wave_phase: opts.wave_phase ?? 0.4,
  mat,
});

const ring = (count, child, opts = {}) => ({
  repeat: { count, turn_deg: [0, 360 / count, 0] },
  children: [child],
  ...(opts.at ? { at: opts.at } : {}),
  ...(opts.rot_deg ? { rot_deg: opts.rot_deg } : {}),
  ...(opts.id ? { id: opts.id } : {}),
});

// ---------------------------------------------------------------------------
// 1. 10 Custom PBR Materials
// ---------------------------------------------------------------------------
const materials = {
  ivory_marble: {
    base: [0.95, 0.93, 0.90],
    rim: [1.0, 0.97, 0.90],
    roughness: 0.30,
    metallic: 0.04,
    specular_gain: 0.18,
    pattern: "marble_vein",
    pattern_scale: 1.6,
    pattern_amp: 0.11,
  },
  obsidian_stone: {
    base: [0.16, 0.17, 0.22],
    rim: [0.34, 0.38, 0.50],
    roughness: 0.72,
    metallic: 0.08,
    specular_gain: 0.12,
    pattern: "stone_grain",
    pattern_scale: 2.2,
    pattern_amp: 0.14,
  },
  midnight_slate: {
    base: [0.11, 0.15, 0.26],
    rim: [0.36, 0.50, 0.76],
    roughness: 0.46,
    metallic: 0.24,
    specular_gain: 0.24,
    pattern: "stone_grain",
    pattern_scale: 2.8,
    pattern_amp: 0.11,
  },
  royal_gold: {
    base: [0.95, 0.75, 0.26],
    rim: [1.0, 0.94, 0.64],
    roughness: 0.19,
    metallic: 0.86,
    specular_gain: 0.96,
    pattern: "metal_edge",
    pattern_scale: 3.0,
    pattern_amp: 0.12,
  },
  dark_iron: {
    base: [0.22, 0.24, 0.29],
    rim: [0.46, 0.52, 0.60],
    roughness: 0.36,
    metallic: 0.74,
    specular_gain: 0.82,
    pattern: "metal_edge",
    pattern_scale: 3.2,
    pattern_amp: 0.10,
  },
  crimson_banner: {
    base: [0.70, 0.11, 0.16],
    rim: [0.95, 0.34, 0.28],
    roughness: 0.78,
    metallic: 0.02,
    specular_gain: 0.08,
    pattern: "fabric_wave",
    pattern_scale: 3.4,
    pattern_amp: 0.16,
  },
  stained_amber: {
    base: [0.98, 0.68, 0.18],
    rim: [1.0, 0.90, 0.48],
    emissive: [1.15, 0.58, 0.12],
    roughness: 0.22,
    metallic: 0.10,
    specular_gain: 0.62,
    pattern: "crystal_band",
    pattern_scale: 2.6,
    pattern_amp: 0.18,
  },
  celestial_cyan: {
    base: [0.18, 0.86, 0.99],
    rim: [0.68, 0.97, 1.0],
    emissive: [0.24, 1.10, 1.40],
    roughness: 0.18,
    metallic: 0.12,
    specular_gain: 0.75,
    pattern: "crystal_band",
    pattern_scale: 2.4,
    pattern_amp: 0.20,
  },
  solar_core: {
    base: [1.0, 0.86, 0.38],
    rim: [1.0, 0.98, 0.82],
    emissive: [1.85, 1.28, 0.42],
    roughness: 0.15,
    metallic: 0.20,
    specular_gain: 0.88,
    pattern: "crack_glow",
    crack_col: [1.0, 0.96, 0.78],
    pattern_scale: 2.5,
    pattern_amp: 0.24,
  },
  angel_wing: {
    base: [0.96, 0.96, 0.99],
    rim: [0.80, 0.93, 1.0],
    emissive: [0.16, 0.22, 0.32],
    roughness: 0.28,
    metallic: 0.05,
    specular_gain: 0.22,
    pattern: "marble_vein",
    pattern_scale: 2.2,
    pattern_amp: 0.08,
  },
};

// ---------------------------------------------------------------------------
// 2. Reusable Defs (Brazier, Spire, Flying Buttress, Floating Obelisk)
// ---------------------------------------------------------------------------
const defs = {
  brazier: group(null, [
    hex(0.54, 0.12, "obsidian_stone", { at: [0, 0.12, 0] }),
    cyl(0.28, 0.72, "dark_iron", { at: [0, 0.56, 0] }),
    torus(0.42, 0.07, "royal_gold", { at: [0, 0.96, 0] }),
    cone([0, 0.92, 0], 0.38, 0.46, 0.26, "dark_iron"),
    torus(0.48, 0.05, "royal_gold", { at: [0, 1.28, 0] }),
    cone([0, 1.24, 0], 0.92, 0.32, 0.04, "stained_amber"),
    sphere(0.26, "solar_core", { at: [0, 1.38, 0] }),
  ]),

  // Gothic bell spire (base sits at local y = 0, pinnacle tip reaches y = 12.6)
  spire: group(null, [
    box([2.25, 0.70, 2.25], "obsidian_stone", { at: [0, 0.35, 0], rad: 0.05 }),
    box([1.92, 4.90, 1.92], "ivory_marble", { at: [0, 3.15, 0], rad: 0.06 }),
    // Four glowing lancet slits on the shaft
    box([0.46, 2.50, 2.04], "stained_amber", { at: [0, 3.50, 0], rad: 0.04 }),
    box([2.04, 2.50, 0.46], "stained_amber", { at: [0, 3.50, 0], rad: 0.04 }),
    // Corner vertical buttress pilasters
    box([0.36, 5.20, 0.36], "ivory_marble", { at: [-0.90, 3.25, -0.90], rad: 0.04 }),
    box([0.36, 5.20, 0.36], "ivory_marble", { at: [0.90, 3.25, -0.90], rad: 0.04 }),
    box([0.36, 5.20, 0.36], "ivory_marble", { at: [-0.90, 3.25, 0.90], rad: 0.04 }),
    box([0.36, 5.20, 0.36], "ivory_marble", { at: [0.90, 3.25, 0.90], rad: 0.04 }),
    // Golden gallery cornice
    box([2.36, 0.32, 2.36], "royal_gold", { at: [0, 5.76, 0], rad: 0.04 }),
    // Octagonal lantern belfry tier
    hex(0.92, 1.15, "ivory_marble", { at: [0, 7.05, 0] }),
    cyl(0.76, 1.45, "celestial_cyan", { at: [0, 7.05, 0] }),
    // 4 mini corner pinnacle spirelets
    cone([-0.92, 5.92, -0.92], 1.55, 0.22, 0.03, "royal_gold"),
    cone([0.92, 5.92, -0.92], 1.55, 0.22, 0.03, "royal_gold"),
    cone([-0.92, 5.92, 0.92], 1.55, 0.22, 0.03, "royal_gold"),
    cone([0.92, 5.92, 0.92], 1.55, 0.22, 0.03, "royal_gold"),
    // Main steep slate spire
    torus(0.96, 0.08, "royal_gold", { at: [0, 8.20, 0] }),
    cone([0, 8.20, 0], 3.85, 0.96, 0.05, "midnight_slate"),
    sphere(0.18, "royal_gold", { at: [0, 12.15, 0] }),
    box([0.10, 0.72, 0.10], "royal_gold", { at: [0, 12.50, 0] }),
    box([0.46, 0.10, 0.10], "royal_gold", { at: [0, 12.60, 0] }),
  ]),

  // Flying buttress bracing the nave: local origin at outer pier ground (pier is at x = 0, braces inward toward -X)
  buttress: group(null, [
    box([0.96, 0.65, 0.96], "obsidian_stone", { at: [0, 0.32, 0], rad: 0.05 }),
    box([0.74, 4.30, 0.74], "ivory_marble", { at: [0, 2.75, 0], rad: 0.04 }),
    box([0.88, 0.22, 0.88], "royal_gold", { at: [0, 4.95, 0], rad: 0.03 }),
    cone([0, 5.06, 0], 1.45, 0.38, 0.04, "ivory_marble"),
    sphere(0.11, "royal_gold", { at: [0, 6.55, 0] }),
    // Dual sweeping flyers angling inward (-X) to the nave clerestory wall
    tcap([0.05, 4.45, 0], [-1.75, 5.45, 0], 0.20, 0.18, "ivory_marble"),
    tcap([0.05, 3.10, 0], [-1.75, 4.15, 0], 0.22, 0.19, "ivory_marble"),
    box([0.18, 0.18, 0.44], "royal_gold", { at: [-0.85, 4.95, 0], rad: 0.03 }),
  ]),

  // Hovering perimeter rune obelisk
  obelisk: group(null, [
    cone([0, 0, 0], 1.25, 0.04, 0.56, "obsidian_stone"),
    hex(0.56, 0.95, "obsidian_stone", { at: [0, 2.20, 0] }),
    oct(0.48, "celestial_cyan", { at: [0, 3.45, 0] }),
    cone([0, 3.75, 0], 1.55, 0.44, 0.03, "ivory_marble"),
    torus(0.92, 0.07, "royal_gold", { at: [0, 2.35, 0], rot_deg: [22, 0, 16] }),
    torus(0.76, 0.05, "celestial_cyan", { at: [0, 1.45, 0], rot_deg: [-18, 0, -24] }),
    sphere(0.16, "solar_core", { at: [0, 5.42, 0] }),
  ]),
};

// ---------------------------------------------------------------------------
// 3. Helper: 6-Winged Seraph Monument Builder (at foreground plaza [0, 1.0, 7.6])
// ---------------------------------------------------------------------------
function buildWingPair(yAnchor, spanX, liftY, sweepZ, thick, wingMat, trimMat) {
  const wings = [];
  for (const dir of [-1, 1]) {
    // Structural golden pinion bone
    wings.push(
      tcap(
        [dir * 0.28, yAnchor, -0.18],
        [dir * spanX * 0.82, yAnchor + liftY * 0.85, sweepZ * 0.85],
        0.07,
        0.03,
        trimMat
      )
    );
    // Primary upper feather vane
    wings.push(
      tri(
        [dir * 0.26, yAnchor, -0.16],
        [dir * spanX, yAnchor + liftY, sweepZ],
        [dir * spanX * 0.65, yAnchor + liftY * 0.15, sweepZ * 0.65 - 0.18],
        thick,
        wingMat
      )
    );
    // Secondary trailing feather fan
    wings.push(
      tri(
        [dir * 0.24, yAnchor - 0.10, -0.18],
        [dir * spanX * 0.68, yAnchor + liftY * 0.18, sweepZ * 0.65 - 0.15],
        [dir * spanX * 0.42, yAnchor - 0.48, sweepZ * 0.40 - 0.24],
        thick * 0.9,
        wingMat
      )
    );
  }
  return wings;
}

function buildSeraphMonument() {
  const nodes = [
    // Stepped circular altar pedestal (y = 0..1.35 relative to [0, 1.0, 7.6])
    hex(2.15, 0.22, "obsidian_stone", { at: [0, 0.22, 0] }),
    cyl(1.75, 0.36, "ivory_marble", { at: [0, 0.62, 0] }),
    torus(1.78, 0.08, "royal_gold", { at: [0, 0.82, 0] }),
    cyl(1.38, 0.48, "ivory_marble", { at: [0, 1.06, 0] }),
    torus(1.40, 0.06, "royal_gold", { at: [0, 1.32, 0] }),

    // Flowing crimson sanctuary tabard draped down front of pedestal
    cape([0, 2.45, 0.26], 1.55, 0.34, 0.52, "crimson_banner", {
      z_curve_amp: 0.16,
      wave_amp: 0.05,
    }),

    // Seraph legs & greaves
    tcap([-0.24, 1.38, 0.04], [-0.20, 2.28, 0.02], 0.14, 0.16, "ivory_marble"),
    tcap([0.24, 1.38, 0.04], [0.20, 2.28, 0.02], 0.14, 0.16, "ivory_marble"),

    // Armored torso & golden breastplate
    box([0.74, 0.92, 0.46], "ivory_marble", { at: [0, 2.75, 0], rad: 0.10 }),
    box([0.56, 0.66, 0.52], "royal_gold", { at: [0, 2.82, 0.04], rad: 0.08 }),
    oct(0.24, "celestial_cyan", { at: [0, 2.86, 0.28] }),

    // Gothic pauldrons
    sphere(0.32, "ivory_marble", { at: [-0.54, 3.12, 0] }),
    sphere(0.32, "ivory_marble", { at: [0.54, 3.12, 0] }),
    torus(0.30, 0.06, "royal_gold", { at: [-0.56, 3.16, 0], rot_deg: [0, 0, -28] }),
    torus(0.30, 0.06, "royal_gold", { at: [0.56, 3.16, 0], rot_deg: [0, 0, 28] }),

    // Crested helm & sacred floating halo
    sphere(0.26, "ivory_marble", { at: [0, 3.55, 0.02] }),
    cone([0, 3.68, 0.02], 0.42, 0.14, 0.02, "royal_gold"),
    torus(0.46, 0.05, "solar_core", { at: [0, 4.18, -0.04], rot_deg: [18, 0, 0] }),

    // Arms gripping great upright radiant sword in front
    tcap([-0.54, 3.04, 0.02], [-0.18, 2.52, 0.58], 0.13, 0.10, "ivory_marble"),
    tcap([0.54, 3.04, 0.02], [0.18, 2.52, 0.58], 0.13, 0.10, "ivory_marble"),
    // Great Sword planted upright at z = 0.64
    cyl(0.05, 0.72, "royal_gold", { at: [0, 2.56, 0.64] }),
    box([0.92, 0.12, 0.14], "royal_gold", { at: [0, 2.24, 0.64], rad: 0.03 }),
    box([0.16, 1.58, 0.06], "solar_core", { at: [0, 1.46, 0.64], rad: 0.02 }),
    cone([0, 3.02, 0.64], 0.20, 0.12, 0.04, "royal_gold"),

    // 6-Winged Seraphic Pinions (3 stacked tiers)
    ...buildWingPair(3.26, 2.25, 1.35, -0.82, 0.045, "angel_wing", "royal_gold"),
    ...buildWingPair(2.94, 1.95, 0.42, -0.78, 0.040, "angel_wing", "royal_gold"),
    ...buildWingPair(2.60, 1.48, -0.46, -0.68, 0.036, "angel_wing", "royal_gold"),
  ];

  return group("seraph_monument", nodes, { at: [0, 1.0, 7.7], scale: 1.18 });
}

// ---------------------------------------------------------------------------
// 4. Scene Parts (11 Top-Level Named Parts)
// ---------------------------------------------------------------------------
const parts = [
  // 1) Floating jagged rock keel + glowing under-runes (all inverted cones anchored directly beneath y = 0)
  group("floating_base", [
    hex(11.4, 0.45, "obsidian_stone", { at: [0, -0.30, 0.4] }),
    // Main tapered basalt island belly (y = -4.2 to -0.2)
    cone([0, -4.2, 0.4], 4.0, 4.4, 10.6, "obsidian_stone"),
    // Deep central spire keel (y = -6.6 to -4.1)
    cone([0, -6.6, 0.4], 2.5, 0.35, 4.5, "obsidian_stone"),
    // Sculpted jagged sub-island rock clusters clinging tightly under the rim
    cone([-6.2, -3.5, 4.2], 3.3, 0.25, 2.8, "obsidian_stone"),
    cone([6.2, -3.6, 4.0], 3.4, 0.25, 2.9, "obsidian_stone"),
    cone([-5.8, -3.8, -4.4], 3.6, 0.28, 3.0, "obsidian_stone"),
    cone([5.8, -3.7, -4.2], 3.5, 0.26, 2.9, "obsidian_stone"),
    cone([0.0, -3.4, 6.8], 3.1, 0.24, 2.6, "obsidian_stone"),
    // Glowing cyan ley-line rings hugging the underside & keel tip
    torus(10.6, 0.14, "celestial_cyan", { at: [0, -0.45, 0.4] }),
    torus(5.6, 0.10, "royal_gold", { at: [0, -3.15, 0.4] }),
    oct(0.95, "celestial_cyan", { at: [0, -7.25, 0.4] }),
    torus(1.75, 0.08, "royal_gold", { at: [0, -7.25, 0.4], rot_deg: [24, 15, 0] }),
    // 8 crystal clusters anchored directly into the basalt belly skirt
    ring(
      8,
      cone([0, 0, 0], 1.85, 0.42, 0.04, "celestial_cyan", {
        at: [7.6, -1.35, 0],
        rot_deg: [0, 0, -138],
      }),
      { at: [0, 0, 0.4] }
    ),
  ]),

  // 2) Grand plaza terrace, sacred star inlay, perimeter colonnade & braziers
  group("grand_plaza", [
    box([21.6, 0.65, 19.6], "obsidian_stone", { at: [0, 0.32, 0.4], rad: 0.10 }),
    box([19.8, 0.45, 17.8], "ivory_marble", { at: [0, 0.78, 0.4], rad: 0.08 }),
    // Outer gold trim molding around plaza deck
    box([20.0, 0.14, 18.0], "royal_gold", { at: [0, 0.94, 0.4], rad: 0.03 }),
    box([19.4, 0.16, 17.4], "ivory_marble", { at: [0, 0.95, 0.4], rad: 0.03 }),
    // Crimson & gold processional carpet from stairs (z = 5.6) to seraph plinth (z = 9.4)
    box([3.20, 0.06, 4.60], "crimson_banner", { at: [0, 1.03, 7.2], rad: 0.02 }),
    box([3.52, 0.04, 4.70], "royal_gold", { at: [0, 1.01, 7.2], rad: 0.01 }),
    // Sacred golden star & cyan halo mosaic ring inlaid around the Seraph altar
    torus(3.25, 0.08, "royal_gold", { at: [0, 1.02, 7.7] }),
    torus(2.65, 0.05, "celestial_cyan", { at: [0, 1.02, 7.7] }),
    // Left and right plaza edge stone balustrade posts
    box([0.44, 0.82, 0.44], "ivory_marble", {
      at: [-9.2, 1.40, -6.2],
      rad: 0.04,
      repeat: { count: 7, step: [0, 0, 2.35] },
    }),
    box([0.44, 0.82, 0.44], "ivory_marble", {
      at: [9.2, 1.40, -6.2],
      rad: 0.04,
      repeat: { count: 7, step: [0, 0, 2.35] },
    }),
    box([0.50, 0.18, 14.8], "royal_gold", { at: [-9.2, 1.84, 0.85], rad: 0.03 }),
    box([0.50, 0.18, 14.8], "royal_gold", { at: [9.2, 1.84, 0.85], rad: 0.03 }),
    // Front plaza corner guardian lantern pillars
    box([0.85, 0.45, 0.85], "obsidian_stone", { at: [-8.6, 1.22, 8.2], rad: 0.04 }),
    box([0.85, 0.45, 0.85], "obsidian_stone", { at: [8.6, 1.22, 8.2], rad: 0.04 }),
    cyl(0.28, 2.25, "ivory_marble", { at: [-8.6, 2.55, 8.2] }),
    cyl(0.28, 2.25, "ivory_marble", { at: [8.6, 2.55, 8.2] }),
    oct(0.42, "celestial_cyan", { at: [-8.6, 4.00, 8.2] }),
    oct(0.42, "celestial_cyan", { at: [8.6, 4.00, 8.2] }),
    // 4 Ceremonial Fire Braziers flanking the forecourt
    use("brazier", { at: [-5.6, 1.0, 7.6] }),
    use("brazier", { at: [5.6, 1.0, 7.6] }),
    use("brazier", { at: [-5.6, 1.0, 4.2] }),
    use("brazier", { at: [5.6, 1.0, 4.2] }),
  ]),

  // 3) Grand ascending stairs + torch cheek walls
  group("grand_stairs", [
    // 6 wide marble steps rising from z = 5.8 (y = 1.0) to podium z = 3.3 (y = 2.2)
    box([6.6, 0.22, 2.9], "ivory_marble", { at: [0, 1.10, 4.55], rad: 0.04 }),
    box([6.4, 0.22, 2.4], "ivory_marble", { at: [0, 1.30, 4.30], rad: 0.04 }),
    box([6.2, 0.22, 1.9], "ivory_marble", { at: [0, 1.50, 4.05], rad: 0.04 }),
    box([6.0, 0.22, 1.4], "ivory_marble", { at: [0, 1.70, 3.80], rad: 0.04 }),
    box([5.8, 0.22, 0.9], "ivory_marble", { at: [0, 1.90, 3.55], rad: 0.04 }),
    box([5.6, 0.24, 0.55], "ivory_marble", { at: [0, 2.10, 3.32], rad: 0.04 }),
    // Cheek walls & golden guardian torch pillars
    box([0.75, 1.35, 3.2], "obsidian_stone", { at: [-3.55, 1.66, 4.45], rad: 0.05 }),
    box([0.75, 1.35, 3.2], "obsidian_stone", { at: [3.55, 1.66, 4.45], rad: 0.05 }),
    box([0.82, 0.14, 3.25], "royal_gold", { at: [-3.55, 2.38, 4.45], rad: 0.03 }),
    box([0.82, 0.14, 3.25], "royal_gold", { at: [3.55, 2.38, 4.45], rad: 0.03 }),
    cyl(0.24, 1.15, "ivory_marble", { at: [-3.55, 2.95, 5.75] }),
    cyl(0.24, 1.15, "ivory_marble", { at: [3.55, 2.95, 5.75] }),
    oct(0.32, "stained_amber", { at: [-3.55, 3.72, 5.75] }),
    oct(0.32, "stained_amber", { at: [3.55, 3.72, 5.75] }),
  ]),

  // 4) Cathedral Nave, Transept & Steep Gothic Slate Roofs
  group("cathedral_nave", [
    // Raised cathedral podium
    box([11.8, 1.25, 10.6], "obsidian_stone", { at: [0, 1.62, -1.7], rad: 0.06 }),
    box([11.4, 0.26, 10.2], "royal_gold", { at: [0, 2.26, -1.7], rad: 0.04 }),
    // Main nave body
    box([8.4, 5.6, 8.8], "ivory_marble", { at: [0, 5.15, -1.7], rad: 0.08 }),
    // Transept cross wings
    box([13.2, 5.1, 3.6], "ivory_marble", { at: [0, 4.90, -1.6], rad: 0.08 }),
    // Clerestory stained-glass arched bays along nave flanks & transepts
    box([8.62, 2.60, 0.72], "stained_amber", {
      at: [0, 5.45, -4.75],
      rad: 0.05,
      repeat: { count: 2, step: [0, 0, 1.15] },
    }),
    box([8.62, 2.60, 0.72], "stained_amber", {
      at: [0, 5.45, 0.85],
      rad: 0.05,
      repeat: { count: 2, step: [0, 0, 1.15] },
    }),
    // Transept end-wall glowing lancet trios
    box([13.4, 2.90, 0.48], "celestial_cyan", { at: [0, 5.10, -2.25], rad: 0.04 }),
    box([13.4, 3.20, 0.52], "stained_amber", { at: [0, 5.25, -1.60], rad: 0.04 }),
    box([13.4, 2.90, 0.48], "celestial_cyan", { at: [0, 5.10, -0.95], rad: 0.04 }),
    // Steep gothic slate pitched roofs + gold ridge cresting
    roof([8.9, 2.85, 9.0], [0.24, 8.95], "midnight_slate", { at: [0, 9.35, -1.7] }),
    box([0.28, 0.34, 9.0], "royal_gold", { at: [0, 10.85, -1.7], rad: 0.04 }),
    roof([13.5, 2.45, 4.0], [13.2, 0.22], "midnight_slate", { at: [0, 8.65, -1.6] }),
    box([13.4, 0.28, 0.24], "royal_gold", { at: [0, 9.95, -1.6], rad: 0.04 }),
    // Choir apse semi-cylindrical rear end (z = -6.2..-7.6)
    cyl(3.45, 5.40, "ivory_marble", { at: [0, 5.05, -6.1] }),
    cone([0, 7.75, -6.1], 2.85, 3.65, 0.08, "midnight_slate"),
    sphere(0.24, "royal_gold", { at: [0, 10.68, -6.1] }),
  ]),

  // 5) Flying Buttresses (4 pairs bracing left and right flanks clear of transept)
  group("flying_buttresses", [
    use("buttress", { at: [5.75, 1.0, -4.85] }),
    use("buttress", { at: [5.75, 1.0, -3.70] }),
    use("buttress", { at: [5.75, 1.0, 0.65] }),
    use("buttress", { at: [5.75, 1.0, 1.95] }),
    use("buttress", { at: [-5.75, 1.0, -4.85], rot_deg: [0, 180, 0] }),
    use("buttress", { at: [-5.75, 1.0, -3.70], rot_deg: [0, 180, 0] }),
    use("buttress", { at: [-5.75, 1.0, 0.65], rot_deg: [0, 180, 0] }),
    use("buttress", { at: [-5.75, 1.0, 1.95], rot_deg: [0, 180, 0] }),
  ]),

  // 6) West Facade: Deep Portal, Twin Crimson Banners, 12-Spoke Rose Window, Gable
  group("west_facade", [
    // Forward facade slab & pilasters
    box([7.8, 6.2, 0.95], "ivory_marble", { at: [0, 5.4, 2.75], rad: 0.06 }),
    box([0.65, 6.6, 1.25], "ivory_marble", { at: [-2.15, 5.5, 2.88], rad: 0.05 }),
    box([0.65, 6.6, 1.25], "ivory_marble", { at: [2.15, 5.5, 2.88], rad: 0.05 }),
    // Deep recessed portal & iron doors with gold cross reliefs
    box([2.70, 3.35, 0.45], "obsidian_stone", { at: [0, 3.92, 3.10], rad: 0.04 }),
    box([2.15, 3.05, 0.35], "dark_iron", { at: [0, 3.78, 3.20], rad: 0.03 }),
    box([0.14, 2.95, 0.42], "royal_gold", { at: [0, 3.78, 3.22], rad: 0.02 }),
    box([1.50, 0.14, 0.42], "royal_gold", { at: [0, 4.15, 3.22], rad: 0.02 }),
    // Portal arch gold crown
    torus(1.38, 0.13, "royal_gold", { at: [0, 5.05, 3.18], rot_deg: [90, 0, 0] }),
    // 12-Spoke Glowing Rose Window centered at [0, 7.15, 3.26]
    cyl(1.48, 0.18, "stained_amber", { at: [0, 7.15, 3.16], rot_deg: [90, 0, 0] }),
    torus(1.52, 0.14, "royal_gold", { at: [0, 7.15, 3.26], rot_deg: [90, 0, 0] }),
    torus(0.95, 0.07, "celestial_cyan", { at: [0, 7.15, 3.28], rot_deg: [90, 0, 0] }),
    torus(0.38, 0.07, "royal_gold", { at: [0, 7.15, 3.30], rot_deg: [90, 0, 0] }),
    sphere(0.24, "solar_core", { at: [0, 7.15, 3.32] }),
    group(
      "rose_spokes",
      [
        box([0.07, 1.44, 0.10], "royal_gold", { at: [0, 0.74, 0], rad: 0.01 }),
      ],
      {
        at: [0, 7.15, 3.28],
        repeat: { count: 12, turn_deg: [0, 0, 30] },
      }
    ),
    // Facade Gothic Gable & Golden Cross Finial
    roof([7.6, 2.8, 0.90], [0.22, 0.90], "ivory_marble", { at: [0, 9.90, 2.82] }),
    box([0.14, 1.05, 0.14], "royal_gold", { at: [0, 11.75, 2.82] }),
    box([0.62, 0.14, 0.14], "royal_gold", { at: [0, 11.92, 2.82] }),
    // Twin Crimson Banners mounted proud of the facade pilasters
    box([0.96, 0.16, 0.24], "royal_gold", { at: [-2.88, 7.65, 3.42], rad: 0.02 }),
    box([0.96, 0.16, 0.24], "royal_gold", { at: [2.88, 7.65, 3.42], rad: 0.02 }),
    cape([-2.88, 7.60, 3.55], 3.30, 0.40, 0.46, "crimson_banner", { z_curve_amp: 0.06, wave_phase: 0.2 }),
    cape([2.88, 7.60, 3.55], 3.30, 0.40, 0.46, "crimson_banner", { z_curve_amp: 0.06, wave_phase: 1.6 }),
  ]),

  // 7) 4 Corner Gothic Bell Spires
  group("corner_spires", [
    use("spire", { at: [-4.9, 2.2, 2.5] }),
    use("spire", { at: [4.9, 2.2, 2.5] }),
    use("spire", { at: [-4.9, 2.2, -5.8] }),
    use("spire", { at: [4.9, 2.2, -5.8] }),
  ]),

  // 8) Central Ribbed Dome & 16-Window Drum centered at [0, 9.5, -1.6]
  group("central_dome", [
    // Octagonal crossing transition collar
    hex(3.85, 0.65, "ivory_marble", { at: [0, 10.15, -1.6] }),
    torus(3.72, 0.14, "royal_gold", { at: [0, 10.82, -1.6] }),
    // Cylindrical drum with 16 arched stained-glass windows & marble colonnettes
    cyl(3.22, 2.35, "obsidian_stone", { at: [0, 12.00, -1.6] }),
    ring(
      16,
      box([0.62, 1.55, 0.22], "stained_amber", { at: [0, 0, 3.28], rad: 0.04 }),
      { at: [0, 12.00, -1.6] }
    ),
    ring(
      16,
      cyl(0.11, 1.85, "ivory_marble", { at: [0.58, 0, 3.34] }),
      { at: [0, 12.00, -1.6] }
    ),
    torus(3.45, 0.16, "royal_gold", { at: [0, 13.22, -1.6] }),
    // Main midnight-slate celestial dome + 12 golden meridian ribs
    ellipsoid([3.28, 3.65, 3.28], "midnight_slate", { at: [0, 13.28, -1.6] }),
    group(
      "dome_ribs",
      [torus(3.36, 0.08, "royal_gold", { rot_deg: [90, 0, 0] })],
      {
        at: [0, 13.28, -1.6],
        repeat: { count: 6, turn_deg: [0, 30, 0] },
      }
    ),
    // Crown cupola lantern + spirelet
    torus(1.05, 0.12, "royal_gold", { at: [0, 16.82, -1.6] }),
    cyl(0.86, 1.25, "celestial_cyan", { at: [0, 17.42, -1.6] }),
    ring(6, cyl(0.09, 1.35, "ivory_marble", { at: [0, 0, 0.90] }), {
      at: [0, 17.42, -1.6],
    }),
    cone([0, 18.02, -1.6], 1.75, 1.02, 0.06, "royal_gold"),
    sphere(0.16, "solar_core", { at: [0, 19.86, -1.6] }),
    box([0.10, 0.72, 0.10], "royal_gold", { at: [0, 20.22, -1.6] }),
    box([0.44, 0.10, 0.10], "royal_gold", { at: [0, 20.32, -1.6] }),
  ]),

  // 9) 3-Ring Tilted Celestial Armillary Halo + Solar Core hovering cleanly above dome
  group("celestial_halo", [
    // Radiant solar core hovering above cupola finial with clean sky gap at all angles
    sphere(0.94, "solar_core", { at: [0, 25.6, -1.6] }),
    oct(1.42, "royal_gold", { at: [0, 25.6, -1.6], rot_deg: [18, 25, 0] }),
    // Outer great golden armillary ring + 8 cyan star nodes
    group(
      "halo_outer",
      [
        torus(5.15, 0.14, "royal_gold"),
        ring(8, oct(0.32, "celestial_cyan", { at: [5.15, 0, 0] })),
      ],
      { at: [0, 25.6, -1.6], rot_deg: [24, 16, -18] }
    ),
    // Middle cyan energy ring
    torus(3.95, 0.10, "celestial_cyan", {
      at: [0, 25.6, -1.6],
      rot_deg: [-34, 40, 22],
    }),
    // Inner golden rune ring + 12 radial spikes
    group(
      "halo_inner",
      [
        torus(2.85, 0.11, "royal_gold"),
        ring(12, cone([2.85, 0, 0], 0.55, 0.10, 0.02, "royal_gold", { rot_deg: [0, 0, -90] })),
      ],
      { at: [0, 25.6, -1.6], rot_deg: [62, -22, 14] }
    ),
  ]),

  // 10) Foreground 6-Winged Seraph Guardian Monument
  buildSeraphMonument(),

  // 11) 4 Floating Rune Obelisks framing the celestial sky cleanly outside spire silhouettes
  group("floating_obelisks", [
    use("obelisk", { at: [-10.6, 5.2, 7.6] }),
    use("obelisk", { at: [10.6, 5.2, 7.6] }),
    use("obelisk", { at: [-11.0, 7.2, -6.2] }),
    use("obelisk", { at: [11.0, 7.2, -6.2] }),
  ]),
];

const scene = {
  version: "1.0",
  name: "celestial_citadel",
  materials,
  defs,
  parts,
};

process.stdout.write(JSON.stringify(scene, null, 2) + "\n");
