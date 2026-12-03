# L8E — Mipmapping: The Chain, Generation, and Level Selection

---

## The Problem Without This Concept

L8D established that minification aliasing is fundamentally a sampling-rate problem: when a screen pixel's footprint covers many texels, sampling only 1 (nearest) or 4 (bilinear) of them discards the rest, producing flicker as the camera moves. The correct fix — averaging every texel in the footprint — can't be computed fresh every frame for every pixel at every distance; it's too expensive. Mipmaps solve this by precomputing the average at a fixed set of scales ahead of time, so the GPU only has to *pick* the right precomputed level at render time, not *compute* a new average.

This lesson covers three things: how distance maps to footprint size and why that violates Nyquist, the exact structure/cost/generation of the mip chain, and how the GPU automatically picks which level to use for a given fragment.

---

## Part A — Theory

### Section 1: Why Aliasing Gets Worse With Distance

For a fragment, the **texel footprint** is the region of texture that one screen pixel covers. For a surface viewed head-on, this is approximately square; viewed at an angle, it elongates (the anisotropic case — L8F). Treating it as square for now: footprint side length (in texels) = texture width × (UV change per screen pixel).

As distance d increases, perspective compresses the surface in screen space — pixels-per-meter falls roughly as `1/d`. If the texture has T texels/meter, the footprint in texels/pixel grows roughly linearly with distance: `texels_per_pixel ≈ T × d × θ / W` (θ = FOV, W = screen width in pixels). A checkerboard with 2-texel stripes (max possible texture frequency: 0.5 cycles/texel) violates the Nyquist condition as soon as the footprint exceeds 1 texel/pixel — meaning the *finest* texture detail aliases first, at relatively close range, while coarser patterns (8-texel stripes) only alias once the footprint exceeds 8 texels/pixel. This is why a distant textured surface first loses its finest detail and only looks progressively blurrier as distance increases further — aliasing is progressive by frequency, not a single on/off threshold.

**Worked threshold example.** 512×512 texture (256 texels/m) on a 2m×2m surface, 1920×1080 screen, 60° FOV. Pixels/meter at distance d: `1920/(1.155×d) ≈ 1662/d`. Texels/pixel: `256/(1662/d) ≈ 0.154×d`. A stripe pattern with period 8 texels (frequency 0.125 cycles/texel) starts aliasing when footprint > 8: `0.154d > 8 → d > 51.9m`. The finest possible 2-texel-period detail starts aliasing far sooner: `0.154d > 2 → d > 13.0m`. At the first threshold (d=52m), the needed mip level is `log2(8.01) ≈ 3` — exactly where the chain should hand off.

The correct area-averaged color for footprint F is the mean of all F² texels in it; the mip at level k is precisely this average for `F = 2^k` texels, so the correct level for footprint F is `k = log2(F)`.

### Section 2: Mip Chain Structure

"MIP" comes from Latin *multum in parvo* — "much in a small place." Starting from a 512×512 base (level 0), each level halves both dimensions until reaching 1×1:

| Level | Size | | Level | Size |
|---|---|---|---|---|
| 0 | 512×512 | | 5 | 16×16 |
| 1 | 256×256 | | 6 | 8×8 |
| 2 | 128×128 | | 7 | 4×4 |
| 3 | 64×64 | | 8 | 2×2 |
| 4 | 32×32 | | 9 | 1×1 |

Number of levels = `floor(log2(max(W,H))) + 1` → for 512: `floor(9)+1 = 10`. Non-square textures halve each dimension independently and floor at 1 (e.g., 512×128 → 256×64 → ... → 2×1 → 1×1), with the level count still `floor(log2(max(W,H)))+1`.

**Memory cost — the exact 1/3 rule.** Total texels across all levels:
```
Total = W×H × (1 + 1/4 + 1/16 + 1/64 + ...) = W×H × Σ(1/4)^k = W×H × 1/(1-1/4) = W×H × 4/3
```
A full mip chain costs **exactly 1/3 more** than the base texture, regardless of texture size (the series converges extremely fast — a 3-level chain already gives 21/16 = 1.3125, within 1.6% of the 4/3 = 1.3333 limit). A 512×512 RGBA8 texture (1 MB) costs 1.33 MB with full mips — 333 KB overhead.

### Section 3: Generating a Level — the Box Filter

`glGenerateMipmap`'s default algorithm: each texel at level k+1 is the unweighted average of a 2×2 block from level k:
```
T[k+1][j][i] = (T[k][2j][2i] + T[k][2j+1][2i] + T[k][2j][2i+1] + T[k][2j+1][2i+1]) / 4
```
This is a **box filter** — simple, fast, but not optimal: its frequency response has sinc-like side lobes causing mild ringing near sharp edges, and the error compounds slightly at each successive level. Production tools (Substance Painter, Photoshop plugins) often use better kernels — **Lanczos**, **Kaiser window**, or **Mitchell-Netravali (bicubic)** — which look at wider neighborhoods (e.g., 6×6 for Lanczos) and produce visibly cleaner results, especially at mid-chain levels (2–4) where quality differences are most apparent.

