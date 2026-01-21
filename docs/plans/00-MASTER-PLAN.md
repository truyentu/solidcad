# TubeCAD Parametric CAD - Master Plan

> **For Claude:** Đọc file này + `00-PROGRESS.md` + phase file đang làm việc.
> KHÔNG cần đọc toàn bộ plan gốc (5,400 dòng).
>
> **REQUIRED SUB-SKILL:** Use superpowers:executing-plans to implement phase tasks.

**Goal:** Refactor TubeCAD từ tube-focused app thành full parametric CAD software với Part + Assembly + Drawing capabilities, tương tự SolidWorks. Giữ nguyên 3D tube drawing workflow hiện tại.

**Tech Stack:** C++17, Qt6, VTK9, OpenCASCADE 7.9, SolveSpace, Eigen3, CMake 3.20+

**License:** GPL v3 (do SolveSpace dependency)

**Core Use Case:** Tube Design chuyên dụng - thiết kế tube/pipe cho CNC uốn

---

## Architecture Overview

```
┌─────────────────────────────────────────────────────────────┐
│                    APPLICATION LAYER                         │
│         TubeCAD.App - MainWindow, Commands, Actions         │
├─────────────────────────────────────────────────────────────┤
│                       UI LAYER                               │
│    TubeCAD.UI - Panels, Dialogs, Toolbars, Widgets          │
├─────────────────────────────────────────────────────────────┤
│                     VIEWER LAYER                             │
│   TubeCAD.Viewer - 3D View, Selection, Tools, Modes        │
├─────────────────────────────────────────────────────────────┤
│                     MODEL LAYER                              │
│  TubeCAD.Model - Part, Assembly, Drawing, Features          │
├─────────────────────────────────────────────────────────────┤
│                   PARAMETRIC ENGINE                          │
│  TubeCAD.Parametric - DependencyGraph, Recompute, Txn       │
├─────────────────────────────────────────────────────────────┤
│                  CONSTRAINT SOLVER                           │
│     TubeCAD.Solver - SolveSpace 2D/3D integration           │
├─────────────────────────────────────────────────────────────┤
│                    GEOMETRY KERNEL                           │
│   TubeCAD.Geometry - OCCT wrapper, Math, Operations         │
└─────────────────────────────────────────────────────────────┘
```

**Dependency Rules:**
- Layer trên chỉ depend vào layer dưới (không ngược lại)
- Mỗi layer là 1 static library riêng biệt
- Interfaces rõ ràng giữa các layers

---

## Directory Structure

```
libs/
├── TubeCAD.Geometry/     # OCCT wrapper (Math, Curves, Solids, Operations, IO)
├── TubeCAD.Solver/       # SolveSpace integration (Sketch, Assembly constraints)
├── TubeCAD.Parametric/   # Dependency graph, recompute engine, transactions
├── TubeCAD.Model/        # Documents, Features, Sketch entities
├── TubeCAD.Viewer/       # VTK widget, Selection, Tools, Modes
└── TubeCAD.UI/           # Qt Panels, Toolbars, Dialogs

apps/
└── TubeCAD/              # Main application (MainWindow, Commands)

tests/
├── Geometry/
├── Solver/
├── Parametric/
├── Model/
└── Integration/
```

---

## Phase Overview

| Phase | File | Description | Tasks | Dependencies |
|-------|------|-------------|-------|--------------|
| 0 | `phase-0-migration.md` | Migration strategy, feature flags, data migration | 6 | None |
| 1 | `phase-1-foundation.md` | CMake, Geometry, Solver, Parametric libs | 5 | Phase 0 |
| 2 | `phase-2-model-layer.md` | Sketch, Features, TubeFeature, PartDocument | 3 | Phase 1 |
| 3 | `phase-3-viewer-layer.md` | ViewerWidget, Selection, Modes, Tools | 5 | Phase 2 |
| 4 | `phase-4-ui-layer.md` | Panels, Toolbars, Dialogs | 5 | Phase 3 |
| 5 | `phase-5-application.md` | MainWindow, Commands, DocumentManager | 3 | Phase 4 |
| 6 | `phase-6-assembly-drawing.md` | Assembly, Constraints, Drawing | 5 | Phase 5 |

