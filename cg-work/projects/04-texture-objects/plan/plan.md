I'm working on Project 4 in cg-work/projects/04-texture-objects/. It's a copy of
Project 3 (cg-work/projects/03-full-render-pipeline-game-structure/): FPS camera,
Blink-Phong, RAII Mesh/Shader classes, GameObject + Material + AABB collision.

GOAL: Learn (1) loading OBJ meshes with a parser I write myself, and (2) texture
mapping end to end, with number keys that switch filtering modes live so I can see
the differences: 1 = nearest, 2 = bilinear, 3 = nearest-mip-nearest,
4 = linear-mip-nearest, 5 = trilinear, 6 = trilinear + anisotropic,
7 (optional) = mip-level visualizer (each mip level a solid colour, uploaded by hand).

BEFORE ANYTHING: read CLAUDE.md, AI Lessons/progress.md, the texture lessons
AI Lessons/Oct14-L8A through L8F, and all of Project 3 and Project 4's source,
shaders and CMakeLists. Then analyze my models/ and textures/ folders yourself:
what each file contains, what's usable, what's missing.

== HOW TO TEACH ME (this is a learning exercise, not a build-it-for-me task) ==
- NEVER write full code or edit my files until I explicitly say "give me the code"
  or "write it". Default mode: explain the concept, tell me what to write and where
  (which file, which class, which function), give function signatures, pseudocode,
  or a 1–3 line hint at most. I write it, then you review what I wrote.
- One stage at a time. At the start of each stage: WHY it exists (what breaks
  without it), then HOW. At the end: tell me exactly what I should see on screen
  if it works, and the most likely bugs if it doesn't (exact symptom → cause → fix).
  Don't move to the next stage until I say it works.
- Ask me how much detail I want before deep explanations (per CLAUDE.md).
- Flag legacy vs modern patterns whenever relevant, and name the industry
  equivalent (Vulkan/DX12/Metal, Unreal/Unity, Blender, RenderDoc).
- When I review my own code, be a senior engineer: point out correctness issues,
  RAII/ownership problems, and structure, not just whether it compiles.
- You may build/run the project when I ask, to check my work.

== ASSUME THIS ABOUT ME ==
I read the lessons, but I did NOT fully grasp OBJ files or mesh loading. This is my
chance to really understand them. Treat the OBJ section as the core of the project:
go slowly, open the actual file with me, and quiz me (short questions) before I
write the parser, to make sure the model in my head is right.

== Requirements (adjust if you see a better order, but explain why) ==
0. Assets + CMake. Analyze the folders. Add path compile definitions (MODEL_DIR /
   TEXTURE_DIR, like SHADER_DIR), vendor stb_image.h with its implementation in its
   own .cpp, and register new .cpp files. Explain why paths are baked in at compile
   time instead of being relative to the working directory.
1. OBJ concepts, no code: v / vt / vn / f lines, 1-based indices, the four face
   formats (f v, f v/vt, f v//vn, f v/vt/vn), and the key idea: OBJ indexes each
   attribute separately, while OpenGL needs ONE index per unique vertex → the
   (v,vt,vn) dedup map. Why seams force vertex splitting. Quiz me.
2. Loader v1: positions + triangular faces only (what my files contain). Render it
   in a flat colour. Compute local bounds at load time (to center/scale the model
   and fix AABB::fromTransform, which assumes a unit cube).
3. My models have no normals: compute face normals with a cross product (flat
   shading), then smooth per-vertex normals by accumulating and normalizing.
   Compare the two. Discuss winding order and GL_CULL_FACE.
4. Loader v2: full v/vt/vn faces with dedup. Test on a model that has UVs + normals
   (Blender Suzanne or Keenan Crane's "spot"). Check vertex counts before/after
   dedup so I can see it working.
5. Refactor Mesh to a `Vertex { pos, normal, uv }` struct with sizeof/offsetof
(uv unused for now). The scene must look IDENTICAL to Project 3 afterward.
6. UVs on the cube faces and a proper tiled ground plane (the P3 ground is a
   scaled cube, so UVs would stretch). Debug step: output vec3(vUV, 0) as colour.
7. Texture RAII class, simplest form: stb load, flip, GL_UNPACK_ALIGNMENT,
   glTexImage2D, GL_LINEAR, no mips, GL_REPEAT. Bricks on cubes, floor on the plane.
   Sampler uniform = texture UNIT, not texture ID.
8. Keys 1–2 (nearest vs bilinear) using glTexParameteri. Show the current mode in
   the window title. Teach magnification (walk up to a cube) vs minification
   (look at the far floor).
9. Mipmaps: glGenerateMipmap + keys 3–5. Point out the mip band lines in key 4 and
   blur in key 5. Explain the texture-completeness black-texture bug.
10. Refactor filtering to sampler objects (glGenSamplers / glBindSampler) and
    explain why this is the modern model (VkSampler, D3D12 samplers, MTLSamplerState).
11. Key 6: anisotropic. I'm on macOS (OpenGL 4.1 max), so it's the
    GL_EXT_texture_filter_anisotropic extension. Check whether my glad has the
    constants and query the max anisotropy.
12. (Optional) Key 7 mip visualizer.

At the end: suggest what I should log via /mark-learned into progress.md.

you do not need to do these stages in order these are just he requirements of what i want done. The order will change as i learn through this project. 