**Worked example.** 4×4 base:
```
Row 3: 0.8 0.6 0.4 0.2     Row 2: 0.7 0.5 0.3 0.1
Row 1: 0.6 0.4 0.2 0.0     Row 0: 0.5 0.3 0.1 0.0
```
Level 1 (2×2), averaging each 2×2 quadrant: `T1[0][0]=(0.5+0.6+0.3+0.4)/4=0.450`, `T1[0][1]=(0.1+0.2+0.0+0.0)/4=0.075`, `T1[1][0]=(0.7+0.8+0.5+0.6)/4=0.650`, `T1[1][1]=(0.3+0.4+0.1+0.2)/4=0.250`. Level 2 (1×1): `(0.450+0.075+0.650+0.250)/4 = 0.35625` — which exactly matches the grand average of all 16 base texels (sum 5.7 / 16 = 0.35625 ✓), confirming the terminal 1×1 level is always the global mean.

### Section 4: Power-of-Two and Upload Paths

**Legacy OpenGL (pre-2.0)**: textures *had* to be power-of-two — mipmap halving needs even dimensions at every level, and NPOT textures either weren't supported or lost mipmap/wrap capability entirely (clamp-only). **Modern core profile (3.2+)**: NPOT is fully supported, with odd dimensions simply rounding down on halving. **OpenGL ES 2.0 / WebGL 1.0** still restrict mipmaps to power-of-two. Best practice regardless: author at power-of-two sizes unless there's a specific reason not to.

```c
// Standard path:
glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
glGenerateMipmap(GL_TEXTURE_2D);   // must come after upload, texture still bound
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

// Manual path (pre-generated, higher-quality mips):
glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 512, 512, 0, GL_RGBA, GL_UNSIGNED_BYTE, data_L0);
glTexImage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, data_L1);
// ... through 1×1, no glGenerateMipmap call

// Range control (texture streaming):
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL,  5);  // only levels 0-5 usable
```
Unreal Engine 5's texture streaming raises `TEXTURE_BASE_LEVEL` under memory pressure (dropping high-res mips 0–1) and lowers it again as the player approaches an object — exactly this mechanism.

Production textures are usually **compressed** (BC1/DXT1: 4 bits/texel; BC7: 8 bits/texel, high quality) — each mip level compressed independently, decompressed by dedicated GPU hardware at effectively zero extra cost versus reading uncompressed data of the same bandwidth. Combined with the 4/3 mip overhead, a BC7 2048×2048 texture with full mips costs roughly the same memory as an uncompressed 1024×1024 texture with none.

### Section 5: Automatic LOD Selection — UV Derivatives

The GPU needs to pick which mip level matches the current footprint. It processes fragments in 2×2 screen-space quads specifically so it can compute **derivatives** — how fast a quantity changes between adjacent pixels:
```
dFdx(uv) ≈ UV(x+1,y) - UV(x,y)     // UV change moving 1 pixel right
dFdy(uv) ≈ UV(x,y+1) - UV(x,y)     // UV change moving 1 pixel up
```
Available in GLSL fragment shaders as built-ins `dFdx()`/`dFdy()`. Scaling to texel space (multiply each component by texture width/height):
```
dx = dFdx(uv) × vec2(W,H);   dy = dFdy(uv) × vec2(W,H)
px = length(dx);  py = length(dy)
p  = max(px, py)                 // conservative: the worse axis sets the level
LOD = log2(p)
```
Using `max` (not `min` or an average) ensures the chosen level is adequate for whichever axis has the larger footprint — using `min` would under-blur the faster-changing axis and let aliasing back in. This same `max`-based formula is exactly what breaks down for elongated (anisotropic) footprints, motivating L8F.

**Worked example.** Fragment at (100,200); neighbor UVs: right-neighbor UV=(0.410,0.600), top-neighbor UV=(0.400,0.620), current UV=(0.400,0.600). Texture 512×512.
```
dFdx(uv) = (0.010, 0.000);  dFdy(uv) = (0.000, 0.020)
dx = (5.12, 0.00);  dy = (0.00, 10.24)        [× 512]
px = 5.12;  py = 10.24
p = max(5.12, 10.24) = 10.24
LOD = log2(10.24) = log2(8) + log2(1.28) = 3 + 0.357 = 3.357
```
Trilinear blends 64.3% level 3 (32×32) + 35.7% level 4 (16×16 — wait, for a 512-base: level 3 = 64×64, level 4 = 32×32) matching this fragment's ~10-texel footprint reasonably well.

**LOD bias and explicit control:**
```c
glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, bias);  // + = blurrier, - = sharper (more aliasing risk)
```
```glsl
vec4 c = texture(uTex, uv, bias);          // automatic LOD + bias offset
vec4 c = textureLod(uTex, uv, explicitLOD); // bypass automatic LOD entirely
```
`textureLod` with a fixed LOD=0 everywhere defeats the whole point of mipmapping — it forces full resolution at every distance, reintroducing the exact aliasing mipmaps exist to prevent. Use it only when you have a specific reason (shadow maps always want level 0; custom LOD schemes; sampling inside divergent branches, below).

