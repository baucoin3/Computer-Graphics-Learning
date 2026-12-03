# L8D — Texture Sampling: Nearest, Bilinear, Trilinear

---

## The Problem Without This Concept

A UV coordinate is a continuous float pair. A texture is a finite grid of discrete pixels (texels). You need a rule for turning a continuous address into a single color. The naive rule — round to the nearest texel — works fine when the texture is shown at or near its native size, but breaks in two opposite ways: it looks blocky when the surface is magnified (zoomed in), and it causes flickering, shimmering aliasing when the surface is minified (zoomed out, far away). This lesson derives why both failures happen and builds the two standard fixes: bilinear (within one resolution) and trilinear (blended across two mip-chain resolutions, previewed here, derived fully in L8E).

---

## Part A — Theory

### Section 1: Nearest-Neighbor Filtering

Given fractional texel coordinates `(tx, ty)`:
```
i = floor(tx + 0.5)   // round to nearest
j = floor(ty + 0.5)
result = texel[j][i]
```
Every fractional position within a 1×1 texel region returns the identical color. Correct uses: pixel art/retro games (the blocky look is intentional), data/lookup textures (interpolating between discrete category values is meaningless), and shadow-map depth comparison (you compare against exact stored depth, never an interpolated one).

```c
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
```

### Section 2: Why Minification Causes Aliasing — the Signal View

Think of a texture not as pixels but as a 2D **signal** with a frequency spectrum: a solid-color region is low frequency; a fine checkerboard is high frequency (one full light/dark cycle per 2 texels — the highest frequency a grid can represent).

**Nyquist-Shannon sampling theorem**: a continuous signal can be perfectly reconstructed from discrete samples only if the sample rate is at least twice the signal's highest frequency. Applied to rendering: the "signal" is the texture; the "sample rate" is one sample per screen pixel. When a surface is **magnified**, one screen pixel covers less than one texel — sampling is dense relative to texture frequency, Nyquist holds, no aliasing (just blur or blockiness depending on filter). When a surface is **minified**, one screen pixel covers many texels — say a 16×16 = 256-texel footprint — and nearest-neighbor still reads only 1 of those 256, discarding the rest. If that footprint is a checkerboard, the single sampled texel's color changes almost arbitrarily frame to frame as the camera moves a fraction of a pixel — this is **temporal aliasing**: not just a wrong color in one frame, but a flickering animation on a static surface.

**The mathematically correct fix at a given footprint size is area averaging**: average every texel inside the footprint. For a 16×16 checkerboard region exactly half black/half white: `average = (128×0 + 128×1)/256 = 0.5` — correct uniform gray, stable across frames, no flicker. The problem: the footprint size changes continuously with distance and angle, so computing a fresh average every frame for every pixel is too expensive for real time. This is exactly the problem mipmaps solve by precomputing averages at fixed power-of-two scales (L8E).

### Section 3: Bilinear Filtering — Full Derivation

Bilinear filtering looks at the 4 texels surrounding the fractional sample point and blends by distance — "bilinear" meaning linear interpolation in both axes, combined.

**Step 1 — locate the 4 surrounding texels.**
```
i = floor(tx);  j = floor(ty)       // bottom-left integer indices
fx = tx - i;    fy = ty - j         // fractional offsets, both in [0,1)
```
Surrounding texels: `T[j][i]` (bottom-left), `T[j][i+1]` (bottom-right), `T[j+1][i]` (top-left), `T[j+1][i+1]` (top-right).

**Step 2 — interpolate horizontally across each row:**
```
bottom = T[j][i]  ×(1-fx) + T[j][i+1]  ×fx
top    = T[j+1][i]×(1-fx) + T[j+1][i+1]×fx
```

**Step 3 — interpolate vertically between the two rows:**
```
result = bottom×(1-fy) + top×fy
```

**Step 4 — the combined formula:**
```
result = T[j][i]  ×(1-fx)(1-fy) + T[j][i+1]  ×fx(1-fy)
       + T[j+1][i]×(1-fx)fy     + T[j+1][i+1]×fx·fy
```
Verify weights sum to 1: `(1-fx)(1-fy)+fx(1-fy)+(1-fx)fy+fx·fy = (1-fy)[(1-fx)+fx]+fy[(1-fx)+fx] = (1-fy)+fy = 1`. ✓

