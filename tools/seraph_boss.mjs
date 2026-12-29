#!/usr/bin/env node
// 《九翼圣辉 · 炽天裁决者》 (9-Winged Seraph Boss) — Field-Forge Metal GPU Showcase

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

const box = (size, mat, opts = {}) => {
  const node = { type: "box", size, mat };
  if (opts.rad !== undefined) node.rad = opts.rad;
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  if (opts.op) node.op = opts.op;
  if (opts.k !== undefined) node.k = opts.k;
  return node;
};

const cyl = (r, height, mat, opts = {}) => {
  const node = { type: "cylinder", r, height, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  if (opts.op) node.op = opts.op;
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
  if (opts.op) node.op = opts.op;
  if (opts.k !== undefined) node.k = opts.k;
  return node;
};

const ellipsoid = (radii, mat, opts = {}) => {
  const node = { type: "ellipsoid", radii, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.repeat) node.repeat = opts.repeat;
  if (opts.op) node.op = opts.op;
  if (opts.k !== undefined) node.k = opts.k;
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
  return node;
};

const tcap = (a, b, ra, rb, mat, opts = {}) => {
  const node = { type: "tapered_capsule", a, b, ra, rb, mat };
  if (opts.at) node.at = opts.at;
  if (opts.rot_deg) node.rot_deg = opts.rot_deg;
  if (opts.op) node.op = opts.op;
  if (opts.k !== undefined) node.k = opts.k;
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
  z_curve_amp: opts.z_curve_amp ?? 0.16,
  wave_amp: opts.wave_amp ?? 0.06,
  wave_phase: opts.wave_phase ?? 0.3,
  mat,
});

// ---------------------------------------------------------------------------
// 1. 10 Custom PBR Materials (Holy Radiance Aesthetic)
// ---------------------------------------------------------------------------
const materials = {
  sacred_ivory: {
    base: [0.96, 0.94, 0.90],
    rim: [1.0, 0.97, 0.85],
    emissive: [0.06, 0.05, 0.03],
    roughness: 0.26,
    metallic: 0.14,
    specular_gain: 0.32,
    pattern: "marble_vein",
    pattern_scale: 1.8,
    pattern_amp: 0.10,
  },
  divine_gold: {
    base: [0.98, 0.78, 0.28],
    rim: [1.0, 0.96, 0.70],
    emissive: [0.18, 0.12, 0.02],
    roughness: 0.18,
    metallic: 0.88,
    specular_gain: 0.98,
    pattern: "metal_edge",
    pattern_scale: 3.0,
    pattern_amp: 0.12,
  },
  radiant_core: {
    base: [1.0, 0.96, 0.78],
    rim: [1.0, 1.0, 0.95],
    emissive: [2.10, 1.65, 0.68],
    roughness: 0.12,
    metallic: 0.10,
    specular_gain: 0.90,
    pattern: "crack_glow",
    crack_col: [1.0, 0.99, 0.90],
    pattern_scale: 2.6,
    pattern_amp: 0.24,
  },
  holy_feather: {
    base: [0.97, 0.95, 0.91],
    rim: [1.0, 0.95, 0.76],
    emissive: [0.10, 0.09, 0.06],
    roughness: 0.34,
    metallic: 0.04,
    specular_gain: 0.20,
    pattern: "marble_vein",
    pattern_scale: 2.2,
    pattern_amp: 0.08,
  },
  feather_glow: {
    base: [1.0, 0.90, 0.62],
    rim: [1.0, 0.98, 0.85],
    emissive: [0.58, 0.42, 0.14],
    roughness: 0.24,
    metallic: 0.14,
    specular_gain: 0.55,
    pattern: "crystal_band",
    pattern_scale: 2.5,
    pattern_amp: 0.16,
  },
  sanctuary_pearl: {
    base: [0.90, 0.84, 0.75],
    rim: [1.0, 0.94, 0.80],
    emissive: [0.05, 0.04, 0.02],
    roughness: 0.38,
    metallic: 0.05,
    specular_gain: 0.16,
    pattern: "fabric_wave",
    pattern_scale: 3.0,
    pattern_amp: 0.10,
  },
  celestial_aura: {
    base: [0.76, 0.96, 1.0],
    rim: [1.0, 1.0, 1.0],
    emissive: [0.62, 1.15, 1.45],
    roughness: 0.15,
    metallic: 0.10,
    specular_gain: 0.75,
    pattern: "crystal_band",
    pattern_scale: 2.4,
    pattern_amp: 0.20,
  },
  seraph_crimson: {
    base: [0.68, 0.09, 0.15],
    rim: [0.96, 0.35, 0.30],
    roughness: 0.76,
    metallic: 0.03,
    specular_gain: 0.10,
    pattern: "fabric_wave",
    pattern_scale: 3.4,
    pattern_amp: 0.16,
  },
  abyssal_underarmor: {
    base: [0.14, 0.12, 0.16],
    rim: [0.38, 0.34, 0.44],
    roughness: 0.46,
    metallic: 0.52,
    specular_gain: 0.45,
    pattern: "metal_edge",
    pattern_scale: 3.2,
    pattern_amp: 0.10,
  },
  holy_blade: {
    base: [1.0, 0.84, 0.38],
    rim: [1.0, 0.98, 0.84],
    emissive: [0.75, 0.52, 0.12],
    roughness: 0.14,
    metallic: 0.90,
    specular_gain: 1.0,
    pattern: "metal_edge",
    pattern_scale: 2.8,
    pattern_amp: 0.12,
  },
};

