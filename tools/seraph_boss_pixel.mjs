#!/usr/bin/env node
// 《九翼圣辉 · 像素版炽天裁决者》 (Pixel-Art 9-Winged Seraph Boss)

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

const cape = (anchor, drop_len, top_hw, bot_hw, mat, opts = {}) => ({
  type: "cape_sheet",
  anchor,
  drop_len,
  top_hw,
  bot_hw,
  z_curve_amp: opts.z_curve_amp ?? 0.14,
  wave_amp: opts.wave_amp ?? 0.05,
  wave_phase: opts.wave_phase ?? 0.3,
  mat,
});

// ---------------------------------------------------------------------------
// 1. 9 Pixel-Art Hue-Shifted Custom PBR Materials
// ---------------------------------------------------------------------------
const materials = {
  ivory_plate: {
    base: [0.92, 0.87, 0.78],
    rim: [1.0, 0.96, 0.82],
    roughness: 0.28,
    metallic: 0.14,
    specular_gain: 0.34,
    pattern: "marble_vein",
    pattern_scale: 1.8,
    pattern_amp: 0.10,
  },
  burnished_gold: {
    base: [0.95, 0.70, 0.18],
    rim: [1.0, 0.95, 0.60],
    emissive: [0.14, 0.08, 0.01],
    roughness: 0.18,
    metallic: 0.88,
    specular_gain: 0.98,
    pattern: "metal_edge",
    pattern_scale: 3.0,
    pattern_amp: 0.12,
  },
  holy_radiance: {
    base: [1.0, 0.94, 0.68],
    rim: [1.0, 1.0, 0.92],
    emissive: [1.85, 1.35, 0.42],
    roughness: 0.12,
    metallic: 0.10,
    specular_gain: 0.90,
    pattern: "crack_glow",
    crack_col: [1.0, 0.98, 0.85],
    pattern_scale: 2.5,
    pattern_amp: 0.22,
  },
  wing_outer: {
    base: [0.98, 0.95, 0.88],
    rim: [1.0, 0.98, 0.86],
    emissive: [0.16, 0.13, 0.06],
    roughness: 0.30,
    metallic: 0.04,
    specular_gain: 0.24,
    pattern: "marble_vein",
    pattern_scale: 2.0,
    pattern_amp: 0.08,
  },
  wing_mid: {
    base: [0.86, 0.78, 0.66],
    rim: [0.98, 0.90, 0.72],
    roughness: 0.38,
    metallic: 0.05,
    specular_gain: 0.18,
    pattern: "fabric_wave",
    pattern_scale: 2.6,
    pattern_amp: 0.10,
  },
  wing_shadow: {
    base: [0.54, 0.46, 0.56],
    rim: [0.76, 0.68, 0.78],
    roughness: 0.48,
    metallic: 0.06,
    specular_gain: 0.12,
    pattern: "fabric_wave",
    pattern_scale: 2.8,
    pattern_amp: 0.10,
  },
  imperial_crimson: {
    base: [0.64, 0.09, 0.16],
    rim: [0.96, 0.36, 0.28],
    roughness: 0.76,
    metallic: 0.03,
    specular_gain: 0.10,
    pattern: "fabric_wave",
    pattern_scale: 3.2,
    pattern_amp: 0.14,
  },
  twilight_steel: {
    base: [0.14, 0.12, 0.20],
    rim: [0.42, 0.38, 0.56],
    roughness: 0.46,
    metallic: 0.52,
    specular_gain: 0.45,
    pattern: "metal_edge",
    pattern_scale: 3.0,
    pattern_amp: 0.10,
  },
  azure_glory: {
    base: [0.26, 0.78, 0.98],
    rim: [0.85, 0.98, 1.0],
    emissive: [0.35, 0.95, 1.30],
    roughness: 0.15,
    metallic: 0.10,
    specular_gain: 0.75,
    pattern: "crystal_band",
    pattern_scale: 2.4,
    pattern_amp: 0.18,
  },
};

