# meshkit

A small C++20 library and command-line tool that loads triangle meshes (STL) and analyzes their geometry and topology. Everything is written from scratch: file parsing, vertex welding, edge adjacency, and the geometric measurements. The only dependencies are GoogleTest and `tl::expected`, and both are fetched by CMake.

**Status: early development.** The core pipeline works end to end (load, build topology, compute statistics, validate). JSON reports and CLI options work too. OBJ import and a 3D viewer are planned. See the [roadmap](docs/ROADMAP.md).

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
meshcheck <file.stl> [--json <file|->] [--max-issues N] [--help] [--version]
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

## What it does today

- **STL import**, ASCII and binary. The format is detected from the file size (`84 + 50 × triangles`), not from the header, because many exporters write `solid` at the start of binary files. Truncated files, NaN/Inf coordinates and malformed facets return an error instead of crashing.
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

Requirements: CMake 3.24+, a C++20 compiler, and network access on the first configure (dependencies are fetched with `FetchContent`). Developed and tested with GCC 13 on Linux.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/meshcheck data/cube_binary.stl
```

The test suite (143 tests) covers the importer, topology, statistics, validation, the JSON writer, the command line and the error paths. It uses known geometry: a unit cube (area 6, volume 1), a tetrahedron, scaled and offset copies, and a torus, and deliberately broken meshes (open, flipped face, non-manifold edge, degenerate triangle, NaN coordinates, truncated files).

## Performance

Single runs on synthetic meshes, Release build, GCC 13 on Linux. They are rough numbers, not a rigorous benchmark.

| Mesh | Triangles | Load | Topology | Statistics + validation |
|---|---|---|---|---|
| Binary STL, torus (closed) | 1,002,528 | ~0.08 s | ~0.52 s | ~0.07 s |

For that torus the computed volume (59.2161) differs from the analytic value (59.2176) by 2.6e-5 relative, which is exactly the expected error of approximating a smooth surface with 1M flat triangles.

## Project layout

```text
report/   meshkit_report   result types (Result, Issue, Metric, AnalysisResult) and the JSON writer, no mesh code
core/     meshkit_core     math, mesh, STL importer, topology, analyses
cli/      meshkit_cli      argument parsing and `run()`, plus the thin `meshcheck` main
tests/                     GoogleTest suite and shared fixtures
data/                      small STL test files (generated by tools/gen_test_data.py)
docs/                      architecture notes and roadmap
```

## Roadmap

Next up: a benchmark on real files and OBJ import. After that: an OpenGL viewer that highlights the problems the validation finds, and mesh quality metrics. Details in [docs/ROADMAP.md](docs/ROADMAP.md).