// ---------------------------------------------------------------------------
// 2. Wing Builder Helpers (4 Bilateral Pairs + 1 Zenith Crown Wing = 9 Wings)
// ---------------------------------------------------------------------------
const lerp = (a, b, t) => a + (b - a) * t;
const lerp3 = (p, q, t) => [lerp(p[0], q[0], t), lerp(p[1], q[1], t), lerp(p[2], q[2], t)];

/**
 * Build one arched multi-layered Seraph wing on side dir (-1 left, +1 right)
 */
function buildSideWing(dir, cfg) {
  const nodes = [];
  const p0 = [dir * cfg.root[0], cfg.root[1], cfg.root[2]];
  const p1 = [dir * cfg.elbow[0], cfg.elbow[1], cfg.elbow[2]];
  const p2 = [dir * cfg.wrist[0], cfg.wrist[1], cfg.wrist[2]];
  const p3 = [dir * cfg.tip[0], cfg.tip[1], cfg.tip[2]];

  // Sculpted golden leading-edge pinion bone & shoulder rosette
  nodes.push(sphere(cfg.boneR * 1.45, "divine_gold", { at: p0 }));
  nodes.push(tcap(p0, p1, cfg.boneR, cfg.boneR * 0.84, "divine_gold"));
  nodes.push(tcap(p1, p2, cfg.boneR * 0.84, cfg.boneR * 0.64, "divine_gold"));
  nodes.push(tcap(p2, p3, cfg.boneR * 0.62, cfg.boneR * 0.30, "divine_gold"));
  nodes.push(oct(cfg.boneR * 1.75, "radiant_core", { at: p1 }));
  nodes.push(oct(cfg.boneR * 1.55, "divine_gold", { at: p2 }));

  // Compute feather spine anchor points & tips
  const count = cfg.feathers;
  const spinePts = [];
  const midPts = [];
  const tips = [];

  for (let i = 0; i < count; i++) {
    // Stop feather anchors slightly before p3 (t in [0.06, 0.88]) so the outer falcon wingtip tapers cleanly to p3
    const t = lerp(0.06, 0.88, i / (count - 1));
    let sp;
    if (t < 0.34) {
      sp = lerp3(p0, p1, t / 0.34);
    } else if (t < 0.70) {
      sp = lerp3(p1, p2, (t - 0.34) / 0.36);
    } else {
      sp = lerp3(p2, p3, (t - 0.70) / 0.30);
    }

    const u = i / (count - 1);
    const outDirX = dir * lerp(cfg.fanX[0], cfg.fanX[1], u);
    const outDirY = lerp(cfg.fanY[0], cfg.fanY[1], u);
    const outDirZ = lerp(cfg.fanZ[0], cfg.fanZ[1], u);
    const fLen = cfg.fLen * (0.48 + 0.56 * Math.sin(Math.PI * (0.14 + 0.72 * u))) * (1.0 - 0.32 * u * u);

    const fTip = [
      sp[0] + outDirX * fLen,
      sp[1] + outDirY * fLen,
      sp[2] + outDirZ * fLen,
    ];
    const fMid = lerp3(sp, fTip, 0.56);
    spinePts.push(sp);
    midPts.push(fMid);
    tips.push(fTip);
  }

  // Final tapered outer primary tip blade hugging p2 -> p3 cleanly
  const outerBladeAnchor = lerp3(p2, p3, 0.45);
  const outerBladeInner = [
    lerp(p2[0], p3[0], 0.72) - dir * cfg.fWidth * 0.25,
    lerp(p2[1], p3[1], 0.72) - cfg.fWidth * 0.85,
    lerp(p2[2], p3[2], 0.72) - 0.04,
  ];
  nodes.push(tri(outerBladeAnchor, p3, outerBladeInner, cfg.thick, "feather_glow"));

  // 1) Continuous inner covert membrane sheet (eliminates all hollow bone gaps)
  for (let i = 0; i < count - 1; i++) {
    const a = spinePts[i];
    const b = spinePts[i + 1];
    const ma = midPts[i];
    const mb = midPts[i + 1];
    nodes.push(tri(a, b, mb, cfg.thick * 0.92, "sanctuary_pearl"));
    nodes.push(tri(a, mb, ma, cfg.thick * 0.92, "sanctuary_pearl"));
  }

  // 2) Broad overlapping primary flight feathers with true perpendicular quill width
  for (let i = 0; i < count; i++) {
    const sp = spinePts[i];
    const fTip = tips[i];
    const fMid = midPts[i];

    // True XY perpendicular to feather vector (fTip - sp) guarantees lush leaf shape at every angle
    const fdx = fTip[0] - sp[0];
    const fdy = fTip[1] - sp[1];
    const fl = Math.hypot(fdx, fdy) || 1;
    const px = -fdy / fl;
    const py = fdx / fl;
    const halfW = cfg.fWidth * (0.94 - 0.24 * (i / (count - 1)));

    const edgeA = [
      fMid[0] + px * halfW,
      fMid[1] + py * halfW,
      fMid[2] + 0.03,
    ];
    const edgeB = [
      fMid[0] - px * halfW,
      fMid[1] - py * halfW,
      fMid[2] - 0.03,
    ];

    const isOuterGlow = i >= count - 3;
    const fMat = isOuterGlow ? "feather_glow" : "holy_feather";

    nodes.push(tri(sp, edgeA, fTip, cfg.thick, fMat));
    nodes.push(tri(sp, fTip, edgeB, cfg.thick, fMat));
    // Recessed delicate gold feather shaft inside the blade
    nodes.push(tcap(sp, lerp3(sp, fTip, 0.55), 0.016, 0.007, "divine_gold"));
  }

  return nodes;
}

