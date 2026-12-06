---
name: tubecad-architecture-guard
description: >-
  Enforces TubeCAD's 4-layer acyclic C++ architecture, file size limits, legacy
  ratchet baseline, vertical feature slice structure, and automated CTest
  architecture guardrails. Use whenever adding, refactoring, or reviewing C++
  source files, CMake targets, UI commands, or CAD/Scan/Tube features in this
  repository.
---

# TubeCAD Architecture Guard

Follow this skill for every C++ or CMake design/edit in `stl_CAD`. Full architectural rationale lives in `docs/scan-cad-ecosystem-spec/07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md`.

## 1. Strict 4-Layer Acyclic Boundaries

Dependencies flow **strictly downward** (`L4 -> L3 -> L2 -> L1`):

1. **Layer 1 — Foundation & Scan (`libs/TubeCAD.Geometry`, `libs/TubeCAD.Scan`):**
   - Allowed: C++17 STL, `Eigen3`.
   - Forbidden: `QtWidgets`, `QtGui`, `VTK`, `OCCT UI`.
2. **Layer 2 — Parametric CAD & Tube Kernel (`libs/TubeCAD.Solver`, `libs/TubeCAD.Parametric`, `libs/TubeCAD.Model`, `libs/TubeCAD.TubeCore`):**
   - Allowed: Layer 1, `OCCT` (non-VTK modules), `SolveSpace`, `Qt6::Core`.
   - Forbidden: **`QtWidgets`**, **`VTK`**.
   - All headless geometry tests and `tubecad_worker` MUST be able to link and run Layer 1–2 with zero GUI/OpenGL dependency.
3. **Layer 3 — Viewport & Picking (`libs/TubeCAD.Viewer`):**
   - Allowed: Layer 1–2, `VTK`, `Qt6::Core/Gui/OpenGLWidgets`.
   - Forbidden: Embedding CAD math, RANSAC, or OCCT Boolean logic directly inside viewer/interactor classes.
4. **Layer 4 — App Shell & Tools (`libs/TubeCAD.UI`, `libs/TubeCAD.App`, `src/app/`):**
   - Allowed: Layer 1–3, `Qt6::Widgets`.
   - Forbidden: Growing `src/app/MainWindow.cpp` or writing OCCT/Eigen geometry algorithms inside UI widgets.

## 2. Hard File-Size & Anti-Debt Rules (Enforced by CTest)

- **New `.cpp` files:** MUST be `<= 550` lines. Split cohesive helpers before crossing the limit.
- **New `.h` / `.hpp` files:** MUST be `<= 220` lines. Prefer PImpl or small value headers.
- **Legacy Ratchet Baseline:** Existing oversized files recorded in [guardrails_baseline.json](./scripts/guardrails_baseline.json) MUST NOT grow by even 1 line. Whenever you refactor a legacy file and reduce its line count, **lower** its recorded limit in `guardrails_baseline.json` in the same slice. Never raise a baseline limit without explicit user approval and an ADR entry in `docs/upgrades/mini-cad/DECISIONS.md`.
- **No Dead UI Stubs:** Never register a Ribbon button or `ICadCommand` whose execution body is an empty stub or returns `"not implemented"`.
- **External Unfolder Isolation:** Never couple new Frame/Notch design code directly to legacy unfolding internals; route through the `ITubeUnfoldAdapter` interface boundary in Layer 2.

## 3. Mandatory Vertical Feature Package Pattern

When implementing any of the 48+ TubeCAD functions, read [vertical_feature_template.md](./examples/vertical_feature_template.md) and split the slice cleanly into:

1. **Kernel Feature (Layer 1/2):** Pure parameter struct + computation returning `Result` + serialization + headless geometry unit test.
2. **Property Schema (Layer 4):** Declarative parameter list rendered by the shared Fusion 360 `FloatingCommandCard` (do not hand-build bespoke `QDialog` boilerplate for every command).
3. **Interactive Tool (Layer 4):** Self-contained 4-beat state machine (`Activate -> Pick & Live Preview -> Validate -> Commit/Cancel`) wrapped in a single `QUndoCommand`.
4. **Registry Wiring (1 line):** Register a `CommandDescriptor` in `CommandRegistry` without modifying `MainWindow.cpp`.

## 4. Verification Command (Required Before Reporting Done)

Run the guardrail checker directly (or via `ctest -C Release -R ArchitectureGuardrailsTest`):

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1
```

A slice is NOT complete until this script exits `0` alongside all affected CTests.
