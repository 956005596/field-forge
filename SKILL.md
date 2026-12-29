# Field-Forge (`ff`) Native Game Asset Compiler Guide

Zero-Python, zero-CWD-dependency asset compiler for 2.5D sprites, dark-fantasy pixel art (`48px–64px`), seamless ground tiles, props, projectile/pickup packs, and 3D voxel JSON.

## Native creature stills and motion

Use `creature` for the wolf, dragon, phoenix, spider, leviathan or wraith. It is a fixed-view C++ procedural renderer. It accepts a JSON file, uses no image or mesh inputs, and does not use Metal. It has its own 2D joint format. Use `build` for existing multi-view animated rigs. For each species, omit --anim to render the rest pose or use the motion tracks below.

```sh
make -j4
./ff creature blueprints/creatures/silver_moon.ff.json --out /tmp/moon.png
./ff creature blueprints/creatures/silver_moon.ff.json --size 256 --pixel --out /tmp/moon-pixel.png
node --test tests/creature.mjs
node tools/bench-creature.mjs
```

- Use the sample file as a template. Width defaults to 640 (64–1280), height is rounded to 4/5 of width. The 640×512 design space has its origin in the upper left, Y down. Adjust the head, shoulder, hip, hock and paw centers with small offsets from the sample. There is no inverse kinematics or automatic fitting. Check the reported `content_xywh` and `touches_edge` after changes.
- `head_scale` accepts 0.7–1.2. `antlers.spread` and `antlers.height` accept 0.25–1.2. Branches connect to the main beam at sampled points. `materials.fur` takes seven #RRGGBB colors from shadow to highlight. `materials.aura` colors the eyes, markings and antler tips.
- `seed` is an integer from 1 to 16777215. `fur.density` (0–3) controls fine hairs, `fur.length` (0.5–1.4) controls lock tips. Large silhouette changes require editing the native species recipe in `native_cli/ff_creature.cpp`. The curve brush, strand shading and rasterizer live in `native_cli/ff_coat.hpp`.
- `--pixel` resolves 2× supersampling to hard alpha and 5 bits per color channel. Default output preserves partial alpha. Both support transparent sheets. Use nearest-neighbor display for the pixel version.
- `--reference` draws every layer back-to-front on one thread with standard PNG compression. Default rendering shades visible samples front-to-back with the FF thread budget and faster lossless encoding. Compare decoded RGBA. File sizes can differ. The benchmark alternates mode order, discards two warmups and reports medians over eleven runs. It includes a separate whole-process measurement.

### Bestiary and species blueprints

```sh
./ff creature blueprints/creatures/dawn_phoenix.ff.json --anim attack --frame 12 --out /tmp/dive.png
node tools/bestiary/build.mjs
```

The build needs Node, the compiled FF executable and cwebp. Open `previews/creatures/bestiary/index.html` locally. Keep the six adjacent detail files in the same directory. The gallery decodes only color thumbnails. A selected detail loads its own color, surface and wear poses, with lighting fixed per species. Select 千连击演练 for the damage timeline or open an individual HTML file with the fragment `#battle`. Each page has its assets embedded.

The four additional recipes in `blueprints/creatures` use the seven-color `materials.scales` ramp and `crest` controls. Start with the matching skeleton and tracks. The same control can drive different anatomy.

| File | Creature | Primary controls | Erodible areas |
| --- | --- | --- | --- |
| dawn_phoenix.ff.json | phoenix | wing, fan and tail for the feathers, near_paw and far_paw for the diving claws | secondary flight feathers |
| night_spider.ff.json | spider | hip for the raised abdomen, hock and paw tracks for the folding legs | abdominal plates |
| tide_leviathan.ff.json | leviathan | wing, tail and paw tracks shape the eight curling arms | crown fins |
| oath_wraith.ff.json | wraith | near_paw for the sword grip, wing for blade angle and foreshortening, tail for cloth drift | cloak |

All six sample attacks impact at index 12 and return to rest at 23. Full exports have 40 idle and 24 attack frames. The bestiary shares the dragon viewer’s 8 idle and 12 attack keys. The four new rigs report chest and hip in addition to head, jaw and paw. The renderer uses the local sockets to place hits during movement.