function buildWingPair(id, cfg) {
  return group(id, [...buildSideWing(-1, cfg), ...buildSideWing(1, cfg)]);
}

/**
 * Wing #9: Supreme upright central Zenith Crown Wing behind the head & halo
 */
function buildZenithWing9() {
  const base = [0, 5.55, -1.28];
  const nodes = [
    // Central golden spear-rachis & radiant heart crest
    sphere(0.24, "divine_gold", { at: base }),
    tcap(base, [0, 10.15, -1.35], 0.10, 0.03, "divine_gold"),
    cone([0, 0, 0], 0.85, 0.16, 0.01, "radiant_core", { at: [0, 10.05, -1.35] }),
    // Central towering vertical radiant feather plume
    tri([0, 6.20, -1.32], [-0.46, 8.35, -1.34], [0, 10.45, -1.36], 0.042, "feather_glow"),
    tri([0, 6.20, -1.32], [0, 10.45, -1.36], [0.46, 8.35, -1.34], 0.042, "feather_glow"),
  ];

  // Symmetrical crown fan of 4 feather pairs (8 fanned blades framing the 9th wing)
  const blades = [
    { x: 0.72, y: 9.75, w: 0.34, mat: "holy_feather" },
    { x: 1.18, y: 9.05, w: 0.34, mat: "feather_glow" },
    { x: 1.48, y: 8.20, w: 0.32, mat: "holy_feather" },
    { x: 1.42, y: 7.35, w: 0.28, mat: "sanctuary_pearl" },
  ];

  for (const dir of [-1, 1]) {
    for (let i = 0; i < blades.length; i++) {
      const b = blades[i];
      const anchor = [dir * 0.12, 5.75 + i * 0.22, -1.28 - i * 0.02];
      const tip = [dir * b.x, b.y, -1.35];
      const midA = [dir * b.x * 0.45, lerp(anchor[1], b.y, 0.52) + b.w, -1.30];
      const midB = [dir * b.x * 0.62, lerp(anchor[1], b.y, 0.44) - b.w * 0.7, -1.32];
      nodes.push(tcap(anchor, lerp3(anchor, tip, 0.75), 0.028, 0.010, "divine_gold"));
      nodes.push(tri(anchor, midA, tip, 0.036, b.mat));
      nodes.push(tri(anchor, tip, midB, 0.036, b.mat));
    }
  }

  return group("wing_9_zenith", nodes);
}