// ---------------------------------------------------------------------------
// 2. Sculpted Rounded-Plumage 9-Wing Builders (Zero Flat Triangles!)
// ---------------------------------------------------------------------------
const lerp = (a, b, t) => a + (b - a) * t;
const lerp3 = (p, q, t) => [lerp(p[0], q[0], t), lerp(p[1], q[1], t), lerp(p[2], q[2], t)];

function evalArch(p0, p1, p2, p3, t) {
  if (t < 0.34) return lerp3(p0, p1, t / 0.34);
  if (t < 0.70) return lerp3(p1, p2, (t - 0.34) / 0.36);
  return lerp3(p2, p3, (t - 0.70) / 0.30);
}

/**
 * Build one lush, rounded-plume wing using 3 layered rows of overlapping tapered_capsules:
 *  - wing_shadow (deep hue-shifted under-coverts in rear)
 *  - wing_mid    (warm champagne mid-coverts)
 *  - wing_outer  (luminous cream-white primary feathers + holy_radiance outer tip plumes)
 */
function buildSculptedWing(dir, cfg) {
  const nodes = [];
  const p0 = [dir * cfg.root[0], cfg.root[1], cfg.root[2]];
  const p1 = [dir * cfg.elbow[0], cfg.elbow[1], cfg.elbow[2]];
  const p2 = [dir * cfg.wrist[0], cfg.wrist[1], cfg.wrist[2]];
  const p3 = [dir * cfg.tip[0], cfg.tip[1], cfg.tip[2]];

  // Bold sculpted burnished gold wing-arm skeleton & shoulder filigree joint
  nodes.push(sphere(cfg.boneR * 1.45, "burnished_gold", { at: p0 }));
  nodes.push(tcap(p0, p1, cfg.boneR, cfg.boneR * 0.85, "burnished_gold"));
  nodes.push(tcap(p1, p2, cfg.boneR * 0.85, cfg.boneR * 0.68, "burnished_gold"));
  nodes.push(tcap(p2, p3, cfg.boneR * 0.66, cfg.boneR * 0.34, "burnished_gold"));
  nodes.push(oct(cfg.boneR * 1.75, "holy_radiance", { at: p1 }));

  // Outer sculpted leading-edge tip feather hugging p2->p3
  nodes.push(
    tcap(
      lerp3(p2, p3, 0.25),
      [p3[0] + dir * 0.35, p3[1] - 0.25, p3[2] - 0.05],
      cfg.rPrimary * 0.92,
      cfg.rPrimary * 0.28,
      "holy_radiance"
    )
  );

  const emitLayer = (count, lenScale, rBase, zBias, matFn, xRange, yRange, useSmin) => {
    for (let i = 0; i < count; i++) {
      const u = count === 1 ? 0.5 : i / (count - 1);
      const t = lerp(0.06, 0.90, u);
      const sp = evalArch(p0, p1, p2, p3, t);
      const dx = dir * lerp(xRange[0], xRange[1], u);
      const dy = lerp(yRange[0], yRange[1], u);
      const dz = lerp(cfg.fanZ[0], cfg.fanZ[1], u);
      const fLen =
        cfg.fLen *
        lenScale *
        (0.56 + 0.50 * Math.sin(Math.PI * (0.14 + 0.72 * u))) *
        (1.0 - 0.18 * u * u);

      const tipPt = [
        sp[0] + dx * fLen,
        sp[1] + dy * fLen,
        sp[2] + dz * fLen + zBias,
      ];
      const basePt = [sp[0], sp[1], sp[2] + zBias];
      const radA = rBase * (1.04 - 0.16 * u);
      const radB = radA * 0.48;
      const opts = useSmin && i > 0 ? { op: "smin", k: 0.16 } : {};
      nodes.push(tcap(basePt, tipPt, radA, radB, matFn(u, i), opts));
    }
  };

  // Layer 1 (Back/Under): lush smooth-blended twilight-lavender under-covert web
  emitLayer(
    cfg.shadows,
    0.84,
    cfg.rPrimary * 1.15,
    -0.14,
    () => "wing_shadow",
    [cfg.fanX[0] * 0.92, cfg.fanX[1] * 0.96],
    [cfg.fanY[0], cfg.fanY[1]],
    true
  );

  // Layer 2 (Middle): warm champagne-gold covert plumage overlapping upper root smoothly
  emitLayer(
    cfg.mids,
    0.64,
    cfg.rPrimary * 1.18,
    0.09,
    () => "wing_mid",
    [cfg.fanX[0] * 1.02, cfg.fanX[1]],
    [cfg.fanY[0] * 0.96, cfg.fanY[1] * 0.94],
    true
  );

  // Layer 3 (Primary): lush wide overlapping cream-white & golden-tipped flight feathers
  emitLayer(
    cfg.primaries,
    1.0,
    cfg.rPrimary,
    0.0,
    (u, i) => (i >= cfg.primaries - 2 ? "holy_radiance" : "wing_outer"),
    cfg.fanX,
    cfg.fanY,
    true
  );

  return nodes;
}