### Forest guardian rigs

The six forest guardians use `silver_moon`, `night_spider` and the four recipes below. The game changes the spider's material palette to venom green at bake time. Each new recipe uses the seven-color scales palette, 40 idle poses and a 24-pose attack with contact at 12 and recovery at 23.

| Blueprint | Species tag | Attack | Erodible areas |
| --- | --- | --- | --- |
| crag_titan.ff.json | crag | foreleg slam and horn thrust | shoulder plates and elbows |
| blood_bat.ff.json | bloodbat | diving bite | wing membranes |
| storm_roc.ff.json | thunderbird | diving talon strike | flight feathers |
| ancient_tree.ff.json | eldertree | raised two-hand slam | outer leaf clusters |

Use `ff creature` with the corresponding blueprint and animation to render each pose. The game samples eight poses per motion and fits each color and aligned material sheet to 200,000 bytes. Material data is keyed by species and motion to support offline pages. The optional fifth gray plane carries the erosion mask.

### Forest patrol mobs

In `blueprints/creatures` the smaller rigs are `dew_slime`, `frost_fox`, `lamp_mushroom`, `amber_beetle`, `red_bat` and `briar_sprout`. Use each matching recipe with `ff creature`. They share 12 idle frames at 8 fps and 8 attack frames at 12 fps, with contact at index 4 and rest at index 7. The forest game exports color sheets at 256×205 per cell.  Run `node --test tests/creature.mjs` to check coverage, alignment and recovery.

### Winged dragon

```sh
bp=blueprints/creatures/ember_dragon.ff.json
./ff creature "$bp" --out /tmp/dragon.png
./ff creature "$bp" --anim attack --frame 8 --out /tmp/dragon-roar.png
node tools/creature-preview.mjs dragon
```

- The dragon uses the same 640×512 skeleton layout. Set `creature` to `dragon`. Its fixed-view recipe is in `native_cli/ff_dragon.hpp`. Each pose rebuilds the wing fingers, membranes, neck, scutes, tail, claws and jaws before rasterization.
- Set `materials.scales` to seven shadow-to-light colors. `materials.membrane`, `materials.metal` and `materials.aura` control wing webs, horn highlights and hot accents. Use #RRGGBB. Adjust `scales.density` (0–3), `scales.length` (0.5–1.4), `crest.spread` and `crest.height` (0.25–1.2), and `wings.span` and `wings.depth` (0.6–1.4). Large values can extend past a frame.
- Dragons use `wing` for wrist offsets (±145 per axis), `neck` for bend (±90 per axis) and `fan` for the finger spread delta (−0.65 to 0.45). The far wing is coupled to the near wing with foreshortening. `claw` spreads the front toes. `mane` and `ear` are wolf-only. Both species accept the remaining shared tracks. Motion reports add `wrist` and `tail` for the near wrist and the tail blade tip.
- The dragon packager writes lossless PNG and JSON to `previews/creatures/dragon-atlas/`. Open `previews/creatures/dragon/index.html` for the WebP preview. Its sky and ground are preview scenery, excluded from the transparent sprites.

### Surface maps and local time

```sh
./ff creature blueprints/creatures/ember_dragon.ff.json --size 480 --anim idle \
  --out /tmp/idle.png --surface /tmp/idle-surface.png
node tools/creature-preview.mjs dragon
python3 -m http.server 8178 --directory previews/creatures/dragon --bind 127.0.0.1
```

- `--surface` is optional for every species. The second RGBA PNG matches the color sheet's poses, cell layout and coverage. The report includes `surface_format` = `normal_xy_finish_v1`. Use different paths for the two outputs. Without the flag only the ordinary color sheet is exported.
- Decode the red and green bytes with `(byte - 128) / 127` for the projected XY normal in image coordinates (+Y down). Reconstruct positive Z from the unit length. The blue byte holds the surface response. Wing membranes use 8, default skin 104, polished edges 160 and emissive accents 255. Antialiasing blends values at boundaries. Wolf surfaces use the default response.
- Open http://127.0.0.1:8178/ to view the dragon. The preview loads color and surface pages independently by row. WebGL computes directional light, highlight, backlighting and emission. The sky, sun, moon and ground shadow use the same clock. The direction curve assumes sunrise at 06:00 and sunset at 18:00 in device time, without location or weather data. Drag the color strip to set a time, use 演示 for a 24-second cycle or 实时 to return to the local clock. Changing the time also works with animation paused. Opening the loose HTML via file URL or using a browser without WebGL gives a simplified 2D tint.

