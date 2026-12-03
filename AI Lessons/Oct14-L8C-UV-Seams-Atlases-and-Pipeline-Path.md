# L8C — UV Seams, Atlases, and the Pipeline Path

---

## The Problem Without This Concept

UVs are assigned to vertices, but fragments are not vertices — millions of fragments get generated from just 3 vertices per triangle, and each needs its own UV. How does a UV value "travel" from a vertex to a fragment shader, and why does naive interpolation break on geometry viewed at an angle? Separately: closed surfaces (a sphere, a cube) cannot be unwrapped to a flat texture without cuts — what does that cost in vertex count, and what do you do when many objects need to share one texture efficiently? This lesson covers all three: the pipeline path, seams, and atlases.

---

## Part A — Theory

### Section 1: UV as a Vertex Attribute

In the VBO, UV lives alongside position and normal as an interleaved attribute:

```
[x  y  z  |  nx  ny  nz  |  u  v]   per vertex
```

8 floats per vertex × 4 bytes = 32-byte **stride**. UV starts at byte offset 24 (after 6 floats of position+normal):

```c
glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 32, (void*)24);
glEnableVertexAttribArray(2);
```

Getting stride/offset wrong is the single most common VBO bug — the GPU reads the wrong bytes as UV, producing garbled, chaotic texture coordinates.

The vertex shader receives UV and forwards it:

```glsl
layout(location = 2) in vec2 aTexCoord;
out vec2 vTexCoord;
void main() {
    gl_Position = uMVP * vec4(aPosition, 1.0);
    vTexCoord = aTexCoord;   // interpolated by the rasterizer
}
```

`out vec2 vTexCoord` is a **varying** — a signal that the rasterizer interpolates across the triangle and delivers per-fragment.

### Section 2: Barycentric Interpolation

For a fragment point P inside triangle (A, B, C):

```
P = λ_A·A + λ_B·B + λ_C·C,   λ_A + λ_B + λ_C = 1,   all λ ≥ 0
```

λ_A = 1 at vertex A, 0 along opposite edge BC; symmetric for B, C. The rasterizer computes:

```
UV_fragment = λ_A·UV_A + λ_B·UV_B + λ_C·UV_C
```

### Section 3: The Perspective Problem

This is subtler than it looks. The rasterizer works in **screen space** — the projected, perspective-divided 2D coordinates. Barycentric weights computed there are based on *projected* positions, not original 3D positions.

For a head-on triangle, screen-space barycentric interpolation gives correct UVs. For a triangle receding into the distance (a floor, a road), the screen-space midpoint does **not** correspond to the 3D midpoint — perspective compresses the far vertex more than the near ones. Naively interpolating UV linearly in screen space produces a visible "tent fold" or diagonal crease in the texture at steep viewing angles.

**The fix:** interpolate `u/w`, `v/w`, and `1/w` linearly in screen space (w = clip-space w, the pre-division depth), then recover the true UV per-fragment by dividing: `u = (u/w interpolated) / (1/w interpolated)`. Dividing by w "undoes" the perspective distortion for the interpolation weights — equivalent to interpolating in 3D before projecting.

Modern OpenGL core profile performs this **automatically** for every `out` variable — you write no extra code. Legacy fixed-function OpenGL made this a hint: `glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST)` forced correct interpolation; `GL_FASTEST` used the cheaper, visibly-wrong affine interpolation — some old hardware defaulted to fast and textures visibly warped at angles. In modern GLSL you can explicitly request the old affine behavior with `noperspective out vec2 vTexCoord;` — correct for screen-space effects (motion blur vectors) but wrong for surface UVs.

### Section 4: Fragment Shader Sampling

```glsl
in vec2 vTexCoord;              // perspective-correct, from rasterizer
uniform sampler2D uAlbedo;
void main() {
    fragColor = texture(uAlbedo, vTexCoord);
}
```

`texture(sampler, uv)` automatically applies the active filter mode, wrap mode, and mip-level selection (L8D, L8E). Binding a texture to a sampler uniform requires both a texture-unit bind and an explicit uniform value:

```c
glActiveTexture(GL_TEXTURE0);
glBindTexture(GL_TEXTURE_2D, texID);
glUniform1i(glGetUniformLocation(program, "uAlbedo"), 0);  // "use unit 0"
```

### Section 5: Why Seams Are Unavoidable

A closed 3D surface (sphere, cube) is continuous with no edges. But it has curvature — to lay it flat, you must tear it, exactly like peeling an orange and flattening the peel (it tears or stretches). Those tears, at specific mesh edges, are **UV seams**: a seam edge is continuous in 3D (both triangles share the same vertex position) but discontinuous in UV space (each side assigns different UV coordinates to that shared position).

**The concrete cost: vertex duplication.** In indexed rendering, one index = one fixed bundle of {position, normal, UV}. At a seam, the 3D position matches on both sides but the UV differs — there is no way to say "this index uses position A but a different UV depending on which triangle references it." You need two separate VBO entries: same position, same normal, different UV.

**Cube example.** A cube has 8 corners in 3D, but needs **24 vertices** in the VBO: 6 faces × 4 corners, because each face is UV-independent and each corner is shared by 3 faces, each assigning a different UV. Without UV, only 8 vertices would be needed — seams cost the extra 16.

### Section 6: UV Islands and Placement

Cutting along seams and unfolding produces disconnected flat patches — **UV islands**. Rules: islands must not overlap (unless intentionally, for symmetric meshes sharing one texture region) and must fit within `[0,1]²`.