// ---------------------------------------------------------------------------
// 3. Arms, Judgment Greatsword, and Sacred Solar Orb
// ---------------------------------------------------------------------------
function buildArmsAndGreatsword() {
  // Right hand grips greatsword at [1.56, 3.88, 0.72] angled cleanly forward-right
  const sword = group(
    "judgment_greatsword",
    [
      // Crimson wrapped hilt & gold pommel
      cyl(0.06, 0.72, "seraph_crimson", { at: [0, -0.05, 0] }),
      sphere(0.13, "divine_gold", { at: [0, -0.45, 0] }),
      oct(0.16, "radiant_core", { at: [0, -0.58, 0] }),
      // Winged Cathedral Crossguard
      box([1.12, 0.16, 0.20], "divine_gold", { at: [0, 0.34, 0], rad: 0.04 }),
      tri([-0.32, 0.40, 0], [-0.88, 0.68, 0], [-0.46, 0.24, 0], 0.03, "divine_gold"),
      tri([0.32, 0.40, 0], [0.88, 0.68, 0], [0.46, 0.24, 0], 0.03, "divine_gold"),
      oct(0.22, "radiant_core", { at: [0, 0.35, 0.06] }),
      // Colossal tapered Judgment Greatsword Blade + radiant glowing fuller
      tcap([0, 0.42, 0], [0, 4.35, 0], 0.19, 0.035, "holy_blade"),
      box([0.34, 3.40, 0.07], "holy_blade", { at: [0, 2.15, 0], rad: 0.02 }),
      cone([0, 0, 0], 0.85, 0.18, 0.01, "holy_blade", { at: [0, 3.85, 0] }),
      tcap([0, 0.55, 0.045], [0, 3.65, 0.045], 0.042, 0.012, "radiant_core"),
      tcap([0, 0.55, -0.045], [0, 3.65, -0.045], 0.042, 0.012, "radiant_core"),
    ],
    { at: [1.56, 3.88, 0.72], rot_deg: [6, 0, -38] }
  );

  // Left hand cradles hovering Sacred Solar Orb above palm at [-1.62, 4.72, 0.92]
  const solarOrb = group(
    "sacred_solar_orb",
    [
      sphere(0.32, "radiant_core"),
      oct(0.46, "divine_gold", { rot_deg: [25, 30, 10] }),
      torus(0.60, 0.035, "divine_gold", { rot_deg: [32, 18, -22] }),
      torus(0.48, 0.025, "celestial_aura", { rot_deg: [-48, 22, 35] }),
    ],
    { at: [-1.62, 4.78, 0.96] }
  );

  return group("boss_arms_and_greatsword", [
    // Right arm (commanding sword grip)
    tcap([1.15, 5.10, 0.02], [1.46, 4.38, 0.25], 0.22, 0.18, "sacred_ivory"),
    sphere(0.20, "divine_gold", { at: [1.46, 4.38, 0.25] }),
    tcap([1.46, 4.38, 0.25], [1.56, 3.88, 0.72], 0.17, 0.15, "sacred_ivory"),
    sphere(0.18, "divine_gold", { at: [1.56, 3.88, 0.72] }),
    sword,

    // Left arm (raised benediction casting pose)
    tcap([-1.15, 5.10, 0.02], [-1.48, 4.46, 0.34], 0.22, 0.18, "sacred_ivory"),
    sphere(0.20, "divine_gold", { at: [-1.48, 4.46, 0.34] }),
    tcap([-1.48, 4.46, 0.34], [-1.62, 4.24, 0.94], 0.17, 0.15, "sacred_ivory"),
    sphere(0.18, "divine_gold", { at: [-1.62, 4.24, 0.94] }),
    solarOrb,
  ]);
}

