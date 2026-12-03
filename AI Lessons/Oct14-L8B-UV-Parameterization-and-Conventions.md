# L8B — UV Parameterization and Coordinate Conventions

---

## The Problem Without This Concept

You have a 3D mesh and a 2D image. You need a rule that answers: for any point on the 3D surface, which pixel in the image should I read? Without a systematic answer, you have no textures — every polygon is flat-shaded at best. This lesson derives what that rule is, why raw 3D coordinates can't serve as it, and pins down the exact conventions (origin, axis direction, wrap behavior) that every subsequent lesson assumes.

---

## Part A — Theory

### What a 3D Surface Actually Is

A triangle mesh approximates a smooth surface. Mathematically, a smooth surface is a **2D manifold embedded in 3D space** — it locally looks flat everywhere you zoom in far enough, even though it curves globally. A sphere is not flat overall, but zoom into any tiny patch and it looks like a flat disc. This local flatness is why any small patch of a 3D surface can, in principle, be unrolled onto a flat plane without much distortion.

**Parameterization** is the process of defining coordinates on the surface that let you refer to any point with two numbers — the same way latitude and longitude describe any point on Earth with two numbers.

### The Mapping Problem

We want a function:

```
f(x, y, z) = (u, v)
```

Given a 3D point on the surface, it returns 2D coordinates `(u, v)` in `[0,1]²`, which are then used to look up a color in the texture image.

**Why not just use x, y, z directly?** Consider the front face of a cube: points have x ∈ [-1,1], y ∈ [-1,1], z = 1. Using (x, y) as UV works fine for this face. But the right face has x = 1, y ∈ [-1,1], z ∈ [-1,1] — if we reuse (x, y) as UV here, U is always 1.0 across the entire face: it collapses to a single vertical texture line stretched across the whole face. World-space coordinates only make good UVs for surfaces that happen to face exactly one world axis — everything else breaks.

**Forward vs. backward mapping.** Forward mapping asks: given a texel, where does it land on the 3D surface (like a projector). Backward mapping asks: given a point on the surface (a fragment), what texel do I read? This is what the GPU actually does — every fragment carries an interpolated UV, and the pipeline reads the texture at that address.

### The UV Space Defined

- **U** is the horizontal axis (legacy OpenGL calls it `S` — `glTexCoord2f(s, t)`)
- **V** is the vertical axis (legacy `T`)
- Both range 0.0 to 1.0, addressing the full texture regardless of its pixel dimensions

This range is **normalized and resolution-independent**. UV (0.5, 0.5) always means "texture center," whether the texture is 512×512 or 1024×1024. If UVs were pixel coordinates, every UV in every mesh would need recalculating whenever a texture's resolution changed — unworkable.

### OpenGL Origin: Bottom-Left

OpenGL defines (0,0) at the texture's **bottom-left**, (1,1) at **top-right**, V increasing **upward** — matching standard math convention (Y-up, first quadrant):

```
(0,1) ────── (1,1)
  │               │
  │   texture     │
  │               │
(0,0) ────── (1,0)
```

UV (0.5, 0.75) is 50% from the left, 75% from the **bottom** — in the upper half of the texture.

### How UV Maps to a Texel Position

For a texture of width W, height H and UV (u, v):

```
texel_x = u × W
texel_y = v × H
```

**Worked example**: 256×256 texture, UV = (0.3, 0.7):
```
texel_x = 0.3 × 256 = 76.8  → between columns 76 and 77
texel_y = 0.7 × 256 = 179.2 → between rows 179 and 180
```
Nearest-neighbor rounds to the closer integer; bilinear blends between the four surrounding texels (L8D covers the filter math). This fractional texel coordinate is the single quantity every filtering algorithm in this theme operates on.

### Wrap Modes: Outside [0,1]

UV values outside [0,1] are legal. The GPU applies a **wrap mode**:

**GL_REPEAT** (default) — tile infinitely: effective UV = `fract(uv)`.
```
u = 2.3  → fract(2.3)  = 0.3 → samples at 0.3 × W
u = -0.4 → fract(-0.4) = 0.6 → samples at 0.6 × W
```
This is how you tile a brick texture across a large wall: assign UVs (0,0) to (4,4) across a quad and the texture repeats 4× in each direction.

**GL_CLAMP_TO_EDGE** — UV clamped to [0,1] before lookup. `u = 1.5 → 1.0` (rightmost column); `u = -0.2 → 0.0` (leftmost column). Use when you don't want tiling and the edge color should extend outward.

**GL_MIRRORED_REPEAT** — tiles but mirrors alternating repetitions (`u ∈ [1,2]` reads mirrored as `2-u`). Produces seamless tiling for textures whose edges don't naturally match.

```c
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);       // U axis
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); // V axis
```

Tiling N times across a surface: multiply UV by N in the vertex or fragment shader (`vTexCoord = aTexCoord * uTilingFactor;`), with wrap mode set to `GL_REPEAT`.

### The Image-File vs. OpenGL Mismatch — and Why Textures Load Upside Down

All major raster formats (PNG, JPEG, BMP, TGA, DDS) store pixel rows **top to bottom**: row 0 is the visual top. This matches screen/UI conventions almost everywhere outside OpenGL.

OpenGL's texture convention has V=0 at the **bottom**. If you upload image file data directly to `glTexImage2D` with no correction, row 0 of the file (visual top) becomes OpenGL's row 0 (visual bottom of the texture) — the image is flipped vertically.