### Damage and dissolve

```sh
./ff creature blueprints/creatures/ember_dragon.ff.json --anim attack --frame 12 \
  --size 480 --out /tmp/strike.png --surface /tmp/light.png --wear /tmp/wear.png
node tools/dragon-battle/build.mjs
node --test tests/creature.mjs tests/creature_damage.mjs
```

- `--wear` exports an optional RGBA map aligned with the color frames. FF samples each posed rail in its corresponding rest coordinates. Keep the ordered sweep calls identical between poses and their neutral binding pass. The alpha channel tracks coverage. Red holds the fracture mask, green controls membrane erosion, blue sets the order of dissolution. The report identifies the format as `fracture_erosion_order_v1`.
- The optional material pass in `runtime/creature-damage.js` plugs into the daylight renderer. The demo supplies one color, surface and wear image per selected pose. The fragment shader thresholds the maps by lost health and elapsed death time. A simpler Canvas2D path keeps cracks, perforation, impacts and dissolution on devices without WebGL.
- The battle tool uses cwebp and writes `previews/creatures/dragon-battle/index.html`, a standalone viewer with 8 idle and 12 bite poses. It keeps the bite contact at frame index 12 of the original 24-frame motion. There are no additional hit or death sprites. The demo fixes lighting at 17:06 for reproducible comparisons. The 100 hits per second are sampled by elapsed time, grouped into 10 visible strikes and 5 damage totals per second. Seeking or slowing playback preserves the damage timeline. The stage buttons pause on selected poses.

### Creature animation

```sh
bp=blueprints/creatures/silver_moon.ff.json
./ff creature "$bp" --anim attack --size 480 --out /tmp/bite.png > /tmp/bite.json
./ff creature "$bp" --anim attack --frame 12 --out /tmp/impact.png
./ff creature "$bp" --anim idle --motion "$bp" --pixel --size 256 --out /tmp/breath.png
node tools/creature-preview.mjs
```

- The first command bakes every frame in one process, reusing the sample and triangle buffers. Its stdout reports frame-local sockets, bounds and the shared rest foot anchor. Use zero-based indices and the declared column count. Individual frame exports retain the source pose index and original clip impact index. Clip sheets have at most eight columns and both sides must fit 4096 px. If the image touches a cell edge, reduce motion_scale in the blueprint and recheck all clips.
- Use --motion with another compatible creature blueprint or a file containing only motion_scale, animations and tracks to share actions. Skeleton, coat and seed come from the positional input. Use a common motion_scale (0.35–1) across a set of clips so that switching animations does not change framing. The example uses 0.8. The rest still always fills the original design space.
- In animations each clip declares frames (2–96), fps (1–60), loop (boolean) and optionally impact_frame. tracks must have the same clip names. Per target supply increasing [frame,x,y] or [frame,value] keys. Start at 0. End at frames−1 for one-shots. End loops at frames with an exact copy of the first values. The final virtual loop key is not exported. Interpolation uses monotone cubic Hermite curves. Omitted targets are neutral.
- Vector offsets in design units are head, shoulder, hip, hock, near_paw, far_paw, rear_paw (±200), tail (±150) and mane (±70). Scalar controls are roll in degrees (±30), reach as head scale delta (±0.3), ear fold (−0.5 to 1), blink and jaw (0 to 1), and claw as near paw scale delta (−0.25 to 0.55). Secondary motion is authored by offsetting key times, with separate motion for the tail tip and fur ends.
- The optional Node viewer packager uses cwebp for lossy web pages with alpha. Full PNGs and JSON reports stay in previews/creatures/atlas. Open previews/creatures/motion/index.html locally. The viewer shows frame numbers starting at 1, so the sample attack impact at index 12 is frame 13.

## Direct pixel sprites

