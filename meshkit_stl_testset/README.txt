MeshKit STL Test Set
====================

All files are ASCII STL and generated specifically as a small, deterministic
geometry/topology test collection.

Suggested order:
1. 01_cube.stl — baseline closed mesh
2. 02_sphere_low.stl, 03_sphere_high.stl — curved meshes and scale
3. 04_cylinder.stl, 05_cone.stl, 06_torus.stl — different surface/topology shapes
4. 07_open_cube.stl — boundary/open edges expected
5. 08_duplicate_face_cube.stl — duplicate triangle expected
6. 09_degenerate_triangle.stl — zero-area triangle expected
7. 10_disconnected_cubes.stl — two connected components expected
8. 11_nonmanifold_edge.stl — an edge incident to three triangles expected
9. 12_vertex_touching_cubes.stl — two shells with a coincident vertex

Important:
- The intentionally defective files are not valid watertight solids.
- STL stores triangles, not shared indexed vertices. A reader may initially
  represent each triangle corner separately; welding/vertex deduplication is
  therefore relevant even for the clean files.
- Compare MeshKit's outputs against the known construction, but account for
  the exact conventions used by its validators (especially vertex connectivity).
- These are synthetic test fixtures, not manufacturing-ready CAD parts.
