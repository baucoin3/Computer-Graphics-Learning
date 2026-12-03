# L8F — Anisotropic Filtering

---

## The Problem Without This Concept

Trilinear filtering (L8D, L8E) solves every aliasing problem for a surface viewed head-on. Walk the camera over to a floor at eye height and look toward the horizon, though, and the problem returns in a different shape: directly underfoot the texture is crisp, but a few meters ahead it collapses into a muddy smear — despite mipmaps and trilinear filtering being correctly enabled. This is not a bug. It's the fundamental limitation of an *isotropic* filter (one that blurs equally in all directions) applied to a footprint that is anything but isotropic.

---

## Part A — Theory

### Section 1: Isotropic vs. Anisotropic

*Isotropic* (Greek: equal + direction) means behaving the same in every direction — a circle, a sphere, a Gaussian blur with equal sigma in X and Y. *Anisotropic* means the opposite — an ellipse, a blur stretched more in one direction than another.

Mipmaps are isotropic: each level halves both width and height by the same factor. This is correct when the pixel footprint in texture space is roughly square — true for a surface viewed head-on. It stops being true the moment the footprint elongates.

### Section 2: The Elongated Footprint

For a wall viewed straight-on, a screen pixel maps to a roughly square patch of texture — both U and V are foreshortened equally. For a floor viewed at a shallow angle (eye height, looking toward the horizon), a screen pixel near the horizon covers a long thin strip of the floor: narrow across the viewing direction, long along the receding direction. That strip maps to a long thin ellipse in texture space — the footprint might be 2 texels wide in U but 64 texels long in V, an aspect ratio of 1:32.

### Section 3: Why the Isotropic LOD Formula Fails Here

Recall from L8E: `p = max(||dpdx||, ||dpdy||); LOD = log2(p)`. The `max` rule is the *correct* conservative choice for a single, isotropic mip level — if you must pick one scale that avoids aliasing on both axes, you must size for the worse axis, or the better axis under-filters and shimmers.

But applying that single level to *both* axes is where it breaks. For `||dpdx|| = 2, ||dpdy|| = 64`: `LOD = log2(64) = 6`. At level 6, the 64-texel V axis is correctly averaged down to ~1 texel — exactly right. But the 2-texel U axis is *also* downscaled by the same 64× factor: `2/64 = 0.031` texels at level 6 — the filter has applied 64× more blur than the 2-texel U footprint ever needed. The floor is over-blurred across its width by roughly 32× (64/2) more than necessary, because one mip level cannot simultaneously be correct for a 2-texel axis and a 64-texel axis.

**The anisotropy ratio** quantifies this: `N = max(||dpdx||,||dpdy||) / min(||dpdx||,||dpdy||)`. N=1 is square (isotropic filtering is correct); N=32 (as above) is severe. Hardware AF is specified by the N it can handle: 2×, 4×, 8×, 16× AF.

### Section 4: What the Correct Filter Does

1. **Select the mip level from the minor (short) axis**, not the major axis: `LOD = log2(min(||dpdx||,||dpdy||))`. This preserves full resolution in the direction that doesn't need blurring.
2. **Take multiple samples spread along the major axis**, each a bilinear sample at that minor-axis LOD, spaced so that together they cover the full major-axis extent. Sample count: `N = ceil(max/min)`, clamped to the hardware maximum (typically 16).
3. **Average the N samples.**

This is the complete algorithm: *probe along the major axis at a mip level chosen for the minor axis.* Each sample correctly covers its own `2^LOD`-texel slice of the major axis; N samples spaced `2^LOD` texels apart collectively cover the full `N × 2^LOD`-texel footprint, while the minor axis is handled correctly by each individual bilinear sample.

### Section 5: Full Worked Example

Fragment on a 512×512 texture with texel-space derivatives `dFdx(uv)·512 = (0.5, 0.1)`, `dFdy(uv)·512 = (0.1, 8.0)`.

```
||dpdx|| = sqrt(0.5² + 0.1²) = sqrt(0.26) ≈ 0.510   ← MINOR axis
||dpdy|| = sqrt(0.1² + 8.0²) = sqrt(64.01) ≈ 8.001  ← MAJOR axis

LOD (minor-axis-based) = log2(0.510) = log2(0.5) + log2(1.02) = -1 + 0.0286 = -0.971
  → clamp to 0: use mip level 0 (full 512×512 resolution)

N_raw = 8.001 / 0.510 = 15.69 → N = ceil(15.69) = 16 samples (within the 16× hardware cap)
```
16 bilinear samples are taken at mip level 0, evenly spaced along the major-axis direction `(0.1, 8.0)` (in texel space), centered on the fragment's UV, spanning the full 8-texel extent. Each sample's bilinear kernel covers ~1 texel in the minor (U) direction — about 2× over-blur relative to the 0.510-texel minor footprint (mild, acceptable) versus the isotropic approach's ~15.6× over-blur in that same direction (computed by comparing: at the isotropic LOD=3.357 choice, level-3 texels are 8× larger than level-0, so the 0.512-texel minor footprint becomes 0.064 level-3 texels, while a single bilinear sample still covers a full level-3 texel — an 8/0.512 ≈ 15.6× mismatch). Anisotropic filtering turns a 15.6× minor-axis over-blur into a ~2× one, while correctly covering the full major-axis extent via the 16 samples.