Use `ff sprite <file|-> --out sprite.png` for original indexed pixel art. Input is JSON with a `palette` mapping printable single-byte ASCII symbols to `#RRGGBB` and a `rows` array of equal-width strings. Periods are transparent. Spaces are invalid. Both dimensions must be 1–4096. This path writes exact pixels without a scene, camera, materials or resampling.

```sh
printf '%s' '{"palette":{"r":"#f56652","g":"#ffc876"},"rows":[".r.r.","rgrrr","rrrrr",".rrr.","..r.."]}' | ./ff sprite - --out heart.png
node blueprints/pixel_party/party.mjs
```

The second command builds four original 80×72 actors in `previews/pixel-party/`. Each sheet contains eight columns and seven action rows. Play the keys in `combo` order for a three-hit chain. Each `impactFrame` is zero-based and marks contact or projectile release. Preserve the original row order when reading attack, hit and kneel. The extra two strikes follow kneel. Use `party.json` for row numbers, FPS, loop flags and the shared foot anchor. The offline viewer repeats every clip for inspection. In Canvas draw the source cell at `(frame*80,row*72)` with smoothing disabled. For integer zoom z, place the top-left corner at `(x-39*z,y-66*z)` to put the actor at (x,y).

## 1. Binary & Core Commands

- **Executable:** `./ff`
- Run examples from the repository root. From another directory, use the absolute path to your built executable.

```bash
# Build a single blueprint (exports 128px..512px HD sheet, pixel sheet, optional Route C channels, voxel JSON/preview, meta JSON, Lua manifest, preview.html)
./ff build <blueprint.ff.json> \
  --out <out_dir> [--palette <skin.json>] [--dirs 1|4|8] [--hd-size 256] [--pixel-size 48] [--channels normal,depth,mask,id,albedo,emissive|all] [--no-combat]

# Build the 6 built-in mob archetypes
./ff build-mobs --out <out_dir>

# Generate seamless dark-fantasy pixel tiles (tile_<theme>.png) & 6-frame animated transparent props (props_<theme>.png, 192x288)
./ff build-tiles --theme crypt|forest|blood|sanctum|heaven|all --out <out_dir> [--size 128]

# Generate animated 2D/2.5D VFX sheets via C++17 layered VFX core (presets or custom JSON blueprints)
# Presets: slash, flame, burn, vortex, poison, rune_ring, bolt, shockwave, nova, beam, hit_spark
# Supports --grid WxH (e.g. 6x3), --style smooth|pixel|cel, --blend add|alpha, --no-outline|--outline, --legacy
./ff build-fx slash --color '#ff3b5c' --size 64 --grid 6x3 --style pixel --out <out_dir> --name fx_slash
./ff build blueprints/vfx/vfx_crimson_slash.ff.json --out <out_dir>
# --frames 4 (or a 2x2 grid without --frames) retimes contact_frame with its rendered impact pose.
# Blueprint/JSON contact_frame is zero-based (-1 for auto); the Lua manifest is one-based.

# Generate 7-school pixel projectiles & 4-item pixel pickups
./ff build-vfx --out <out_dir>

# Serve a directory for live browser preview
./ff serve <dir> [port]
```

### GPU Acceleration & CPU Budget

On Windows x64, request OpenCL 1.2 with `--gpu` or `FF_GPU=1` for SDF rendering. Keep `native_cli/ff_shader.cl` next to the bundled API and template. Verify `gpu: true` and `gpu_device` in the render report. A missing GPU driver, failed shader compilation or failed dispatch triggers CPU fallback. The default Windows path uses the CPU.

On Apple Silicon macOS, FF automatically runs SDF raymarching, BVH queries, normals, AO, soft shadows, procedural materials, and multi-channel buffers on the native **Metal GPU** via shared unified memory (`native_cli/ff_shader.metallib`), with performance depending on the scene and device. Pass `--no-gpu` / `FF_GPU=0` to force CPU execution (and keep `FF_ACCEL=0|1` byte-exact differential checks on CPU).

When running on CPU, FF defaults to at most two worker threads on macOS efficiency QoS (`QOS_CLASS_UTILITY`, unless `FF_QOS=high`). Multi-view builds invert the loop (`pose -> dirs`), deduplicate identical compiled poses in RAM, reuse scratch buffers, and enable adaptive 2× SSAA + sparse 3D SDF brick caches for heavy scenes (`--mem-cache` / `FF_MEM_CACHE=0|1|2`).