function buildPixelWingPair(id, cfg) {
  return group(id, [...buildSculptedWing(-1, cfg), ...buildSculptedWing(1, cfg)]);
}

/**
 * Wing #9: Sculpted Vertical Zenith Crown Wing behind the helm & halo
 */
function buildPixelZenithWing9() {
  const base = [0, 5.45, -1.16];
  const nodes = [
    sphere(0.26, "burnished_gold", { at: base }),
    tcap(base, [0, 9.75, -1.24], 0.12, 0.04, "burnished_gold"),
    // Solid smooth-blended core plumage shield + tall central golden-white spear plume
    ellipsoid([0.92, 1.55, 0.24], "wing_mid", { at: [0, 7.25, -1.22] }),
    tcap([0, 5.75, -1.20], [0, 10.15, -1.26], 0.42, 0.14, "holy_radiance", { op: "smin", k: 0.16 }),
    tcap([-0.14, 5.65, -1.34], [-0.95, 8.85, -1.36], 0.36, 0.14, "wing_shadow", { op: "smin", k: 0.18 }),
    tcap([0.14, 5.65, -1.34], [0.95, 8.85, -1.36], 0.36, 0.14, "wing_shadow", { op: "smin", k: 0.18 }),
    tcap([-0.20, 5.55, -1.34], [-1.35, 7.65, -1.36], 0.34, 0.14, "wing_shadow", { op: "smin", k: 0.18 }),
    tcap([0.20, 5.55, -1.34], [1.35, 7.65, -1.36], 0.34, 0.14, "wing_shadow", { op: "smin", k: 0.18 }),
  ];

  // Symmetrical lush smooth-blended crown plumes framing center spear
  const pairs = [
    { x0: 0.14, y0: 5.75, x1: 0.56, y1: 9.45, ra: 0.35, z: -1.20, mat: "wing_outer" },
    { x0: 0.18, y0: 5.65, x1: 0.96, y1: 8.75, ra: 0.33, z: -1.22, mat: "holy_radiance" },
    { x0: 0.22, y0: 5.55, x1: 1.28, y1: 7.90, ra: 0.31, z: -1.24, mat: "wing_outer" },
    { x0: 0.20, y0: 5.48, x1: 1.24, y1: 7.05, ra: 0.29, z: -1.16, mat: "wing_mid" },
  ];

  for (const dir of [-1, 1]) {
    for (const p of pairs) {
      nodes.push(
        tcap(
          [dir * p.x0, p.y0, p.z],
          [dir * p.x1, p.y1, p.z - 0.04],
          p.ra,
          p.ra * 0.44,
          p.mat,
          { op: "smin", k: 0.16 }
        )
      );
    }
  }

  return group("wing_9_zenith", nodes);
}

