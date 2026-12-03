# L8A — Texture Mapping: The Whole Concept

---

## What Problem Texture Mapping Solves

A triangle mesh gives you geometry — the shape of a surface. It does not give you surface *detail*. A cube made of 12 triangles can be lit correctly with Phong shading, but every point on one face has the identical material: same color, same roughness, same bump pattern (none). Real surfaces are not uniform. A wooden crate has grain, nail heads, a painted stencil. A brick wall has mortar lines, chips, grime. A character's face has pores, freckles, stubble.

You have two ways to add that detail. One: subdivide the mesh into millions of tiny triangles and give each one its own color — geometrically impossible at real-time budgets, and even offline this wastes effort representing color variation (a property of the surface) as geometry (a property of shape). Two: keep the mesh coarse, and separately store the fine detail as a 2D image — a grid of colored pixels — then define a rule for how that image "wraps onto" the 3D surface.

That second approach is texture mapping. The image is the **texture**. The wrapping rule is the **UV mapping**. The lookup that happens at render time, converting a point on the 3D surface into a color from the image, is **texture sampling**.

## The End-to-End Idea

Every texture-mapped surface answers one question millions of times per frame: *for this point on the mesh, which pixel of the image do I read?*

The pipeline that answers it has four pieces, each covered in a dedicated lesson:

1. **UV coordinates** (L8B, L8C) — every vertex in the mesh is tagged with a 2D coordinate, `(u, v)`, in the range `[0,1]²`. This is the "address" of that vertex inside the texture image. The rasterizer interpolates these addresses across each triangle, so every fragment (candidate pixel) gets its own UV. Think of UV as the same idea as latitude/longitude on a globe: two numbers that let you address any point on a surface that doesn't naturally have a flat coordinate system.

2. **Texture sampling** (L8D) — a UV coordinate is a continuous, infinitely precise float pair. A texture is a finite grid of discrete pixels (**texels**). Converting a continuous address into a color read from a discrete grid is a reconstruction problem, and there's more than one way to do it: round to the nearest texel (blocky), or blend several nearby texels (smooth).

3. **Mipmapping** (L8E) — sampling breaks down specifically when a textured surface is small on screen (far away, or steeply angled). Many texels land inside one screen pixel, and picking or blending only a handful of them ignores the rest — causing shimmering, crawling artifacts as the camera moves. Mipmaps are a precomputed stack of the same texture at progressively lower resolutions, each one a correct pre-blurred average of the level above it, so the GPU can pick an already-blurred version that matches how small the surface appears.

4. **Anisotropic filtering** (L8F) — mipmapping blurs a texture equally in both directions, but a floor viewed at a shallow angle is compressed far more in the "receding into the distance" direction than in the "left-to-right" direction. A uniform blur either over-blurs the sharp axis or under-blurs the compressed one. Anisotropic filtering takes multiple samples along the stretched axis so each direction gets the amount of blur it actually needs.

## How It's Actually Used — A Concrete Walkthrough

Take a wooden crate mesh: six quad faces, 24 vertices (why 24 and not 8 is covered in L8C). An artist paints a 512×512 image of crate wood — planks, nail heads, a stenciled logo — in Photoshop or Substance Painter. In a 3D tool (Blender, Maya), the artist "unwraps" the cube: for each face, they assign UV coordinates to its four corners, deciding which quarter (or region) of the 512×512 image that face should read from. This is the UV mapping step — a one-time authoring decision, baked into the mesh data.

At runtime, the vertex shader passes each vertex's UV down to the rasterizer unchanged (or scaled, for tiling). The rasterizer interpolates UV across the triangle's interior using barycentric coordinates, handing each fragment its own UV. The fragment shader calls `texture(sampler, uv)` — one GLSL function call — and the GPU's texture unit does the rest: picks the right mip level, takes 1, 4, 8, or up to 64 texel samples depending on filter quality, blends them, and returns one RGBA color. That color becomes the crate's albedo at that fragment, which then feeds into whatever lighting model (Blinn-Phong, PBR) you're using.

Nothing about lighting changes. Texture mapping only answers "what color/roughness/normal does this point have" — a per-fragment material lookup that happens before shading math runs.

## Where This Lives in the Pipeline

**Legacy OpenGL (fixed-function, pre-3.0):** textures were configured with global state — `glEnable(GL_TEXTURE_2D)`, `glTexCoord2f(u, v)` issued per-vertex inside `glBegin`/`glEnd`, filtering set once via `glTexParameteri`. There was no shader; the GPU's fixed texture unit did sampling and blending (`GL_MODULATE`, `GL_DECAL`, etc.) with no programmable control.

**Modern explicit pipeline (OpenGL 3.3+ core, Vulkan, DX12, Metal):** UV is a vertex attribute (`layout(location=2) in vec2 aTexCoord`), interpolated by the rasterizer, and sampled explicitly in the fragment shader via a `sampler2D` uniform bound to a texture unit. In Vulkan/DX12, the sampling *state* (filter mode, wrap mode, anisotropy) is a separate object — `VkSampler` / `D3D11_SAMPLER_DESC` — decoupled from the image data itself, so the same texture can be sampled differently by different draw calls without re-uploading anything.

## Industry Context

- **Games:** every textured surface in every 3D game — UE5's material graph `Texture Sample` node, Unity's `Texture2D` + shader `sampler2D`, both ultimately compiling down to the same GPU texture-unit hardware.
- **Film VFX:** texture painting in Mari or Substance Painter authors UDIMs (numbered UV tile sets) for film-resolution assets; offline renderers (Arnold, RenderMan, Cycles) use the mathematically exact EWA (Elliptical Weighted Average) filter instead of hardware mipmaps/AF, trading render time for perfect anti-aliasing.
- **Product/automotive visualization:** PBR material textures (base color, roughness, normal) painted at UV-mapped panel level for photoreal car configurators.
- **Medical imaging:** 3D-reconstructed anatomy surfaces textured with photographic or scan-derived color data, UV-unwrapped the same way a game character is.
- **Tools development:** any DCC (Blender, Maya, Houdini) UV editor is literally a tool for authoring the mapping function `f: 3D surface → 2D texture space` described in L8B.

## What You'll Be Able to Do After This Theme

- Explain why a 3D position cannot be used directly as a texture coordinate, and what a UV parameterization actually is.
- Diagnose and fix the two most common "my texture looks wrong" bugs: vertical flip (OpenGL vs. image-file convention) and seam/duplication issues at mesh boundaries.
- Choose the correct filter mode (nearest, bilinear, trilinear, anisotropic) for a given use case, and explain why each one exists in terms of the problem it fixes.
- Set up mipmapped, trilinear, anisotropically-filtered textures correctly in OpenGL — and recognize the same concepts in Vulkan's `VkSampler` and UE5's texture LOD groups.
- Add a correctly textured crate/wall to `cg-work/projects/03-full-render-pipeline-game-structure`.

No formulas yet — that starts in L8B. This lesson is the map; the next five lessons are the territory.