Large unions now get an in-memory distance tree automatically. It rejects empty rays and distant geometry during rendering, batch probes and voxel sampling. This does not reduce sample counts or remove thin parts. Small scenes, unsupported bounds and tightly coupled boolean expressions fall back to the original interpreter. It is not a disk cache. Use `FF_ACCEL=0` on a direct FF command to bypass the tree for comparison.

To check a change without starting parallel renders, run these from field-forge:

```bash
FF_THREADS=1 node --test --test-concurrency=1 tests/distance_tree.mjs
out=$(mktemp -d)
model="previews/ashridge-elder/scale-study/威胁正面.ff.json"
for mode in 0 1; do
  FF_ACCEL="$mode" FF_THREADS=1 /usr/bin/time -p ./ff render "$model" --size 256x192 --draft --out "$out/image.png" > "$out/$mode.json"
  cp "$out/image.png" "$out/$mode.png"
done
cmp "$out/0.png" "$out/1.png" && cmp "$out/0.json" "$out/1.json"
```

### AI scene iteration

Start with `ff describe` for a machine-readable grammar, limits and a working blueprint at `.example`. Keep `native_cli/scene_api.json` next to the executable in its original subdirectory. FF accepts data from any producer. Only the optional sample generator uses Node.

```bash
# From field-forge
./ff describe
node tools/skyworks.mjs observatory | ./ff inspect -
./ff render previews/skyworks/whale.ff.json --draft --out /tmp/whale-draft.png
./ff render previews/skyworks/whale.ff.json --part village --size 384x240 --out /tmp/village.png
./ff render previews/skyworks/whale.ff.json --size 768x448 --out /tmp/whale.png > /tmp/whale.report.json
```

1. Compose a Y-up scene in its own units. Name top-level `parts` for independent diagnostics. Use `children` for groups, `defs` and `use` for reusable subtrees. `box.size` and `roof.size` are full lengths. A roof tapers to `top:[width,depth]`. A cylinder is centered vertically.
2. Each copy scales about local zero, rotates by `rot_deg`, then translates by `at`. Add `repeat:{"count":8,"turn_deg":[0,45,0]}` to a group with a child offset from its pivot for a ring. Use `step` in the repeat object for rows. Repeated copies are unioned before applying the node's `op`.
3. For flat supports, add a top-level `constraint` such as `{"place_on":"deck","clear_of":["tower"],"prefer_xz":[2,0],"min_gap":0.1}`. References must precede the placed node. Placement searches a grid of axis-aligned footprints. It does not follow curved surfaces. For custom contact use `prop_base_y` in local units.
4. Check `parts[].visible_px` for unexpected zeros, then isolate with `--part id`. Cutters and hidden parts can legitimately report zero. Isolation preserves placement and reframes the part. `anchors` maps names to world points and `anchors_px` projects them into the PNG, even outside the crop. Use that point to align an H5 sprite or overlay.
5. `render` exports one transparent still in authored coordinates, up to 4096 pixels per side. `--draft` caps the long side at 256. Pass `--channels normal,depth,mask,id,albedo,emissive` (or `all`) to export pixel-aligned Route C sibling PNGs (`*_normal.png`, `*_depth.png`, `*_mask.png`, `*_id.png`, `*_albedo.png`) with view-space normals and `depth_range` reported on stdout. For matched views, keep `camera.target`, `camera.ortho_height`, dimensions and angles fixed across poses. Use `build` for game sheets with configurable `--hd-size` (default 128, up to 512), ground locking, optional multi-channel sheets (`--channels all`) with interactive 2.5D normal relighting in `preview.html`, and automatic multi-pose framing.

Use `ff inspect <file|->` for JSON geometry feedback, then `ff render <file|-> --out asset.png --draft` for a quick transparent preview. Pass `-` to read JSON from stdin. Check `touches_edge` and `content_xywh` before exporting at final size; remove a fixed camera target/height if auto-framing is desired.

The existing `blueprints/heaven_sanctuary.ff.json` is a static legacy recipe. The same two commands now accept it without a `parts` array, and `render` exports the transparent building, not its cloud backdrop. Its reported world bounds are the renderer volume, not geometry bounds; it does not support per-part isolation, pixel mode or animation overrides. Use declarative `parts` for editable new scenes. These commands do not replace the old multilayer game export.