**This is not an unweighted 2×2 average** — the weight for each texel is proportional to the sample point's proximity to it. At fx=fy=0 (exact texel center), one texel gets weight 1 and the others get 0. Only at fx=fy=0.5 do all four get equal 0.25.

**Worked numeric example.** 4×4 grayscale texture, `T[row][col]`, sampling UV (0.6, 0.6):
```
tx = 0.6×4 = 2.4,  ty = 0.6×4 = 2.4
i = 2, j = 2, fx = 0.4, fy = 0.4
T[2][2]=0.3 (BL), T[2][3]=0.1 (BR), T[3][2]=0.4 (TL), T[3][3]=0.2 (TR)

bottom = 0.3×0.6 + 0.1×0.4 = 0.18 + 0.04 = 0.22
top    = 0.4×0.6 + 0.2×0.4 = 0.24 + 0.08 = 0.32
result = 0.22×0.6 + 0.32×0.4 = 0.132 + 0.128 = 0.260
```
Compare to nearest-neighbor (rounds 2.4→2): `T[2][2] = 0.3`. Bilinear's 0.260 is a blend weighted toward 0.3, the closest texel (largest weight, 0.36).

**Bilinear fixes magnification** (smooth gradients instead of blocky squares) but **does not fix minification aliasing** — it still only reads 4 texels regardless of whether the footprint is 2×2 or 64×64 texels. 4 out of 4096 is still a wildly inadequate area average.

```c
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);  // bilinear, no mips
```
Default `GL_TEXTURE_MIN_FILTER` is `GL_NEAREST_MIPMAP_LINEAR`, which *requires* mipmaps — without generating them, the texture is reported incomplete and renders black. Always set both filter parameters explicitly.

### Section 4: Trilinear Filtering — Blending Across Mip Levels

Mipmaps (fully derived in L8E) are a precomputed stack of the texture at halved resolutions. Bilinear-with-mips alone (`GL_LINEAR_MIPMAP_NEAREST`) picks the single nearest mip level by rounding the computed LOD, then does bilinear within it. As the camera moves and LOD crosses an integer boundary, the displayed mip level suddenly jumps — a visible "pop" from sharp to blurry (or back).

**Trilinear** removes the pop by blending the two *adjacent* mip levels in proportion to the fractional part of LOD:
```
d_low = floor(LOD);  d_high = ceil(LOD);  frac = LOD - d_low
color_low  = bilinear(mip[d_low],  uv)
color_high = bilinear(mip[d_high], uv)
result = color_low×(1-frac) + color_high×frac
```
"Trilinear" = three linear interpolations: one bilinear (2D) pass within `d_low`, one bilinear pass within `d_high`, and one more linear blend between those two results — three dimensions of linear interpolation, over (u, v, mip level).

**Worked numeric example.** Level 0 is 4×4; level 1 (2×2) is its box-filtered average (derivation of the averaging itself is in L8E). Sampling UV (0.4, 0.3) at LOD = 0.6 (`d_low=0, d_high=1, frac=0.6`):
```
Bilinear from level 0: tx=1.6, ty=1.2, i=1,j=1,fx=0.6,fy=0.2
  bottom = 0.5×0.4+0.3×0.6 = 0.38;  top = 0.6×0.4+0.4×0.6 = 0.48
  color_low = 0.38×0.8 + 0.48×0.2 = 0.400

Bilinear from level 1 (2×2): tx=0.8, ty=0.6, i=0,j=0,fx=0.8,fy=0.6
  bottom = 0.550×0.2+0.150×0.8 = 0.230;  top = 0.750×0.2+0.350×0.8 = 0.430
  color_high = 0.230×0.4 + 0.430×0.6 = 0.350

Trilinear result = 0.400×0.4 + 0.350×0.6 = 0.160 + 0.210 = 0.370
```
At LOD 0.6, the result sits 60% of the way toward the blurrier level — correct, proportional blending.

**Texel cost**: bilinear reads 4 texels; trilinear reads 8 (4 from each adjacent level). On modern GPUs this doubling is nearly free — the 4+4 reads are spatially adjacent (high cache hit rate) and texture hardware pipelines are built exactly for this access pattern.

```c
glGenerateMipmap(GL_TEXTURE_2D);                                        // must come after upload, before filter setup
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); // trilinear
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);               // bilinear mag (mip modes invalid for MAG)
```
`MAG_FILTER` never uses mip modes — magnification always reads level 0, since you're zoomed *in*, not out.