// ---------------------------------------------------------------------------
// 3. Arms, Chunky Judgment Greatsword & Sacred Solar Orb
// ---------------------------------------------------------------------------
function buildArmsAndGreatsword() {
  // Right hand grips greatsword at [1.62, 3.85, 0.72] angled outward-upward cleanly clear of armor
  const sword = group(
    "judgment_greatsword",
    [
      cyl(0.08, 0.72, "imperial_crimson", { at: [0, -0.05, 0] }),
      sphere(0.15, "burnished_gold", { at: [0, -0.45, 0] }),
      oct(0.19, "holy_radiance", { at: [0, -0.60, 0] }),
      // Chunky Cathedral Crossguard
      box([1.18, 0.20, 0.24], "burnished_gold", { at: [0, 0.34, 0], rad: 0.05 }),
      tcap([-0.25, 0.36, 0], [-0.78, 0.62, 0], 0.10, 0.04, "burnished_gold"),
      tcap([0.25, 0.36, 0], [0.78, 0.62, 0], 0.10, 0.04, "burnished_gold"),
      oct(0.24, "holy_radiance", { at: [0, 0.36, 0.08] }),
      // Wide beveled golden greatsword blade + radiant fuller
      tcap([0, 0.44, 0], [0, 4.10, 0], 0.24, 0.06, "burnished_gold"),
      box([0.40, 3.15, 0.10], "burnished_gold", { at: [0, 2.02, 0], rad: 0.03 }),
      cone([0, 0, 0], 0.85, 0.21, 0.02, "burnished_gold", { at: [0, 3.60, 0] }),
      tcap([0, 0.56, 0.06], [0, 3.45, 0.06], 0.065, 0.025, "holy_radiance"),
      tcap([0, 0.56, -0.06], [0, 3.45, -0.06], 0.065, 0.025, "holy_radiance"),
    ],
    { at: [1.62, 3.85, 0.72], rot_deg: [6, 0, -34] }
  );

  // Left arm cradles glowing Sacred Solar Orb
  const solarOrb = group(
    "sacred_solar_orb",
    [
      sphere(0.36, "holy_radiance"),
      oct(0.50, "burnished_gold", { rot_deg: [24, 30, 12] }),
      torus(0.64, 0.045, "burnished_gold", { rot_deg: [32, 18, -22] }),
      torus(0.50, 0.035, "azure_glory", { rot_deg: [-48, 22, 35] }),
    ],
    { at: [-1.66, 4.78, 0.94] }
  );

  return group("boss_arms_and_greatsword", [
    // Right armored arm
    tcap([1.22, 5.10, 0.02], [1.54, 4.35, 0.25], 0.26, 0.21, "ivory_plate"),
    sphere(0.24, "burnished_gold", { at: [1.54, 4.35, 0.25] }),
    tcap([1.54, 4.35, 0.25], [1.62, 3.85, 0.72], 0.20, 0.18, "ivory_plate"),
    sphere(0.21, "burnished_gold", { at: [1.62, 3.85, 0.72] }),
    sword,

    // Left armored arm
    tcap([-1.22, 5.10, 0.02], [-1.54, 4.44, 0.34], 0.26, 0.21, "ivory_plate"),
    sphere(0.24, "burnished_gold", { at: [-1.54, 4.44, 0.34] }),
    tcap([-1.54, 4.44, 0.34], [-1.66, 4.22, 0.92], 0.20, 0.18, "ivory_plate"),
    sphere(0.21, "burnished_gold", { at: [-1.66, 4.22, 0.92] }),
    solarOrb,
  ]);
}

