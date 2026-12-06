# Slice Plan — <SLICE_ID>: <Short Title>

- **Date:** YYYY-MM-DD
- **Mapped Functions / Checklist IDs:** `<Fxx>`, `<Checklist IDs>`
- **Spec References:** `docs/scan-cad-ecosystem-spec/<file>.md#section`
- **Authorization:** `DEC-SC-xxx`

## 1. Objective & Non-Goals
- **Goal:** One concise sentence defining the user-visible or architectural outcome.
- **Out of Scope:** Explicitly list what this slice will NOT modify.

## 2. Architecture Placement (4-Layer Check)
- **Layer 1 / 2 (Pure Core):** `libs/TubeCAD.<Layer>/...` (0 QtWidgets, 0 VTK)
- **Layer 3 (Viewport/Preview):** `libs/TubeCAD.Viewer/...` (if needed)
- **Layer 4 (Tool/UI/Registry):** `libs/TubeCAD.App/tools/<name>/...` (0 growth in `src/app/MainWindow.cpp`)
- **Tests:** `tests/Unit/test_<name>.cpp`

## 3. Quantitative Acceptance Criteria
1. **Analytic Positive Case:** Exact numerical expected value & tolerance (e.g., `|actual - expected| <= 0.05 mm`, `BRepCheck_Analyzer::IsValid() == true`).
2. **Negative / Degenerate Case:** Explicit diagnostic code returned; zero unhandled OCCT exceptions or null dereferences.
3. **Regression & Guardrails:** Full `ctest -C Release --output-on-failure` + `ArchitectureGuardrailsTest` PASS.
4. **GUI Verification (if applicable):** Manual or captured steps on `TubeCAD.exe` separated clearly from headless PASS.

## 4. Execution Sequence
1. Write `tests/Unit/test_<name>.cpp` -> observe expected `RED`.
2. Implement Layer 1/2 logic -> observe `GREEN`.
3. Wire Layer 3/4 Tool + `CommandRegistry` + `QUndoCommand`.
4. Run full Release build + CTest + Guardrails -> write evidence to `debug_output/` -> update `UPGRADE_STATUS.md` & `WORK_LOG.md`.