### Section 5: Dual Pipeline Context

**Legacy OpenGL fixed-function**: filter mode was global per-texture state, no shader involvement — `glTexParameteri` plus fixed hardware texture units executing a hardcoded sample-and-blend (`GL_MODULATE`, `GL_DECAL`).

**Modern explicit pipeline**: filtering is still largely fixed-function hardware (the texture unit), but the *state* that configures it is explicit and, in Vulkan/DX12, decoupled into its own object — `VkSampler` (`VkSamplerCreateInfo::minFilter/magFilter/mipmapMode`) or `D3D11_SAMPLER_DESC::Filter` — separate from the image data (`VkImageView`), so one texture can be sampled with multiple different filter configurations without duplicating data.

---

## Pitfalls

**Pitfall 1: `GL_TEXTURE_MIN_FILTER = GL_LINEAR` without mipmaps.** Symptom: looks fine close up, still shimmers at distance — bilinear-only still reads just 4 texels regardless of footprint size. Fix: generate mipmaps and use `GL_LINEAR_MIPMAP_LINEAR`; `GL_LINEAR` alone is only acceptable when the surface is guaranteed to never minify.

**Pitfall 2: Forgetting to set `MIN_FILTER` explicitly.** The OpenGL default (`GL_NEAREST_MIPMAP_LINEAR`) requires mipmaps; without generating them, the texture is "incomplete" and renders solid black — one of the most common first-texture bugs. Fix: always set both `MIN_FILTER` and `MAG_FILTER` explicitly after creating a texture.

**Pitfall 3: `GL_LINEAR_MIPMAP_LINEAR` on `MAG_FILTER`.** Mip-mode constants are invalid for magnification; drivers typically silently fall back to `GL_LINEAR`, but this is undefined behavior you shouldn't rely on. Fix: `MAG_FILTER` must be `GL_NEAREST` or `GL_LINEAR` only.

**Pitfall 4: `glGenerateMipmap` called before uploading level 0, or `GL_LINEAR_MIPMAP_LINEAR` set with no `glGenerateMipmap` call at all.** Symptom: texture appears black specifically at any distance that triggers a mip lookup (i.e., any minified view), while close-up (level 0) looks fine. Fix: the correct order is always `glTexImage2D` → `glGenerateMipmap` → set filter parameters, with the texture still bound throughout.

**Pitfall 5: Confusing MSAA with texture anti-aliasing.** Symptom: enabling 4×/8× MSAA smooths jagged geometry edges but a distant floor texture still shimmers — MSAA resolves sub-pixel *geometry* coverage, not texture sampling; each fragment still takes one texture sample at one UV regardless of MSAA sample count. Fix: texture aliasing requires mipmaps + trilinear (+ anisotropic, L8F) — a completely separate fix from MSAA.

---

## What to Build

**Exercise 1 — Manual bilinear calculation.** For a 2×2 RGB texture `T[0][0]=red, T[0][1]=green, T[1][0]=blue, T[1][1]=yellow`, compute the bilinear sample at UV (0.3, 0.7) by hand: texel coordinates, `i,j,fx,fy`, the four weights (verify they sum to 1), and the final RGB result.

**Exercise 2 — Filter comparison scene (project addition).** In `cg-work/projects/03-full-render-pipeline-game-structure`, add a textured crate or wall quad using `loadTexture()` from L8B's exercise. Render it twice with two separate texture objects of the same image: one set to `GL_NEAREST`/`GL_NEAREST` (no mips), one set to `GL_LINEAR_MIPMAP_LINEAR`/`GL_LINEAR` (trilinear, mips generated). View both up close (magnified) and from a distance (minified) and note the four distinct visual states: blocky-sharp, blurry-smooth, aliased/shimmering, and stable.

**Exercise 3 — Mip-level color-coded debug texture.** Build a texture where level 0 is solid red, level 1 solid green, level 2 solid blue, level 3 solid yellow, uploading each level manually via `glTexImage2D(..., level, ...)`. Apply it to a floor quad receding into the distance with `GL_LINEAR_MIPMAP_LINEAR` set. The visible color bands reveal exactly which mip level the GPU selects at each distance — your first direct look at automatic LOD selection, which L8E derives in full.