**Total Tasks:** 32

---

## Critical Path

```
Phase 0 → Phase 1 → Phase 2 → Phase 3 → Phase 4 → Phase 5 → Phase 6
              ↓
       [SolveSpace build]
       ⚠️ BLOCKER if fails
```

**Parallel Tracks (within phases):**
- Track A (Core): Geometry → Parametric → Model
- Track B (Solver): SolveSpace → Sketch constraints
- Track C (Viewer): ViewerWidget → Selection → Modes → Tools

---

## Milestones

| Milestone | Criteria | Phase |
|-----------|----------|-------|
| **M1: Foundation** | All libs build, basic unit tests pass, SolveSpace solves simple constraint | 1 |
| **M2: Part Modeling** | Create PartDocument, add Sketch, Extrude, TubeFeature produces same output as legacy | 2 |
| **M3: Interactive** | ViewerWidget displays Part, selection highlights, drawing modes work like legacy | 3 |
| **M4: Full App** | MainWindow integrates all panels, save/load works, undo/redo works, export STEP/STL | 5 |
| **M5: Assembly** | Create Assembly with 2 Parts, mate constraints work, Drawing export works | 6 |

---

## Dual Workflow

### Workflow A: 2D Sketch → Sweep (Mới)
```
1. Chọn Datum Plane (XY, XZ, YZ hoặc custom)
2. Vào Sketch Mode
3. Vẽ profile (circle cho tube cross-section)
4. Vẽ path (polyline với arcs)
5. Exit Sketch
6. Create Sweep Feature
7. Build solid
```
**Use cases:** Thiết kế tube mới từ đầu, cần chính xác theo dimensions.

### Workflow B: 3D Interactive Drawing (Hiện tại - GIỮ NGUYÊN)
```
1. Import STL mesh (chassis/frame)
2. Vào Tube Drawing Mode
3. Click để đặt Anchor point (trên mesh)
4. Click để thêm FIXED points
5. Auto-arc được insert tự động
6. Adjust bend radius
7. Finish centerline
8. Build solid tube
```
**Use cases:** Reverse engineering từ scan, fitting tube vào existing geometry.

---

## Risk Mitigation

| Risk | Impact | Detection | Fallback |
|------|--------|-----------|----------|
| SolveSpace build fails | HIGH | Build errors in Phase 1.3 | Use OCCT constraints or skip sketch constraints |
| Migration breaks workflow | CRITICAL | Integration tests fail | Feature flags allow rollback |
| Performance degradation | MEDIUM | Recompute > 1 second | Disable async recompute, use on-demand rebuild |

---

## How to Use This Plan

### Start of Session
1. Đọc `00-MASTER-PLAN.md` (file này) - overview
2. Đọc `00-PROGRESS.md` - xem đang ở đâu
3. Đọc phase file đang làm (e.g., `phase-1-foundation.md`)

### During Session
4. Implement tasks trong phase file
5. Commit sau mỗi task

### End of Session
6. Update `00-PROGRESS.md` với:
   - Current phase/task
   - What was completed
   - What's next
   - Any blockers

### Token Budget
| File | Est. Tokens |
|------|-------------|
| 00-MASTER-PLAN.md | ~2,000 |
| 00-PROGRESS.md | ~500 |
| Phase file | ~6,000-8,000 |
| **Total per session** | **~10,000** |

So với load full plan: ~40,000 tokens → **Tiết kiệm 75%**

---

## Quick Reference

### Key Classes (New)
- `PartDocument` - Main document class
- `TubeFeature` - Tube creation (both workflows)
- `Sketch` - 2D sketch with constraints
- `ViewerWidget` - VTK-based 3D viewer
- `SelectionManager` - Entity selection
- `TransactionManager` - Undo/redo

### Key Classes (Existing - to migrate)
- `RollCageProject` → `PartDocument` (via adapter)
- `TubeMember` → `TubeFeature`
- `TubeCenterline` → Keep, integrate with TubeFeature
- `VTKViewerWidget` → `ViewerWidget`

### File Format
- Extension: `.tubecad` or `.tubecad.json`
- Format: JSON v2.0 (backward compatible with v1.0)
- Migration: Automatic via `ProjectMigrator`