A continuous thin surface can be authored with `{"type":"membrane_tri","a":[0,0,0],"b":[2,0,0],"c":[0,1,0],"half_thickness":0.04,"mat":"leather"}`. Each corner may also be a named joint (e.g. `"@wing_tip"`). Adjacent faces should share identical edge endpoints. Use it for wing webbing or thin sails; it is a thickened triangle, not a general mesh importer.

Opt-in cache for repeated stills: `python3 tools/render_cached.py input.ff.json --out preview.png --cache-dir .ff-cache -- --draft`. Flags after `--` go to FF. Identical blueprint, renderer/shader, rendering settings and flags reuse the entire render bundle. With `--channels normal,id` or `--channels all`, both cold renders and cache hits restore every requested map alongside the destination PNG, and the JSON lists those destination paths. A changed candidate or a missing/corrupt cached map triggers a fresh render. A cache hit eliminates rendering but still reads and writes the requested PNGs.

Custom materials may set `specular_gain` from 0 to 1. Omit it to keep legacy lighting. Roughness changes highlight shape; specular gain changes highlight strength independently in both HD and pixel output. Reduce `rim` separately if edge lighting is too glossy. `pattern: "reptile_scale"` shades staggered small scales only at visible surface hits; use actual geometry for large armor plates that need to change the silhouette.

### Stylized humanoids

Start from the declarative heroes in `blueprints/wanxiang_heroes`. Read `ff describe` → `humanoid` for a face node. Use a single `attach_bone: "head"` on the node or its parent. Local +Z faces forward. The radius is one before scaling. Author hair and headgear separately so they can share the same face. Define the skin, ink, iris and highlight materials in the blueprint.

Use `eye_open` from 0 to 1, `brow` from −1 to 1 (positive angles the brows inward), and `smile` from −1 to 1. Each accepts a number or a reference like `"@eyes"` backed by `skeleton.scalars.eyes`. Animate with `{"target":"scalar:eyes","mode":"set","keys":[[0,1],[0.5,0],[1,1]]}`. Custom hit tracks replace automatic recoil. Include chest and head rotation as in the examples.

Set `skeleton.motion.plant_feet` to true for a biped with both `hips → l_hip → l_knee → l_foot` and the corresponding right chain. Foot positions are local ankle offsets and supersede `foot_offset`. Bind the shin to the knee and the shoe to the foot. Use zero foot rotation for a level sole. Match sole height in the rest pose. The pelvis lowers to reach the stance foot and toes pitch during swing. Keep the horizontal stride within reach. Export left_foot and right_foot sockets for ankle positions.

For hair, use `spline_tube` with local [x,y,z,r] points referencing scalar tracks at the tips. For ribbons driven by chains, use @joint points in world space without attach_bone. See wx_sword for both examples.

For `skeleton.motion`, use `weapon: "staff"` with `attack: "cast"`, or `weapon: "bow"` with `attack: "draw"`. Keep the local Y axis upright and the grip at the weapon bone origin. The bowstring is authored in world space between two tip joints and a moving nock. See `wx_ranger.ff.json` for its release timing. For a +Z greatsword or axe, `carry_lift` adjusts the vertical component of the carry direction before normalization. Export named `sockets` for head, grip and staff focus. Check full-body silhouettes, isolated faces, attack poses and held-item clearance before using the sheets.

The offline four-hero comparison lives in `previews/portraits/index.html`. After changing a demo, rebuild it with `./ff build blueprints/wanxiang_heroes/wx_sword.ff.json --hd-size 256 --out previews/portraits/sword` (use 256 for brute and 192 for mage and ranger to fit the sheet budget), then run `node tools/portrait-preview.mjs`. The gallery uses a fixed scale per character derived from its idle head and foot anchors across all actions.

## 2. Mandatory Rendering & Integration Rules

1. **Facing Convention (CRITICAL — Do Not Invert!)**
   - In default 1-direction `iso` (`az=+26°`), characters natively face **screen-LEFT** (`-X` on screen).
   - When rendering an entity moving or aiming **RIGHT** (`facing > 0` / `vx > 0`), apply `ctx.scale(-1, 1)`.
   - When moving **LEFT** (`facing <= 0` / `vx < 0`), draw **unflipped**!
