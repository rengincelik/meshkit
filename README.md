# meshkit

![CI](https://github.com/rengincelik/meshkit/actions/workflows/ci.yml/badge.svg)

[**▶ Live demo: the viewer in your browser**](https://rengincelik.github.io/meshkit/)

![meshkit viewer highlighting open, non-manifold, flipped and degenerate triangles](docs/images/viewer-validation.png)

A small C++20 library, command-line tool and browser viewer that loads triangle meshes (STL and OBJ) and analyzes their geometry and topology. Everything is written from scratch: file parsing, vertex welding, edge adjacency, and the geometric measurements. The only dependencies are GoogleTest and `tl::expected`, and both are fetched by CMake.

**Status: early development.** The core pipeline works end to end (load, build topology, compute statistics, validate). JSON reports, CLI options, both file formats, slicing and the web viewer work. See the [roadmap](docs/ROADMAP.md).

```text
$ meshcheck data/cube_binary.stl
file:   data/cube_binary.stl
units:  unknown (source units not specified)

[statistics] passed
  face_count = 12
  welded_vertex_count = 8
  edge_count = 18
  surface_area = 6 model_units^2
  signed_volume = 1 model_units^3

[validation] passed
  boundary_edge_count = 0
  non_manifold_edge_count = 0
  inconsistent_winding_edge_count = 0
  component_count = 1
  euler_characteristic = 2
  is_watertight = 1
```

The same tool on a cube whose top face is missing says what is wrong and where:

```text
$ meshcheck data/open_cube.stl

[statistics] warnings
  surface_area = 5 model_units^2
  [warning] volume_unreliable: Volume not reported: the mesh must be closed and consistently oriented (4 boundary edge(s)).

[validation] warnings
  boundary_edge_count = 4
  is_watertight = 0
  [warning] boundary_edge: Edge (4, 5) belongs to only one face (open boundary).
  [warning] boundary_edge: Edge (4, 7) belongs to only one face (open boundary).
  [warning] boundary_edge: Edge (5, 6) belongs to only one face (open boundary).
  [warning] boundary_edge: Edge (6, 7) belongs to only one face (open boundary).
```

(Output shortened here. The tool also prints the full bounding box, all metrics and timings.)

## Usage

```text
meshcheck <file.stl|file.obj> [--json <file|->] [--max-issues N] [--help] [--version]
```

- `--json FILE` also writes the report as JSON. `--json -` writes JSON to stdout and suppresses the text report, so it can be piped into other tools.
- `--max-issues N` keeps at most N located issues per issue type (default 100). The totals stay exact in the metrics.

Exit codes, so scripts and CI can react to the result:

| Code | Meaning |
|---|---|
| 0 | No problems found (info-level findings such as several components do not count) |
| 1 | Problems found: an analysis reported warnings or failed |
| 2 | Tool error: bad arguments, unreadable or malformed file, JSON could not be written |

The JSON report (shortened; `meshcheck data/open_cube.stl --json - --max-issues 1`):

```json
{
  "schemaVersion": 1,
  "generator": "meshcheck 0.1.0",
  "subject": "data/open_cube.stl",
  "unitNote": "unknown (source units not specified)",
  "results": [
    {
      "analysisName": "validation",
      "status": "warnings",
      "elapsedSeconds": 0.00002,
      "metrics": [ { "name": "boundary_edge_count", "value": 4, "unit": "count" } ],
      "issues": [
        {
          "code": "boundary_edge",
          "severity": "warning",
          "message": "Edge (4, 5) belongs to only one face (open boundary).",
          "location": { "kind": "edge", "indices": [4, 5] }
        }
      ]
    }
  ]
}
```

Numbers are written so that reading them back gives exactly the same double. NaN and infinity become `null`. The field list is in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Web viewer

The same C++ core, compiled to WebAssembly and drawn with Three.js; no algorithm is rewritten in JavaScript. It shows the mesh, lets you select vertices, edges and faces, replays vertex welding, highlights the problems validation finds, and plays slicing step by step.

![Slicing in the viewer: the cutting plane and the closed outlines](docs/images/viewer-slicing.png)

```bash
emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release -DMESHKIT_BUILD_VIEWER=ON
cmake --build build-wasm -j
python3 -m http.server -d build-wasm/viewer/site 8000   # then open http://localhost:8000
```

Tried with Emscripten 3.1.58. Three.js is loaded from a CDN, so it needs a network connection. Design notes are in [docs/VIEWER.md](docs/VIEWER.md) (in Turkish).

## Slicing for the CFD solver

```bash
meshcheck data/cube_binary.stl --slice z=0.5 --slice-out block.txt --slice-unit 4 --slice-origin -2,-1
step_k --area-ratio 1 --re 25,50 --obstacles block.txt   # in cfd-simulation
```

The mesh is cut by an axis-aligned plane and the closed outlines are written as one
`u v` pair per line, with an empty line between outlines. `--slice-unit` is the solver's
inlet height in model units and `--slice-origin` is the model point where the step plane
meets the centreline. A vertex exactly on the plane counts as above it, so cutting at the
very bottom face of a part gives nothing. An outline that does not close is an error.

## What it does today

- **STL import**, ASCII and binary. The format is detected from the file size (`84 + 50 × triangles`), not from the header, because many exporters write `solid` at the start of binary files. Truncated files, NaN/Inf coordinates and malformed facets return an error instead of crashing.
- **OBJ import**: vertices (`v`) and faces (`f`) with all four reference forms (`a`, `a/t`, `a//n`, `a/t/n`), negative (relative) indices, and polygons, which are fan-triangulated keeping their winding. Texture coordinates, normals, groups, materials, lines and points are ignored. Errors name the line (`OBJ, line 12: ...`). The format is chosen by the file extension (`.stl` or `.obj`, any letter case), never guessed from the content. Fan triangulation is only correct for convex, planar polygons; a concave polygon is triangulated wrongly.
- **Topology**: STL stores every triangle with its own three vertices, so the first step welds coincident vertices (spatial hash grid, tolerance relative to the model size) and builds an edge table that records which faces use each edge and in which direction.
- **Statistics**: counts, bounding box, surface area and signed volume. The volume is only reported when the mesh is closed and consistently oriented; otherwise the tool says why it is not reported (for example `4 boundary edge(s)`) instead of printing a meaningless number.
- **Validation**: finds open (boundary) edges, non-manifold edges, inconsistently oriented faces (a flipped triangle), degenerate triangles and separate connected components. Every issue carries its location (edge or face index), and the totals stay exact even when the issue list is capped. It also reports the Euler characteristic, so a sphere-like surface gives 2 and a torus gives 0.

## Design choices

- **Non-destructive.** The loaded mesh is never modified. Welding is a derived mapping (raw vertex → welded vertex), so the original data stays exactly as it was in the file.
- **Scale-aware tolerances.** Welding uses `1e-6 × bounding-box diagonal`, never a fixed epsilon. The same cube scaled from 1e-3 to 1e6 gives the same result.
- **Honest about units.** STL and OBJ files do not carry units, so results are reported in `model_units` and the output says that the source units are unknown.
- **Numerically careful.** Sums use compensated (Neumaier) summation, and the volume is computed relative to the bounding-box center, so a mesh far from the origin does not lose precision.
- **Cancellation and progress from the start.** Every analysis takes a `std::stop_token` and an optional progress callback, so a future GUI can run them on a worker thread without freezing.
- **Decoupled results.** `AnalysisResult`, `Issue` and `Metric` live in their own `meshkit_report` target that does not know about meshes, so other tools can produce the same report format.

More detail, including how welding, the edge table, the volume calculation and the validation work, is in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), and a guided reading order for the source is in [docs/CODE_TOUR.md](docs/CODE_TOUR.md) (both in Turkish).

## Build and test

Requirements: CMake 3.24+, a C++20 compiler, and network access on the first configure (dependencies are fetched with `FetchContent`). Developed and tested with GCC 13 and Clang 18 on Linux. A GitHub Actions workflow builds and tests with both on every push (it has not run on GitHub yet at the time of writing).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/meshcheck data/cube_binary.stl
```

The test suite (191 GoogleTest tests, 210 with the viewer enabled, plus a smoke test for `meshbench`) covers the importers, topology, statistics, validation, the JSON writer, the command line and the error paths. It uses known geometry: a unit cube (area 6, volume 1), a tetrahedron, scaled and offset copies, and a torus, and deliberately broken meshes (open, flipped face, non-manifold edge, degenerate triangle, NaN coordinates, truncated files).

## Performance

These are **synthetic** meshes (a torus), not real CAD models. Single thread, Release build, GCC 13.3 on a 2-vCPU Intel Xeon 2.1 GHz cloud VM, warm file cache. Each time is the median of 5 runs inside one process. On this shared VM the same table varies by up to about 30% from one invocation to the next (the closed torus totalled between 0.85 and 1.15 s over four invocations), so read it as an order of magnitude, not a precise figure.

| Mesh | Triangles | File | Load | Topology | Statistics | Validation | Total | Peak RSS |
|---|---|---|---|---|---|---|---|---|
| torus_closed | 998,784 | 47.6 MiB | 0.051 s | 0.733 s | 0.034 s | 0.032 s | 0.851 s | 229 MiB |
| torus_shuffled | 998,784 | 47.6 MiB | 0.053 s | 1.326 s | 0.034 s | 0.061 s | 1.477 s | 237 MiB |
| torus_damaged | 988,594 | 47.1 MiB | 0.052 s | 0.721 s | 0.034 s | 0.032 s | 0.862 s | 235 MiB |
| torus_closed_ascii | 200,934 | 41.0 MiB | 0.256 s | 0.115 s | 0.007 s | 0.005 s | 0.377 s | 96 MiB |

- `torus_closed`: faces are stored in spatial order, which is the favourable case.
- `torus_shuffled`: the same mesh with the faces in random order. Topology gets roughly twice as slow, because welding and edge matching lose memory locality. Real files fall somewhere between the two.
- `torus_damaged`: 1% of the faces removed and 0.1% flipped. Validation finds 30,272 boundary edges and 3,004 inconsistently oriented edges (around the flipped faces) and still takes the same time as on the clean mesh, because the located issues are capped per type (`--max-issues`) while the totals stay exact.
- `torus_closed_ascii`: ASCII format, only 200k triangles because ASCII files are large. Text parsing is the slowest way in (about 160 MiB/s here, against roughly 900 MiB/s for binary).
- Topology (welding and the edge table) is about 85% of the total. It is the first place to look if this needs to get faster. That is a statement about where the time goes in the table above, not a profile.
- The closed torus (area 118.4338, volume 59.2150) is within 1.3e-5 and 4.4e-5 relative of the analytic values (118.4353 and 59.2176), which is what approximating a smooth surface with 1M flat triangles costs.

Reproduce it, or measure your own files:

```bash
python3 tools/gen_bench_data.py data/bench                  # needs numpy; writes ~190 MB
tools/bench.sh build/meshbench data/bench/*.stl             # one process per file
./build/meshbench model.stl --runs 10                       # detailed report for one file
```

Numbers on real CAD and scan files are still missing. Run `meshbench` on a few real STL files and add them here.

## Project layout

```text
report/   meshkit_report   result types (Result, Issue, Metric, AnalysisResult) and the JSON writer, no mesh code
core/     meshkit_core     math, mesh, STL and OBJ importers, topology, analyses
cli/      meshkit_cli      argument parsing and `run()`, plus the thin `meshcheck` main
tools/    meshbench        benchmark tool, plus scripts that generate test and benchmark data
viewer/   scene, selection, welding and slicing views: C++ layer, WASM bindings, web page
tests/                     GoogleTest suite and shared fixtures
data/                      small STL and OBJ test files (generated by tools/gen_test_data.py)
docs/                      architecture notes and roadmap
```

## Roadmap

The command-line tool is feature-complete for now. Next up: benchmark numbers on real files. After that: mesh quality metrics. Details in [docs/ROADMAP.md](docs/ROADMAP.md).