**Visual placement**: put seams on hard geometric edges (a cube's corners) or hidden regions (back of a head, inside an armpit) — a seam across a smoothly curved visible surface creates a visible texture discontinuity.

**Filtering interaction**: at a seam boundary, bilinear/mip filtering cannot "reach across" into the neighboring island even though the 3D surface is continuous there — this can produce a thin visible seam line, especially at lower mip levels where the filter kernel is larger relative to the island's edge.

Seam placement also affects normals: at a hard-edge cube corner, the three adjacent faces naturally have different face normals — since the corner vertex is already duplicated for UV, giving it a per-face normal too costs nothing extra.

### Section 7: UV Atlases

An atlas (a.k.a. texture atlas, sprite sheet) packs multiple surfaces' textures into one image, so many draw calls share a single texture bind — important because rebinding a texture is a GPU state change, and 200 objects × 60fps × individual binds is real overhead.

Each mesh's UVs address a sub-region instead of the full `[0,1]²`:
```
Crate: UV ∈ [0.0, 0.5] × [0.0, 0.5]     Barrel: UV ∈ [0.5, 1.0] × [0.0, 0.5]
Rock:  UV ∈ [0.0, 0.5] × [0.5, 1.0]     Wall:   UV ∈ [0.5, 1.0] × [0.5, 1.0]
```

**Texel density** — texels per world-space meter — determines perceived sharpness:
```
texel density (horizontal) = (u1 - u0) × T / W    [texels/meter]
```
Industry ranges: hero objects 512–1024 texels/m, background environment 128–256, far terrain 32–64. Mismatched density between adjacent surfaces at the same viewing distance looks visibly wrong (one sharp, one blurry).

**Worked check.** 1024×1024 atlas, wall panel UV region [0.0,0.5]×[0.0,1.0], world size 2m×4m: horizontal density = (0.5×1024)/2 = 256 texels/m; vertical = (1.0×1024)/4 = 256 texels/m — square and consistent. A crate lid with region [0.5,0.75]×[0.5,1.0] (256×512 texels) on a 0.5m×0.5m world surface gives 512 texels/m horizontal but 1024 texels/m vertical — a 2:1 stretch bug, because the UV region's aspect ratio (1:2) doesn't match the surface's aspect ratio (1:1).

**The atlas-specific failure: mipmap bleed.** Generating mipmaps downsamples the *entire* atlas. At a high mip level, each texel represents a large original area — potentially spanning across the border between two atlas regions, so a floor-adjacent crate samples floor color near its edge at distance. Fix: pad regions with border texels duplicating the edge color (at least `2^(max mip level used)` texels wide — often infeasible for a deep chain, so in practice: limit `GL_TEXTURE_MAX_LEVEL` for atlases, use a small 2–4 texel border, or inset UVs by `0.5` texel from each region boundary.

**The modern alternative: `GL_TEXTURE_2D_ARRAY`.** Instead of packing regions into one image, stack same-dimension textures addressed by a layer index:
```c
glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, 256, 256, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layerIndex, 256, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, data);
```
```glsl
uniform sampler2DArray uTexArray;
vec4 color = texture(uTexArray, vec3(vTexCoord, layer));
```
No mipmap bleed (each layer mips independently), no wasted packing space, simpler UVs (full `[0,1]²` per mesh). Use atlases when surfaces have genuinely variable sizes worth packing tightly or targeting older hardware; use texture arrays when surfaces normalize to one resolution or targeting Vulkan/DX12 (`VK_IMAGE_VIEW_TYPE_2D_ARRAY`).

---

## Pitfalls

**Pitfall 1: Wrong stride or offset in `glVertexAttribPointer`.** Mistake: miscounting bytes for a position+UV interleaved layout. Symptom: UV appears wildly wrong — stretched, randomly offset, or a "marble" pattern where UV tracks position because the GPU is reading position bytes as UV. Fix: stride = (floats per vertex) × 4; offset = (floats before this attribute) × 4 — compute on paper first.

**Pitfall 2: Forgetting `glEnableVertexAttribArray`.** Symptom: UV reads as (0,0) everywhere — the default for disabled attributes — producing a solid color from the bottom-left texel. Fix: always enable every attribute location you define.

**Pitfall 3: `noperspective` on a surface UV varying.** Symptom: flat/head-on geometry looks fine; a receding floor shows a visible kink or tear where affine and perspective-correct interpolation diverge most. Fix: remove `noperspective` from texture coordinate varyings; reserve it for genuinely screen-space quantities.

**Pitfall 4: Forgetting vertex duplication at seams.** Mistake: building a textured cube with only 8 vertices. Symptom: faces show mixed-up or averaged UVs — rasterizer interpolation blends the UVs intended for different faces because they share a vertex. Fix: 24 vertices for a textured cube, one self-contained UV set per face.

**Pitfall 5: Unintended overlapping UV islands.** Symptom: two unrelated surfaces display identical texture content; easy to miss on symmetric geometry where it can look accidentally correct. Fix: use the UV editor's overlap-highlight tool (Blender/Maya/3ds Max) and separate overlapping islands.

**Pitfall 6: Atlas mipmap bleed.** Symptom: colored fringes around a surface at distance, intensifying at lower mip levels. Fix: pad atlas regions 2–4 texels, limit `GL_TEXTURE_MAX_LEVEL`, or inset UVs by half a texel from region boundaries.

---

## What to Build

**Exercise 1 — Full interleaved VBO.** Write the complete VBO for a quad (4 vertices, 2 triangles, 6 indices) with position (3 floats) + normal (3 floats) + UV (2 floats): the `vertices[]` array, `indices[]`, all three `glVertexAttribPointer` calls with computed stride/offset, and the matching `glEnableVertexAttribArray` calls.

**Exercise 2 — Vertex count for a UV-mapped sphere.** A sphere with 16 longitude × 8 latitude divisions has 114 unique 3D positions (112 ring vertices + 2 poles) but needs a UV seam along one longitude line (duplicating all seam vertices) plus duplicated pole vertices (one per longitude segment, since each pole fans out to many different UVs). Estimate the total VBO vertex count and show your counting arithmetic.

**Exercise 3 — Atlas layout design.** Design a 512×512 atlas at 256 texels/m for: 4 wall panels (1m×2m each), 1 floor tile (1m×1m), 1 ceiling panel (2m×2m). For each surface compute required texel dimensions, propose a non-overlapping layout (give `[u_min,u_max]×[v_min,v_max]` per region), and state whether 512×512 is large enough — if not, give the minimum atlas size that fits everything.