2. **Never Force Heroes or Bosses onto Small-Mob Preset Rigs**
   - Legacy preset rigs (`imp_caster`, `warden_halberd`, `cherub_hover`, etc.) are fixed to small-mob proportions.
   - Always author custom Heroes, Elites, and Bosses using `"rig": "declarative"` with custom `"materials"`, `"skeleton"`, and `"tracks"`.
   - Use `"pixel_size": 48` for regular heroes/mobs, `56` for elites, and `64` for Bosses so silhouette hierarchy reads cleanly.
3. **Pixel-Art Integration**
   - Always load `*_pixel_sheet.png` with `ctx.imageSmoothingEnabled = false`.
   - Read exact `pixel_size` (`[cell, cell]`), `pixel_foot_anchor_px` (`[footX, footY]`), and `animations` (`row`, `frames`, `fps`) from `*_meta.json` or `*_manifest.lua`. Do **NOT** hardcode `128` or `-0.88`.
4. **5-State Combat Sheet Layout**
   - Use the exported animation rows. A character defining idle, walk and attack gets the following layout by default. Static assets can have only one row, and `--no-combat` omits hit and death.
     - Row `0`: `idle`
     - Row `1`: `walk`
     - Row `2`: `attack`
     - Row `3`: `hit` (4 frames — native hit flash + recoil; do not stack slow CSS `ctx.filter`)
     - Row `4`: `death` (6 frames — topple + 3D dissolve; spawn a short-lived corpse entity on kill)
   - Custom clips such as `"fold-wing": {"frames": 6, "fps": 12}` in `animations` append after the built-in rows, in declaration order. Use the same name in `tracks` to animate the rig. The PNG atlases, JSON, Lua manifest, and single-asset preview all include declared clips. A track without an `animations` entry is for isolated preview, not automatically baked. `--no-combat` skips only `hit` and `death`.
   - Up to 16 animation rows per atlas, including built-ins, and 1–24 frames per row. Custom IDs start with an ASCII letter and use letters, digits, `_`, or `-` (up to 31 characters). Reduce HD dimensions, views, or channels if a custom atlas exceeds the build memory limit.
5. **Spell, Shield & Explosion VFX**
   - Use `build-tiles` + `build-vfx` for ground/props/projectiles/pickups, and check the workspace `pixel-effects-library` skill first for burst/nova/shield/lightning spell effects.

## 3. Framing, H5 playback and quality checks

- Build from any working directory. The bundled mob blueprints and HTML template are relative to the executable. Explicit paths such as `--blueprints` and `--out` are relative to the caller unless absolute.
- All directions share one scale and projected origin. Position the frame at the entity position minus the scaled foot anchor. For mirroring, translate to the entity position first and then flip around that origin. Read direction-specific collision rectangles from `animation.records_by_direction?.[direction.name] ?? animation.records` in 128px coordinates.
- `critic.ground_lock` overrides `grounded`. Disable it for floating objects and inventory icons. `critic.auto_frame` defaults to true. False uses a fixed 4-unit view centered at (0, 1, 0). `critic.target_contrast` is a lighting adjustment target, default 2.55.
- Each direction uses the first idle frame for grounding, silhouette and contrast, and the idle sequence for jitter. The combined report uses the lowest score and contrast, minimum fill and largest single HD sheet. Both sheet styles are checked for edge contact and unexpected empty frames for every exported action. The final dissolve frame may be transparent. Diagnostics use zero-based frame indices.
- A quality warning still produces usable files. A nonzero process exit marks an incomplete export. Discard partial outputs before integrating.

## 4. Minimal Declarative Blueprint Skeleton