### Section 6: Historical Context — RIP Mapping

Before hardware AF, **RIP mapping** (Rectangular In Pyramid) tried pre-computing every combination of independent U/V downscaling — not just (2,2),(4,4),(8,8) like a standard mip chain, but also (2,1),(4,1),(1,2),(1,4), etc. For a 256×256 texture this is a 8×8 = 64-level table versus 9 standard mip levels — memory cost roughly 50× a standard mip chain, which is why no modern GPU uses it. The alternative that stuck is the one derived above: keep the cheap standard mip chain, and use **multiple samples at a well-chosen single level** instead of **one sample at many precomputed levels**. This is a fast hardware approximation to **EWA (Elliptical Weighted Average)** — the mathematically exact anisotropic filter used by offline renderers (Arnold's `EWA` filter setting, RenderMan, Cycles), which traces the true footprint ellipse and Gaussian-weights every texel inside it. Hardware AF trades EWA's exactness for a bounded, cache-friendly sample count.

### Section 7: Why the Real-World Cost Is Lower Than It Looks

16× AF implies up to 16 bilinear samples × 4 texels = 64 texel reads per fragment — in theory 8× the cost of trilinear's 8 reads. In practice, published benchmarks show roughly 5–15% total frame-time cost for trilinear→16× AF, not 8×, for two reasons: **spatial coherence** (the 16 samples are closely spaced along the major axis, almost always landing in the same GPU texture-cache tile, so only the first sample is a true cache miss) and **adaptive N** (AF only takes as many samples as the local anisotropy ratio demands — a wall viewed head-on gets N≈1, costing the same as trilinear; only extreme grazing angles reach N=16). AF also degrades gracefully: if `||dpdx|| ≈ ||dpdy||` (square footprint), N≈1 and the result is identical to trilinear at no extra cost — meaning AF can be safely maxed out on every texture without a quality or performance penalty on surfaces that don't need it.

### Section 8: Quality Level Guidance

- **1× (off)**: correct for surfaces always viewed near head-on — ceilings in top-down games, UI, skyboxes (anisotropy ratio ≈1 always; AF would add cost for zero benefit).
- **2×–4×**: sufficient for walls at moderate angles; 4× is UE5's default and the de facto industry minimum for ground/floor textures.
- **8×–16×**: needed for ground/terrain viewed at shallow angles, racing-game roads, flight-sim runway approaches — any case where camera elevation angle stays low for sustained periods, pushing the anisotropy ratio past 8:1 or even past the 16:1 hardware ceiling (at which point even 16× AF leaves some residual blur on the far extreme, mitigated by fog/LOD/higher base resolution rather than more AF).

### Section 9: Dual Pipeline Setup

**Legacy OpenGL**: AF was never part of core — it shipped as the `GL_EXT_texture_filter_anisotropic` extension (universally supported on desktop hardware since ~2001; promoted into core as `GL_ARB_texture_filter_anisotropic` in OpenGL 4.6). The fixed-function pipeline had no shader access to derivatives at all — AF ran as opaque fixed hardware behavior with one texture parameter to tune it.

**Modern OpenGL:**
```c
float maxAniso = 1.0f;
glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);   // query hardware limit first
glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, maxAniso); // or min(desired, maxAniso)
```
Requires `GL_LINEAR` filtering as the base interpolation mode — AF takes *bilinear* samples, so point (`GL_NEAREST`) filtering gets no benefit from it at all. Sampler objects (`glGenSamplers`) are the modern, preferred way to hold this state, decoupled from the texture data — the same pattern Vulkan uses natively.

**Vulkan** treats AF as an explicit opt-in physical device feature, consistent with Vulkan's philosophy of assuming nothing:
```c
VkPhysicalDeviceFeatures enabledFeatures{};
enabledFeatures.samplerAnisotropy = VK_TRUE;      // at device creation
// ...
VkSamplerCreateInfo samplerInfo{};
samplerInfo.anisotropyEnable = VK_TRUE;
samplerInfo.maxAnisotropy    = physicalDeviceLimits.maxSamplerAnisotropy;
samplerInfo.mipmapMode       = VK_SAMPLER_MIPMAP_MODE_LINEAR;  // trilinear prerequisite
```
All sampling state — filter, mip mode, anisotropy, LOD clamp, wrap, comparison mode — lives in the `VkSampler` object, fully separate from the `VkImageView`; one image can be bound with many different samplers.

**DirectX 11/HLSL:** `D3D11_SAMPLER_DESC::Filter = D3D11_FILTER_ANISOTROPIC; MaxAnisotropy = 16;`

**Unreal Engine 5:** global floor set via Project Settings → Rendering → Textures → Anisotropic Filtering (default 4×); per-texture override via LOD Group (`TEXTUREGROUP_Terrain` typically 16×, `TEXTUREGROUP_UI` disables mips/AF entirely); scalability presets (Low/Medium/High/Epic) scale the global AF level automatically per hardware tier.

### Section 10: When Not to Use It

- **Shadow-map depth textures** — these use comparison sampling (`GL_TEXTURE_COMPARE_MODE = GL_COMPARE_R_TO_TEXTURE` / `VkSamplerCreateInfo::compareEnable`), returning a binary in-shadow result; AF's anisotropic sample placement doesn't produce a meaningful soft-shadow kernel. Use PCF (a regular grid of comparison taps) for soft shadows instead, and never combine `compareEnable` with `anisotropyEnable`.
- **Normal maps** — AF averages multiple sampled normal vectors, and the average of unit vectors is not itself a unit vector (e.g., `(1,0,0)` and `(0,1,0)` average to `(0.5,0.5,0)`, length ≈0.707). This darkens specular highlights unless corrected. Fix: always `normalize()` after remapping — `vec3 n = normalize(texture(uNormalMap, uv).xyz * 2.0 - 1.0);` — and most engines do use AF on normal maps in practice because this fix is standard and cheap.
- **Lookup-table textures** (color grading LUTs, tone-mapping curves) — these are addressed by color values, not by surface UVs; there is no meaningful screen-space derivative, so AF would spread samples along a geometrically meaningless "major axis."
- **Skyboxes/cubemaps** — viewed from inside at a near-constant perpendicular angle; anisotropy ratio ≈1 always, so AF adds cost for no benefit.

---

## Pitfalls

**Pitfall 1: Enabling AF with `GL_NEAREST` filtering.** Symptom: no visible improvement — AF's multiple samples are still each a sharp point-sample, so the blocky artifact persists. Fix: AF requires `GL_LINEAR`/`GL_LINEAR_MIPMAP_LINEAR` as the base filter mode first.

**Pitfall 2: Enabling Vulkan AF without the device feature.** Symptom: validation layers report `anisotropyEnable is VK_TRUE but the samplerAnisotropy feature is not enabled` (or silent undefined behavior/crash without validation layers on). Fix: query `VkPhysicalDeviceFeatures::samplerAnisotropy`, then explicitly set it `VK_TRUE` in `VkDeviceCreateInfo::pEnabledFeatures` before sampler creation.

**Pitfall 3: Expecting AF to fix low source-texture resolution.** Symptom: floor still looks muddy at distance even with 16× AF enabled. Fix: AF preserves detail that already exists in the texture; it cannot invent sub-texel detail. If the issue is a 256×256 texture stretched over 50 meters, the fix is a higher-resolution source, texture streaming, or accepting the limit — not more AF.

**Pitfall 4: Not clamping desired AF level to the hardware maximum.** Symptom: `GL_INVALID_VALUE` or silent clamping on GPUs with a lower max (rare on desktop, common on older mobile/integrated GPUs); in Vulkan, leaving `maxAnisotropy` at its zero-initialized default while `anisotropyEnable = VK_TRUE` triggers a validation error or undefined sampler behavior. Fix: always query the hardware max (`GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT` / `VkPhysicalDeviceLimits::maxSamplerAnisotropy`) and clamp your desired value to it.

**Pitfall 5: Using AF without mipmaps generated.** Symptom: some improvement over bilinear, but reduced — the minor-axis LOD selection collapses to level 0 because no higher level exists, so none of the multi-level benefit is available, and non-AF aliasing at far distances (which trilinear alone would have fixed) can reappear. Fix: the correct order is always `glTexImage2D` → `glGenerateMipmap` → set filters including AF.

---

## What to Build

**Exercise 1 — Four-way filter comparison (project addition).** In `cg-work/projects/03-full-render-pipeline-game-structure`, extend the floor from L8E into four parallel strips, each using the same texture under a different filter configuration: (A) `GL_NEAREST`, (B) `GL_LINEAR` with no mips, (C) `GL_LINEAR_MIPMAP_LINEAR` with `GL_TEXTURE_MAX_ANISOTROPY_EXT = 1.0`, (D) the same trilinear setup with AF set to the hardware maximum. View all four receding into the distance at a shallow camera angle and describe, in your own words, the exact artifact each transition (A→B, B→C, C→D) eliminates.

**Exercise 2 — Reusable texture setup helper.** Write `setupSurfaceTexture(float desiredMaxAniso)` that, on the currently bound texture: calls `glGenerateMipmap`, sets trilinear MIN/bilinear MAG filters, sets wrap mode, queries the hardware AF maximum, and sets `GL_TEXTURE_MAX_ANISOTROPY_EXT` to `min(desiredMaxAniso, hardwareMax)`. Use this for every surface texture in future projects.

**Exercise 3 — Anisotropy ratio heat map.** Extend the LOD heat-map shader from L8E's exercises to also compute and visualize `N_raw = max(px,py)/min(px,py)` as a color (blue at N=1, green at N≈4, red at N≥16) on the floor from Exercise 1. Confirm the near floor reads blue (isotropic — AF barely matters there) and the far floor reads red (strongly anisotropic — exactly where AF has the largest visible effect).