**The 2×2 quad constraint**: derivatives only exist in fragment shaders (not vertex/compute — compute shaders must use `textureLod` explicitly since there's no fragment quad to difference against), and are **undefined inside non-uniform branches** — if fragments within the same 2×2 quad take different `if/else` paths, the derivative (and therefore the LOD) is implementation-defined, often collapsing to LOD=0 and causing surprise aliasing. Fix: sample before branching, or pre-compute LOD with `textureQueryLod()` and pass it explicitly to `textureLod()` inside the branch.

### Section 6: Dual Pipeline and Industry Context

**Legacy fixed-function**: no visibility into derivatives at all — the driver's fixed texture unit computed LOD internally with no shader-level access or control.

**Modern pipeline**: `dFdx`/`dFdy` are directly programmable, letting you visualize or override LOD selection — the same derivative machinery that powers parallax occlusion mapping, screen-space AO sample scaling, and TAA. In Vulkan/DX12, mip range and bias live in the sampler object (`VkSamplerCreateInfo::minLod/maxLod/mipLodBias`), decoupled from the image.

**Film/offline rendering** doesn't use discrete mip levels at all — Arnold, RenderMan, and Cycles use **EWA (Elliptical Weighted Average)** filtering, which continuously and exactly integrates over the true elliptical footprint rather than snapping to power-of-two precomputed levels; too expensive for real time but the "ground truth" that hardware mipmapping approximates.

---

## Pitfalls

**Pitfall 1: Thinking distance shimmer is a shader logic bug.** Symptom: adjusting lighting/color math does nothing to fix it. Fix: it's a sampling-rate problem — check mipmaps are generated and `MIN_FILTER` is `GL_LINEAR_MIPMAP_LINEAR`; no shader math change will help.

**Pitfall 2: `glGenerateMipmap` called before uploading level 0.** Symptom: close-up looks fine (level 0 correct); as the surface recedes, garbage/random pixels appear — every other level was generated from uninitialized memory. Fix: always upload level 0 via `glTexImage2D` first, then call `glGenerateMipmap` while still bound.

**Pitfall 3: NPOT textures with mipmaps in WebGL 1.0 / GLES 2.0.** Symptom: correct up close, disappears or renders black at any minified distance. Fix: pad to power-of-two dimensions, or drop mipmapping entirely for that texture (bilinear + `GL_CLAMP_TO_EDGE` only).

**Pitfall 4: `textureLod(sampler, uv, 0.0)` used for ordinary surface textures.** Symptom: perfectly sharp close up, severely aliased/shimmering at any distance — automatic mip selection has been disabled entirely. Fix: use plain `texture(sampler, uv)` for surface textures; reserve explicit LOD for shadow maps or divergent-branch workarounds.

**Pitfall 5: `dFdx`/`dFdy` sampling inside non-uniform flow control.** Symptom: incorrect or inconsistent mip selection exactly at the boundary of a conditional branch. Fix: move the texture sample before the branch, or use `textureQueryLod` + `textureLod` to pass an explicitly pre-computed LOD into the branch.

**Pitfall 6: LOD bias applied to a shadow-map sampler.** Symptom: large incorrect-shadow regions (Peter-panning) because the depth comparison is reading a blurred, lower-resolution depth value instead of the exact stored depth. Fix: force shadow samplers to level 0 always — `GL_TEXTURE_MAX_LEVEL = 0` and `textureLod(shadowMap, uv, 0.0)` for the comparison.

---

## What to Build

**Exercise 1 — Mip chain by hand.** For the 4×4 texture in Section 3, you've already seen levels 1 and 2 computed. Verify the 1×1 level matches the global average of all 16 base texels, and compute the exact total-texel-count ratio for this specific 3-level chain (21/16) versus the theoretical infinite-chain limit (4/3) — show the percentage gap.

**Exercise 2 — Memory budget.** For a 2048×2048 RGBA8 (4 bytes/texel) texture: compute (a) base size, (b) full mip chain size using the exact 4/3 multiplier, (c) the same texture as BC7-compressed (1 byte/texel) with no mips, (d) BC7 with full mips. Which configurations fit under a 2 MB budget?

**Exercise 3 — Mip-level heat map and project addition.** In `cg-work/projects/03-full-render-pipeline-game-structure`, enable mipmapping on the textured crate/wall from L8D (`glGenerateMipmap` + `GL_LINEAR_MIPMAP_LINEAR`). Then write a fragment shader that visualizes the computed LOD as a color ramp (blue at LOD≤0 through red at LOD≥4, using `dFdx`/`dFdy` directly per Section 5) and apply it to a floor plane receding into the distance. Confirm visually that the color bands match where shimmering disappeared compared to the non-mipmapped version.