**Concrete trace.** A 4-row test image, visually: row 0 = RED (top), row 1 = YELLOW, row 2 = GREEN, row 3 = BLUE (bottom). Uploaded without correction, OpenGL row 0 (V=0, bottom) = RED. Sample at UV (0.5, 0.75) — 75% up from the bottom, near the visual top — expecting RED. `texel_y = 0.75 × 4 = 3.0` → row 3 → but OpenGL row 3 holds BLUE (the file's last row). Wrong: you expected the top-of-image color and got the bottom-of-image color.

**Fix 1 (recommended): flip at load time.**
```c
stbi_set_flip_vertically_on_load(1);  // call once before any stbi_load
unsigned char* data = stbi_load("texture.png", &w, &h, &channels, 0);
```
This reverses row order in memory once, so every subsequent UV lookup is correct with no further changes anywhere else in the codebase.

**Fix 2: flip in the shader** (`vec2 uv = vec2(vTexCoord.x, 1.0 - vTexCoord.y);`) — works, but adds per-fragment cost, risks double-flipping if combined with Fix 1, and does not correctly solve the related normal-map problem below.

**Fix 3: flip UV in the mesh data itself** (store `(u, 1-v)` at export time) — valid, some exporters do this automatically.

### DirectX Convention — and the Normal Map Green Channel

DirectX puts (0,0) at the texture's **top-left**, matching image-file storage directly — no flip needed in a DX pipeline. This is why DX-authored UVs look flipped if dropped into OpenGL without correction, and why some online tutorials show V=0 at the top.

This difference has a second, subtler consequence: **normal maps**. A normal map stores a surface normal `(nx, ny, nz)` as a color via `color = normal * 0.5 + 0.5`. The green channel stores `ny` — the "up" direction in tangent space. Because DirectX's V axis points opposite OpenGL's, the tangent-space Y axis derived from UV gradients also points opposite between the two conventions. A DirectX-convention normal map used unmodified in an OpenGL shader has its bumps read backwards: raised bricks appear as sunken grooves, with the error most visible under oblique lighting where specular highlights land on the wrong side of each bump.

Most normal maps sourced from DCC exports, Poly Haven, AmbientCG, and AAA game pipelines use the **DirectX convention** (because most engines target DX12/Vulkan). **Unity** defaults to OpenGL convention; **Unreal Engine 5** defaults to DirectX convention.

**Fix:** flip the green channel after sampling and remapping to [-1,1], then renormalize (filtering and compression both perturb vector length):
```glsl
vec3 n = texture(uNormal, vTexCoord).xyz * 2.0 - 1.0;
n.y = -n.y;           // DX → GL convention
n = normalize(n);
```

---

## Pitfalls

**Pitfall 1: Assuming UV (0,0) is the visual top-left.**
Mistake: treating UV origin as top-left (the DX/image-file convention) while actually in OpenGL. Symptom: texture appears vertically flipped — a face renders upside down. Fix: remember OpenGL's V=0 is the bottom; flip at load time with `stbi_set_flip_vertically_on_load(1)` and never flip anywhere else.

**Pitfall 2: Applying both stbi flip and `1.0 - v` in the shader.**
Mistake: calling `stbi_set_flip_vertically_on_load(1)` and also writing `uv.y = 1.0 - uv.y` in GLSL. Symptom: the two flips cancel out, which *looks* correct for this texture — until you load a texture from a different source (one that doesn't need the shader flip) or apply the same double-flip logic to a normal map's green channel, producing a confusing, inconsistent bug. Fix: standardize on exactly one flip location, applied uniformly to every texture in the project.

**Pitfall 3: Using a DirectX-convention normal map without correcting the green channel.**
Mistake: downloading a normal map from any DX-convention source and sampling it directly in an OpenGL shader. Symptom: lighting appears vertically inverted — bumps read as dents, most visible under side-lighting. Fix: `n.y = -n.y;` after remapping to [-1,1], or source a GL-convention map explicitly (Poly Haven labels both versions).

**Pitfall 4: UV values exactly at 1.0 with `GL_CLAMP_TO_EDGE`.**
Mistake: assigning UV = 1.0 to a corner vertex, expecting a clean sample of the last texel. Symptom: bilinear filtering samples just past the boundary and clamps, producing a faint color fringe from over-sampling the edge texel. Fix: for atlas regions where bleeding matters, inset UVs by `0.5 / texture_width`; for single full-coverage textures, UV = 1.0 is fine in practice.

---

## What to Build

**Exercise 1 — Texel-from-UV arithmetic.** For a 64×64 texture, compute `texel_x = u × 64` and `texel_y = v × 64` for UVs: (0,0), (1,1), (0.5,0.5), (0.125, 0.75), (0.333, 0.666). Which of these lands exactly on an integer texel boundary?

**Exercise 2 — Aspect-correct tiling.** A quad spans world-space (0,0,0) to (3,0,0) to (3,1,0) to (0,1,0) — 3m wide, 1m tall. You want to tile a 512×256 brick texture so individual bricks render as 0.25m × 0.125m squares on the wall. How many times should the texture tile horizontally and vertically? Write the 4 UV coordinates for the quad's corners. Show your arithmetic.

**Exercise 3 — Complete texture loading function.** Write `GLuint loadTexture(const char* path, bool flipVertically = true)` that: sets the stbi flip flag, loads via `stbi_load` (RGBA), uploads with `glTexImage2D`, calls `glGenerateMipmap`, sets `GL_LINEAR_MIPMAP_LINEAR`/`GL_LINEAR` filters, frees the stbi buffer, and reports load failures via `stbi_failure_reason()`. This is the function you will call for every texture in the project-03 work in L8D.
