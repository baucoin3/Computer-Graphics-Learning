# Object Loading Stage — High-Level Plan

Scope for this stage: finish all geometry-generation work (procedural cube +
OBJ parser) before touching textures, filtering, or shaders. Two separate
pieces that both produce the same end product: a `Mesh`.

## Piece 1 — Primitive Cube

- New file: `src/Cube.h`.
- A factory function (not a stateful class) — e.g. `Mesh makeCube()` —
  that builds the same 8-vertex/36-index cube geometry P3 had inline in
  `main.cpp`, and returns it as a `Mesh` (relying on `Mesh`'s existing move
  constructor).
- A cube has no identity or per-instance variation — it's just a geometry
  generator. One `Mesh` can be shared by many `GameObject`s, each with its
  own `Transform`.

## Piece 2 — OBJ Parser

Must handle the general case, not just the position-only cow/teapot files:
normals and UVs need to work for any OBJ dropped in later (e.g. the future
v/vt/vn test model — Suzanne or Spot).

### OBJ file shape (recap)
- `v x y z`  — vertex position
- `vt u v`   — vertex UV coordinate
- `vn x y z` — vertex normal
- `f ...`    — face, referencing earlier entries *by 1-based index*

Four face formats, all must be supported:
- `f v`       (position only — cow.obj, teapot.obj)
- `f v/vt`    (position + UV)
- `f v//vn`   (position + normal)
- `f v/vt/vn` (position + UV + normal)

### The core problem: separate indices vs. one GL index
OBJ indexes position, UV, and normal *independently* per face-vertex. OpenGL
needs ONE index per unique (pos, uv, normal) combination — a GL vertex is an
atomic bundle, it can't reference three different arrays separately.

**Dedup map:** a hash map from the tuple `(v_index, vt_index, vn_index)` to
"the GL vertex index already assigned to this exact combination." While
scanning faces:
- If a (v, vt, vn) combination has been seen before → reuse its existing GL
  index.
- If not → assign it the next GL vertex index, build the combined
  `Vertex{pos, normal, uv}` from the three source arrays, and append it.

This also explains mesh seams: a vertex can share the same position but have
a different UV or normal depending on which triangle it's part of (UV seams,
hard edges) — that's legitimately two+ distinct GL vertices sharing one
position, not a bug.

### Missing-attribute handling (cow.obj / teapot.obj case)
These files have `v` and `f v` only — no `vt`, no `vn`. The general parser
still needs to produce a valid `Vertex{pos, normal, uv}` for them:
- No `vn` present → normals must be computed after parsing (face/cross-product
  normals, or accumulated + normalized per-vertex for smooth shading) —
  separate concern from parsing, but the loader needs to know when this step
  is required (i.e. when no `vn` lines existed in the file at all).
- No `vt` present → UV defaults to something safe (e.g. `(0,0)`) since
  texturing isn't wired up yet in this stage.

### Loader shape
- New file: `src/ObjLoader.h` (or `.h`/`.cpp` pair if parsing logic grows).
- Free function, e.g. `Mesh loadObj(const std::string& path)`, mirroring the
  cube factory function's shape.
- Internally: read line by line → branch on first token → accumulate
  `v`/`vt`/`vn` arrays → for each `f` line, parse whichever of the four
  formats is present, run the dedup-map step per face-vertex, emit a
  triangle's worth of GL indices.
- Output: same shape as the cube factory — a `Mesh` built from a
  `Vertex{pos, normal, uv}` array + an index array.

## Piece 3 — Integration (no renderer changes needed)

Both `makeCube()` and `loadObj(path)` just produce a `Mesh`. The existing
render loop in `main.cpp` already treats `Mesh` generically
(`obj.mesh->draw()`) and doesn't care where the mesh came from.

Flow:
1. Build `Mesh`es up front: one from `makeCube()`, one or more from
   `loadObj("cow.obj")` / `loadObj("teapot.obj")`.
2. Create `GameObject`s pointing at those meshes (non-owning `Mesh*`), each
   with its own `Transform` and `Material`.
3. No changes needed to the existing render loop.

## Explicitly out of scope for this stage
- Textures, samplers, filtering modes, shaders — all deferred to a later
  stage per `plan.md`'s requirements list.
- UV generation for the cube's own faces, and the tiled ground plane — also
  deferred (textures stage).