// ---------------------------------------------------------------------------
// 4. All 11 Top-Level Named Parts
// ---------------------------------------------------------------------------
const parts = [
  // 1) Floating Sanctuary Sigil beneath the hovering Boss
  group("sacred_dais_aura", [
    torus(3.55, 0.08, "divine_gold", { at: [0, 0.25, 0.10] }),
    torus(2.50, 0.055, "celestial_aura", { at: [0, 0.35, 0.10] }),
    torus(1.45, 0.05, "radiant_core", { at: [0, 0.45, 0.10] }),
    // 8 radial light needles inlaid in the sanctuary ring
    group(
      "dais_needles",
      [
        cone([0, 0, 0], 1.15, 0.09, 0.01, "divine_gold", {
          at: [2.55, 0, 0],
          rot_deg: [0, 0, -90],
        }),
      ],
      { at: [0, 0.26, 0.10], repeat: { count: 8, turn_deg: [0, 45, 0] } }
    ),
    // 6 rising holy light crystals floating around the sanctuary perimeter
    group(
      "dais_crystals",
      [oct(0.24, "radiant_core", { at: [3.15, 0, 0] })],
      { at: [0, 0.95, 0.10], repeat: { count: 6, turn_deg: [0, 60, 0] } }
    ),
  ]),

  // 2) Levitating Armored Legs, Greaves, Crimson Tabard & Rear Mantle
  group("boss_legs_and_tabard", [
    // Pelvis & armored fauld
    box([1.18, 0.46, 0.68], "sacred_ivory", { at: [0, 3.65, 0], rad: 0.12 }),
    box([1.26, 0.16, 0.74], "divine_gold", { at: [0, 3.84, 0], rad: 0.04 }),
    // Hip tassets flaring outward
    box([0.46, 0.88, 0.56], "sacred_ivory", { at: [-0.74, 3.22, 0.04], rot_deg: [0, 0, -14], rad: 0.06 }),
    box([0.46, 0.88, 0.56], "sacred_ivory", { at: [0.74, 3.22, 0.04], rot_deg: [0, 0, 14], rad: 0.06 }),
    box([0.50, 0.14, 0.60], "divine_gold", { at: [-0.78, 2.86, 0.04], rot_deg: [0, 0, -14], rad: 0.03 }),
    box([0.50, 0.14, 0.60], "divine_gold", { at: [0.78, 2.86, 0.04], rot_deg: [0, 0, 14], rad: 0.03 }),

    // Left leg (extended commanding downward hover)
    tcap([-0.38, 3.55, 0.02], [-0.46, 2.48, 0.12], 0.24, 0.20, "abyssal_underarmor"),
    tcap([-0.46, 2.48, 0.12], [-0.52, 1.32, -0.02], 0.21, 0.16, "sacred_ivory"),
    oct(0.22, "divine_gold", { at: [-0.46, 2.48, 0.30] }),
    box([0.30, 0.20, 0.54], "sacred_ivory", { at: [-0.52, 1.24, 0.12], rot_deg: [18, 0, 0], rad: 0.06 }),

    // Right leg (raised knee airborne stance)
    tcap([0.38, 3.55, 0.02], [0.50, 2.75, 0.38], 0.24, 0.20, "abyssal_underarmor"),
    tcap([0.50, 2.75, 0.38], [0.46, 1.72, 0.06], 0.21, 0.16, "sacred_ivory"),
    oct(0.22, "divine_gold", { at: [0.50, 2.75, 0.56] }),
    box([0.30, 0.20, 0.54], "sacred_ivory", { at: [0.46, 1.62, 0.20], rot_deg: [24, 0, 0], rad: 0.06 }),

    // Twin Crimson Imperial Front Tabards cleanly framed between armored legs
    cape([-0.14, 3.68, 0.24], 2.15, 0.14, 0.22, "seraph_crimson", { z_curve_amp: 0.08, wave_phase: 0.2 }),
    cape([0.14, 3.68, 0.24], 2.15, 0.14, 0.22, "seraph_crimson", { z_curve_amp: 0.08, wave_phase: 1.4 }),
    // Golden cross emblems on front tabards
    box([0.07, 0.44, 0.05], "divine_gold", { at: [-0.15, 2.45, 0.34] }),
    box([0.22, 0.07, 0.05], "divine_gold", { at: [-0.15, 2.55, 0.34] }),
    box([0.07, 0.44, 0.05], "divine_gold", { at: [0.15, 2.45, 0.34] }),
    box([0.22, 0.07, 0.05], "divine_gold", { at: [0.15, 2.55, 0.34] }),
    // Sweeping Rear Crimson Sanctuary Mantle
    cape([0, 4.95, -0.34], 3.70, 0.62, 1.15, "seraph_crimson", { z_curve_amp: -0.22, wave_amp: 0.10 }),
  ]),

  // 3) Sculpted Torso Breastplate, Chest Sun-Star & Cathedral Pauldrons
  group("boss_torso_and_pauldrons", [
    // Dark segmented under-waist
    cyl(0.44, 0.95, "abyssal_underarmor", { at: [0, 4.25, 0] }),
    torus(0.46, 0.055, "divine_gold", { at: [0, 3.98, 0] }),
    torus(0.47, 0.055, "divine_gold", { at: [0, 4.22, 0] }),
    // Heroic smooth-blended ivory chest cuirass
    ellipsoid([0.78, 0.72, 0.52], "sacred_ivory", { at: [0, 4.92, 0.04] }),
    ellipsoid([0.62, 0.52, 0.46], "sacred_ivory", { at: [0, 5.15, 0.14], op: "smin", k: 0.14 }),
    // Gorget collar & golden chest trim
    torus(0.46, 0.09, "divine_gold", { at: [0, 5.56, 0.04], rot_deg: [8, 0, 0] }),
    // 8-Point Golden Chest Sun-Star Emblem + Radiant Core
    sphere(0.24, "radiant_core", { at: [0, 4.96, 0.56] }),
    torus(0.32, 0.055, "divine_gold", { at: [0, 4.96, 0.54], rot_deg: [90, 0, 0] }),
    group(
      "chest_star_rays",
      [
        cone([0, 0, 0], 0.44, 0.075, 0.01, "divine_gold", { at: [0, 0.24, 0] }),
      ],
      { at: [0, 4.96, 0.54], repeat: { count: 8, turn_deg: [0, 0, 45] } }
    ),

    // Oversized Gothic Cathedral Pauldrons (Left & Right)
    ...[-1, 1].flatMap((dir) => [
      ellipsoid([0.68, 0.58, 0.62], "sacred_ivory", { at: [dir * 1.12, 5.26, 0.02], rot_deg: [0, 0, dir * -18] }),
      torus(0.64, 0.085, "divine_gold", { at: [dir * 1.12, 5.22, 0.02], rot_deg: [12, 0, dir * -18] }),
      torus(0.56, 0.065, "divine_gold", { at: [dir * 1.12, 5.36, 0.02], rot_deg: [90, dir * 18, 0] }),
      // Towering cathedral shoulder spire crest
      cone([0, 0, 0], 0.72, 0.20, 0.02, "divine_gold", {
        at: [dir * 1.18, 5.72, 0.02],
        rot_deg: [0, 0, dir * -20],
      }),
      oct(0.22, "radiant_core", { at: [dir * 1.48, 5.42, 0.36] }),
    ]),
  ]),

  // 4) Noble Crested Seraphic Greathelm & Floating Spiked Halo
  group("boss_head_and_crown", [
    cyl(0.24, 0.42, "abyssal_underarmor", { at: [0, 5.68, 0] }),
    // Greathelm dome & angled faceplate
    ellipsoid([0.36, 0.44, 0.40], "sacred_ivory", { at: [0, 6.08, 0.04] }),
    box([0.46, 0.50, 0.24], "sacred_ivory", { at: [0, 5.98, 0.26], rad: 0.08 }),
    // Dark recessed T-visor & glowing radiant eyes
    box([0.36, 0.10, 0.14], "abyssal_underarmor", { at: [0, 6.06, 0.36], rad: 0.02 }),
    box([0.09, 0.32, 0.14], "abyssal_underarmor", { at: [0, 5.92, 0.36], rad: 0.02 }),
    sphere(0.055, "radiant_core", { at: [-0.11, 6.06, 0.41] }),
    sphere(0.055, "radiant_core", { at: [0.11, 6.06, 0.41] }),
    // Swept golden crest ridge & brow crown
    box([0.11, 0.46, 0.62], "divine_gold", { at: [0, 6.38, 0.02], rot_deg: [-16, 0, 0], rad: 0.03 }),
    cone([0, 0, 0], 0.56, 0.14, 0.02, "divine_gold", { at: [0, 6.46, 0.18], rot_deg: [-14, 0, 0] }),
    // Floating Spiked Seraph Halo hovering above the helm
    torus(0.76, 0.065, "divine_gold", { at: [0, 6.95, -0.04], rot_deg: [16, 0, 0] }),
    torus(0.62, 0.035, "radiant_core", { at: [0, 6.95, -0.04], rot_deg: [16, 0, 0] }),
    group(
      "head_halo_spikes",
      [
        cone([0, 0, 0], 0.42, 0.08, 0.01, "divine_gold", {
          at: [0.78, 0, 0],
          rot_deg: [0, 0, -90],
        }),
      ],
      { at: [0, 6.95, -0.04], rot_deg: [16, 0, 0], repeat: { count: 4, turn_deg: [0, 90, 0] } }
    ),
  ]),

  // 5) Right Judgment Greatsword + Left Sacred Solar Orb
  buildArmsAndGreatsword(),

  // 6) Wings #1 & #2: Massive Upper Archangel Pinions (sweeping falcon-arc tips)
  buildWingPair("wings_pair_1_upper", {
    root: [0.54, 5.50, -0.42],
    elbow: [2.25, 8.05, -0.78],
    wrist: [4.85, 9.15, -1.05],
    tip: [7.85, 8.20, -1.28],
    boneR: 0.13,
    feathers: 9,
    fLen: 2.15,
    fWidth: 0.54,
    thick: 0.042,
    fanX: [0.16, 0.54],
    fanY: [-0.96, -0.76],
    fanZ: [-0.14, -0.10],
  }),

  // 7) Wings #3 & #4: Broad Commanding Mid-Upper Pinions
  buildWingPair("wings_pair_2_midhigh", {
    root: [0.58, 4.98, -0.78],
    elbow: [2.15, 5.75, -1.12],
    wrist: [4.35, 6.00, -1.36],
    tip: [6.70, 5.15, -1.54],
    boneR: 0.115,
    feathers: 8,
    fLen: 1.75,
    fWidth: 0.46,
    thick: 0.038,
    fanX: [0.18, 0.55],
    fanY: [-0.94, -0.74],
    fanZ: [-0.14, -0.10],
  }),

  // 8) Wings #5 & #6: Sweeping Mid-Lower Pinions
  buildWingPair("wings_pair_3_midlow", {
    root: [0.52, 4.40, -1.06],
    elbow: [1.80, 4.05, -1.38],
    wrist: [3.35, 3.55, -1.58],
    tip: [4.95, 2.55, -1.74],
    boneR: 0.10,
    feathers: 7,
    fLen: 1.48,
    fWidth: 0.40,
    thick: 0.035,
    fanX: [0.22, 0.56],
    fanY: [-0.92, -0.72],
    fanZ: [-0.12, -0.08],
  }),

  // 9) Wings #7 & #8: Trailing Lower Guard Pinions
  buildWingPair("wings_pair_4_lower", {
    root: [0.42, 3.82, -1.26],
    elbow: [1.24, 3.00, -1.52],
    wrist: [2.10, 2.15, -1.70],
    tip: [3.10, 1.22, -1.84],
    boneR: 0.085,
    feathers: 6,
    fLen: 1.18,
    fWidth: 0.34,
    thick: 0.032,
    fanX: [0.24, 0.52],
    fanY: [-0.92, -0.74],
    fanZ: [-0.10, -0.06],
  }),

  // 10) Wing #9: Supreme Upright Central Zenith Crown Wing
  buildZenithWing9(),

  // 11) Grand Cathedral Sunburst Mandala Backdrop (clean sacred rings framing behind all 9 wings)
  group("holy_radiance_mandala", [
    torus(3.45, 0.11, "divine_gold", { at: [0, 5.55, -2.58], rot_deg: [90, 0, 0] }),
    torus(2.65, 0.075, "celestial_aura", { at: [0, 5.55, -2.58], rot_deg: [90, 0, 0] }),
    torus(1.80, 0.085, "divine_gold", { at: [0, 5.55, -2.58], rot_deg: [90, 0, 0] }),
    sphere(0.75, "radiant_core", { at: [0, 5.55, -2.58] }),
    // 12 Crisp Gold Sunburst Rays around the mandala perimeter
    group(
      "mandala_major_rays",
      [cone([0, 0, 0], 1.15, 0.14, 0.01, "divine_gold", { at: [0, 3.48, 0] })],
      { at: [0, 5.55, -2.58], rot_deg: [0, 0, 15], repeat: { count: 12, turn_deg: [0, 0, 30] } }
    ),
    // 8 Orbiting Luminous Star Motes framing outer silhouette
    group(
      "mandala_motes",
      [oct(0.24, "radiant_core", { at: [0, 4.75, 0] })],
      { at: [0, 5.55, -2.58], rot_deg: [0, 0, 22.5], repeat: { count: 8, turn_deg: [0, 0, 45] } }
    ),
  ]),
];

const scene = {
  version: "1.0",
  name: "seraph_boss",
  materials,
  parts,
};

process.stdout.write(JSON.stringify(scene, null, 2) + "\n");