// ---------------------------------------------------------------------------
// 4. All 11 Top-Level Named Parts (Chunky Boss Proportions for Pixel Crispness)
// ---------------------------------------------------------------------------
const parts = [
  // 1) Compact Floating Sanctuary Sigil beneath the hovering Boss
  group("sacred_dais_aura", [
    torus(2.65, 0.095, "burnished_gold", { at: [0, 0.24, 0.08] }),
    torus(1.90, 0.065, "azure_glory", { at: [0, 0.32, 0.08] }),
    torus(1.15, 0.055, "holy_radiance", { at: [0, 0.40, 0.08] }),
    group(
      "dais_needles",
      [
        cone([0, 0, 0], 0.85, 0.09, 0.015, "burnished_gold", {
          at: [1.88, 0, 0],
          rot_deg: [0, 0, -90],
        }),
      ],
      { at: [0, 0.24, 0.08], repeat: { count: 8, turn_deg: [0, 45, 0] } }
    ),
    group(
      "dais_crystals",
      [oct(0.24, "holy_radiance", { at: [2.45, 0, 0] })],
      { at: [0, 0.85, 0.08], repeat: { count: 6, turn_deg: [0, 60, 0] } }
    ),
  ]),

  // 2) Bold Airborne Armored Legs, Tassets, Crimson Tabards & Rear Mantle
  group("boss_legs_and_tabard", [
    box([1.34, 0.50, 0.76], "ivory_plate", { at: [0, 3.65, 0], rad: 0.12 }),
    box([1.42, 0.18, 0.82], "burnished_gold", { at: [0, 3.86, 0], rad: 0.05 }),
    // Flared hip tassets
    box([0.52, 0.92, 0.60], "ivory_plate", { at: [-0.82, 3.20, 0.04], rot_deg: [0, 0, -14], rad: 0.07 }),
    box([0.52, 0.92, 0.60], "ivory_plate", { at: [0.82, 3.20, 0.04], rot_deg: [0, 0, 14], rad: 0.07 }),
    box([0.56, 0.16, 0.64], "burnished_gold", { at: [-0.86, 2.82, 0.04], rot_deg: [0, 0, -14], rad: 0.04 }),
    box([0.56, 0.16, 0.64], "burnished_gold", { at: [0.86, 2.82, 0.04], rot_deg: [0, 0, 14], rad: 0.04 }),

    // Left extended greave
    tcap([-0.42, 3.55, 0.02], [-0.50, 2.45, 0.12], 0.28, 0.24, "twilight_steel"),
    tcap([-0.50, 2.45, 0.12], [-0.56, 1.24, -0.02], 0.25, 0.19, "ivory_plate"),
    oct(0.25, "burnished_gold", { at: [-0.50, 2.45, 0.34] }),
    box([0.34, 0.22, 0.58], "ivory_plate", { at: [-0.56, 1.16, 0.14], rot_deg: [18, 0, 0], rad: 0.07 }),

    // Right raised-knee greave
    tcap([0.42, 3.55, 0.02], [0.54, 2.75, 0.40], 0.28, 0.24, "twilight_steel"),
    tcap([0.54, 2.75, 0.40], [0.50, 1.68, 0.08], 0.25, 0.19, "ivory_plate"),
    oct(0.25, "burnished_gold", { at: [0.54, 2.75, 0.60] }),
    box([0.34, 0.22, 0.58], "ivory_plate", { at: [0.50, 1.58, 0.22], rot_deg: [24, 0, 0], rad: 0.07 }),

    // Twin Crimson Imperial Front Tabards cleanly framed between legs
    cape([-0.16, 3.68, 0.24], 2.15, 0.15, 0.24, "imperial_crimson", { z_curve_amp: 0.08, wave_phase: 0.2 }),
    cape([0.16, 3.68, 0.24], 2.15, 0.15, 0.24, "imperial_crimson", { z_curve_amp: 0.08, wave_phase: 1.4 }),
    box([0.08, 0.46, 0.06], "burnished_gold", { at: [-0.16, 2.42, 0.35] }),
    box([0.24, 0.08, 0.06], "burnished_gold", { at: [-0.16, 2.52, 0.35] }),
    box([0.08, 0.46, 0.06], "burnished_gold", { at: [0.16, 2.42, 0.35] }),
    box([0.24, 0.08, 0.06], "burnished_gold", { at: [0.16, 2.52, 0.35] }),

    // Broad Crimson Rear Mantle
    cape([0, 4.95, -0.34], 3.70, 0.68, 1.25, "imperial_crimson", { z_curve_amp: -0.22, wave_amp: 0.10 }),
  ]),

  // 3) Chunky Heroic Cuirass, 8-Point Sun-Star & Gothic Cathedral Pauldrons
  group("boss_torso_and_pauldrons", [
    cyl(0.49, 0.96, "twilight_steel", { at: [0, 4.25, 0] }),
    torus(0.51, 0.065, "burnished_gold", { at: [0, 3.98, 0] }),
    torus(0.52, 0.065, "burnished_gold", { at: [0, 4.24, 0] }),
    ellipsoid([0.88, 0.76, 0.56], "ivory_plate", { at: [0, 4.94, 0.04] }),
    ellipsoid([0.68, 0.56, 0.50], "ivory_plate", { at: [0, 5.16, 0.16], op: "smin", k: 0.14 }),
    torus(0.52, 0.10, "burnished_gold", { at: [0, 5.58, 0.04], rot_deg: [8, 0, 0] }),

    // Chest Sun-Star & Radiant Core
    sphere(0.28, "holy_radiance", { at: [0, 4.98, 0.60] }),
    torus(0.36, 0.065, "burnished_gold", { at: [0, 4.98, 0.58], rot_deg: [90, 0, 0] }),
    group(
      "chest_star_rays",
      [cone([0, 0, 0], 0.48, 0.09, 0.015, "burnished_gold", { at: [0, 0.26, 0] })],
      { at: [0, 4.98, 0.58], repeat: { count: 8, turn_deg: [0, 0, 45] } }
    ),

    // Bold Gothic Cathedral Pauldrons (chunky pixel readability)
    ...[-1, 1].flatMap((dir) => [
      ellipsoid([0.76, 0.64, 0.68], "ivory_plate", { at: [dir * 1.24, 5.30, 0.02], rot_deg: [0, 0, dir * -18] }),
      torus(0.72, 0.095, "burnished_gold", { at: [dir * 1.24, 5.26, 0.02], rot_deg: [12, 0, dir * -18] }),
      torus(0.62, 0.075, "burnished_gold", { at: [dir * 1.24, 5.42, 0.02], rot_deg: [90, dir * 18, 0] }),
      cone([0, 0, 0], 0.78, 0.22, 0.025, "burnished_gold", {
        at: [dir * 1.30, 5.82, 0.02],
        rot_deg: [0, 0, dir * -20],
      }),
      oct(0.25, "holy_radiance", { at: [dir * 1.62, 5.46, 0.40] }),
    ]),
  ]),

  // 4) Bold Crested Seraphic Greathelm & Royal Spiked Halo
  group("boss_head_and_crown", [
    cyl(0.28, 0.44, "twilight_steel", { at: [0, 5.72, 0] }),
    ellipsoid([0.40, 0.48, 0.44], "ivory_plate", { at: [0, 6.14, 0.04] }),
    box([0.52, 0.54, 0.26], "ivory_plate", { at: [0, 6.02, 0.28], rad: 0.09 }),
    // Deep twilight T-visor + blazing eyes
    box([0.42, 0.12, 0.16], "twilight_steel", { at: [0, 6.10, 0.39], rad: 0.02 }),
    box([0.11, 0.36, 0.16], "twilight_steel", { at: [0, 5.96, 0.39], rad: 0.02 }),
    sphere(0.068, "holy_radiance", { at: [-0.12, 6.10, 0.44] }),
    sphere(0.068, "holy_radiance", { at: [0.12, 6.10, 0.44] }),
    // Tall swept golden crest ridge
    box([0.13, 0.50, 0.66], "burnished_gold", { at: [0, 6.46, 0.02], rot_deg: [-16, 0, 0], rad: 0.04 }),
    cone([0, 0, 0], 0.62, 0.16, 0.02, "burnished_gold", { at: [0, 6.56, 0.18], rot_deg: [-14, 0, 0] }),
    // Floating chunky spiked halo
    torus(0.84, 0.075, "burnished_gold", { at: [0, 7.06, -0.04], rot_deg: [16, 0, 0] }),
    torus(0.68, 0.04, "holy_radiance", { at: [0, 7.06, -0.04], rot_deg: [16, 0, 0] }),
    group(
      "head_halo_spikes",
      [
        cone([0, 0, 0], 0.44, 0.09, 0.015, "burnished_gold", {
          at: [0.84, 0, 0],
          rot_deg: [0, 0, -90],
        }),
      ],
      { at: [0, 7.06, -0.04], rot_deg: [16, 0, 0], repeat: { count: 4, turn_deg: [0, 90, 0] } }
    ),
  ]),

  // 5) Right Judgment Greatsword + Left Sacred Solar Orb
  buildArmsAndGreatsword(),

  // 6) Wings #1 & #2: Sculpted Upper Archangel Wings (lush swept falcon-plume blend)
  buildPixelWingPair("wings_pair_1_upper", {
    root: [0.62, 5.55, -0.38],
    elbow: [2.10, 7.95, -0.68],
    wrist: [4.25, 8.85, -0.92],
    tip: [6.20, 7.95, -1.12],
    boneR: 0.15,
    primaries: 11,
    mids: 8,
    shadows: 6,
    fLen: 1.90,
    rPrimary: 0.32,
    fanX: [0.30, 0.68],
    fanY: [-0.88, -0.52],
    fanZ: [-0.14, -0.10],
  }),

  // 7) Wings #3 & #4: Sculpted Mid-Upper Wings
  buildPixelWingPair("wings_pair_2_midhigh", {
    root: [0.64, 5.02, -0.74],
    elbow: [1.95, 5.75, -1.04],
    wrist: [3.70, 5.95, -1.24],
    tip: [5.30, 5.20, -1.40],
    boneR: 0.13,
    primaries: 10,
    mids: 7,
    shadows: 5,
    fLen: 1.58,
    rPrimary: 0.28,
    fanX: [0.32, 0.70],
    fanY: [-0.86, -0.50],
    fanZ: [-0.14, -0.10],
  }),

  // 8) Wings #5 & #6: Sculpted Mid-Lower Wings
  buildPixelWingPair("wings_pair_3_midlow", {
    root: [0.56, 4.40, -1.02],
    elbow: [1.58, 4.02, -1.30],
    wrist: [2.85, 3.50, -1.48],
    tip: [3.98, 2.65, -1.62],
    boneR: 0.115,
    primaries: 8,
    mids: 6,
    shadows: 4,
    fLen: 1.32,
    rPrimary: 0.24,
    fanX: [0.34, 0.68],
    fanY: [-0.85, -0.52],
    fanZ: [-0.12, -0.08],
  }),

  // 9) Wings #7 & #8: Sculpted Lower Guard Pinions
  buildPixelWingPair("wings_pair_4_lower", {
    root: [0.46, 3.80, -1.24],
    elbow: [1.14, 3.00, -1.48],
    wrist: [1.88, 2.20, -1.64],
    tip: [2.62, 1.38, -1.75],
    boneR: 0.10,
    primaries: 7,
    mids: 5,
    shadows: 4,
    fLen: 1.08,
    rPrimary: 0.21,
    fanX: [0.34, 0.64],
    fanY: [-0.86, -0.56],
    fanZ: [-0.10, -0.06],
  }),

  // 10) Wing #9: Sculpted Upright Central Zenith Crown Wing
  buildPixelZenithWing9(),

  // 11) Cathedral Sunburst Mandala Backdrop (strictly behind all 9 wings at z = -2.28)
  group("holy_radiance_mandala", [
    torus(3.25, 0.13, "burnished_gold", { at: [0, 5.55, -2.28], rot_deg: [90, 0, 0] }),
    torus(2.42, 0.09, "azure_glory", { at: [0, 5.55, -2.28], rot_deg: [90, 0, 0] }),
    torus(1.65, 0.10, "burnished_gold", { at: [0, 5.55, -2.28], rot_deg: [90, 0, 0] }),
    sphere(0.75, "holy_radiance", { at: [0, 5.55, -2.28] }),
    group(
      "mandala_rays",
      [cone([0, 0, 0], 1.12, 0.16, 0.015, "burnished_gold", { at: [0, 3.30, 0] })],
      { at: [0, 5.55, -2.28], rot_deg: [0, 0, 15], repeat: { count: 12, turn_deg: [0, 0, 30] } }
    ),
    group(
      "mandala_motes",
      [oct(0.18, "holy_radiance", { at: [0, 4.25, 0] })],
      { at: [0, 5.55, -2.28], rot_deg: [0, 0, 22.5], repeat: { count: 8, turn_deg: [0, 0, 45] } }
    ),
  ]),
];

const scene = {
  version: "1.0",
  name: "seraph_boss_pixel",
  materials,
  parts,
};

process.stdout.write(JSON.stringify(scene, null, 2) + "\n");