```json
{
  "name": "hero_id",
  "display_zh": "角色名称",
  "role_zh": "定位说明",
  "category": "hero",
  "rig": "declarative",
  "grounded": true,
  "pixel_size": 48,
  "params": {},
  "animations": {
    "idle": { "frames": 6, "fps": 10 },
    "walk": { "frames": 6, "fps": 12 },
    "attack": { "frames": 6, "fps": 12 }
  },
  "materials": {
    "cloak": { "base": "#1D2A58", "metallic": 0.12, "roughness": 0.72, "rim": "#7BA8FF", "pattern": "fabric_wave" },
    "orb":   { "base": "#FFE885", "metallic": 0.1,  "roughness": 0.15, "emissive": [0.9, 0.75, 0.25], "rim": "#FFFFFF" }
  },
  "skeleton": {
    "bones": [
      { "name": "hips",  "pos": [0.0, 0.56, 0.0],  "rot": [0.0, 0.0, 0.0] },
      { "name": "chest", "parent": "hips",  "pos": [0.0, 0.34, 0.0], "rot": [0.0, 0.0, 0.0] },
      { "name": "head",  "parent": "chest", "pos": [0.0, 0.32, 0.0], "rot": [0.0, 0.0, 0.0] },
      { "name": "r_arm", "parent": "chest", "pos": [0.22, 0.16, 0.02], "rot": [0.2, 0.0, 0.15] }
    ]
  },
  "tracks": {
    "idle": [{ "target": "bone:hips.pos.y", "wave": "sin", "amp": 0.025, "freq": 1.0 }],
    "walk": [
      { "target": "bone:hips.pos.y", "wave": "sin", "amp": 0.04, "freq": 2.0 },
      { "target": "bone:r_arm.rot.x", "wave": "sin", "amp": 0.35, "freq": 1.0 }
    ],
    "attack": [{ "target": "bone:r_arm.rot.x", "keys": [[0.0, 0.2], [0.35, 1.1], [0.65, -0.8], [1.0, 0.2]] }]
  },
  "hurtbox": [[-0.36, 0.0, -0.34], [0.36, 1.48, 0.34]],
  "parts": [
    { "type": "tapered_capsule", "a": "@hips", "b": "@chest", "ra": 0.15, "rb": 0.19, "mat": "cloak" },
    { "type": "sphere", "attach_bone": "head", "center": [0.0, 0.08, 0.0], "r": 0.16, "mat": "cloak" },
    { "type": "sphere", "attach_bone": "r_arm", "center": [0.0, -0.25, 0.18], "r": 0.11, "mat": "orb" }
  ]
}
```

### Compare silhouettes before adding detail

Use the Node authoring tool with a trusted local producer. The sample uses FF's native renderer and sprite compiler.

```sh
node tools/design-study.mjs blueprints/golem-study/golem.mjs previews/golem-study
node tools/design-study.mjs blueprints/golem-study/golem.mjs previews/golem-study ram
```

Run the first command in a fresh directory. Open silhouettes.png and the individual 128px images. Columns follow candidate order, rows follow view order. Inspect the relative stance, negative space and readability at the target size. Use study.json for projected anchors, part visibility and pairwise silhouette intersection over union. A low overlap indicates a different shape. Select a candidate based on the design brief, then pass its ID to the second command.

A producer exports candidates as an array of {id, brief, model} with a shared fixed camera and a refine(model, id) function. It may export views, lockedParts and minOverlap. Refine receives a copy of the selected saved draft. Keep important parts unchanged and add new named groups for details. The tool rejects changed source drafts, camera changes, missing or edited locked parts, clipping and silhouette drift below the requested threshold. The golem example has a custom detail pass for ram only.

Review final-0.png and final-1.png at the same scale as the drafts. Inspect pixel.png separately. The selected result includes final.ff.json, a 768px transparent render, aligned channels and selection.json. The comparison measures projected shape, so check occlusion, material and readability visually.

For the independent golem designs run the same two commands with blueprints/golem-forms/study.mjs, previews/golem-forms and bell. maxDraftOverlap rejects a pair only if every view exceeds the configured silhouette overlap. The report includes the flagged pairs. The threshold is a design constraint chosen by the producer, not an aesthetic score.

For a rounded stone subject use the same design study commands with blueprints/golem-forms/rounded.mjs, previews/golem-rounded and bell. tools/stone-shapes.mjs supplies roundedStone(at, radii, mat, {tilt, seed, wear}) using angled soft cuts on an ellipsoid, and fused(nodes, k) for smooth joins. Inspect both the small render and the full-size one. Use small k values to preserve separation between fingers.
