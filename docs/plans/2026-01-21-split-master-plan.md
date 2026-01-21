# Split Master Plan Implementation

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Tách plan 5,400 dòng thành Hybrid structure để giảm context load từ ~40k tokens xuống ~12k tokens mỗi session.

**Architecture:** Tạo 00-MASTER-PLAN.md (overview + dependencies), 00-PROGRESS.md (checkpoint tracking), và 7 phase files riêng biệt. Mỗi session chỉ cần load master + progress + 1 phase file.

**Tech Stack:** Markdown, Git

---

## Output Structure

```
docs/plans/
├── 00-MASTER-PLAN.md           # Overview, architecture, dependencies (~500 dòng)
├── 00-PROGRESS.md              # Checkpoint, current status (~50 dòng)
├── phase-0-migration.md        # Phase 0 + 0.5 (~400 dòng)
├── phase-1-foundation.md       # Phase 1 + shared sections (~600 dòng)
├── phase-2-model-layer.md      # Phase 2 (~450 dòng)
├── phase-3-viewer-layer.md     # Phase 3 (~700 dòng)
├── phase-4-ui-layer.md         # Phase 4 (~700 dòng)
├── phase-5-application.md      # Phase 5 (~450 dòng)
└── phase-6-assembly-drawing.md # Phase 6 (~700 dòng)
```

---

## Task 1: Create 00-MASTER-PLAN.md

**Files:**
- Create: `docs/plans/00-MASTER-PLAN.md`

**Step 1: Create master plan file with overview sections**

```markdown
# TubeCAD Parametric CAD - Master Plan

> **For Claude:** Đọc file này + `00-PROGRESS.md` + phase file đang làm việc.
> KHÔNG cần đọc toàn bộ plan gốc (5,400 dòng).

**Goal:** Refactor TubeCAD từ tube-focused app thành full parametric CAD software với Part + Assembly + Drawing capabilities.

**Tech Stack:** C++17, Qt6, VTK9, OpenCASCADE 7.9, SolveSpace, Eigen3, CMake 3.20+

**License:** GPL v3 (do SolveSpace dependency)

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

---

## Directory Structure

```
libs/
├── TubeCAD.Geometry/     # OCCT wrapper
├── TubeCAD.Solver/       # SolveSpace integration
├── TubeCAD.Parametric/   # Dependency graph, recompute
├── TubeCAD.Model/        # Documents, Features, Sketch
├── TubeCAD.Viewer/       # VTK, Selection, Tools
└── TubeCAD.UI/           # Qt Panels, Toolbars

apps/
└── TubeCAD/              # Main application

tests/
├── Geometry/
├── Solver/
├── Parametric/
├── Model/
└── Integration/
```

---

## Phase Overview

| Phase | File | Description | Dependencies |
|-------|------|-------------|--------------|
| 0 | `phase-0-migration.md` | Migration strategy, feature flags, data migration | None |
| 1 | `phase-1-foundation.md` | CMake, Geometry, Solver, Parametric libs | Phase 0 |
| 2 | `phase-2-model-layer.md` | Sketch, Features, TubeFeature, PartDocument | Phase 1 |
| 3 | `phase-3-viewer-layer.md` | ViewerWidget, Selection, Modes, Tools | Phase 2 |
| 4 | `phase-4-ui-layer.md` | Panels, Toolbars, Dialogs | Phase 3 |
| 5 | `phase-5-application.md` | MainWindow, Commands, DocumentManager | Phase 4 |
| 6 | `phase-6-assembly-drawing.md` | Assembly, Constraints, Drawing | Phase 5 |

---

## Critical Path

```
Phase 0 → Phase 1 → Phase 2 → Phase 3 → Phase 4 → Phase 5 → Phase 6
                ↓
         [SolveSpace build - BLOCKER if fails]
```

**Parallel Tracks:**
- Track A (Core): 1.2 → 2.1 → 2.2 → 2.3
- Track B (Solver): 1.3 → 2.1 (constraints)
- Track C (Viewer): 3.1 → 3.2 → 3.3 → 3.4/3.5

---

## Milestones

| Milestone | Criteria | Phase |
|-----------|----------|-------|
| M1: Foundation | All libs build, basic unit tests pass | 1 |
| M2: Part Modeling | Create Part, add Sketch, Extrude, TubeFeature works | 2 |
| M3: Interactive | Viewer displays, selection works, drawing modes work | 3 |
| M4: Full App | MainWindow, save/load, undo/redo, export | 5 |
| M5: Assembly | Assembly with constraints, Drawing export | 6 |

---

## Dual Workflow

**Workflow A: 2D Sketch → Sweep (Mới)**
1. Chọn Datum Plane → Sketch Mode → Vẽ profile/path → Exit → Create Sweep

**Workflow B: 3D Interactive Drawing (Hiện tại - GIỮ NGUYÊN)**
1. Import STL → Tube Drawing Mode → Click points → Auto-arc → Build solid

---

## Risk Mitigation

| Risk | Impact | Fallback |
|------|--------|----------|
| SolveSpace build fails | HIGH | Use OCCT constraints or skip sketch constraints |
| Migration breaks workflow | CRITICAL | Feature flags allow rollback |
| Performance degradation | MEDIUM | Disable async recompute |

---

## How to Use This Plan

1. **Start session:** Đọc `00-MASTER-PLAN.md` (file này)
2. **Check progress:** Đọc `00-PROGRESS.md`
3. **Load current phase:** Đọc phase file đang làm
4. **Work:** Implement tasks trong phase file
5. **End session:** Update `00-PROGRESS.md`

**Token budget per session:**
- Master plan: ~4k tokens
- Progress: ~500 tokens
- Phase file: ~6-8k tokens
- **Total: ~12k tokens** (vs 40k cho full plan)
```

**Step 2: Commit**

```bash
git add docs/plans/00-MASTER-PLAN.md
git commit -m "docs: create master plan overview for hybrid structure"
```

---

## Task 2: Create 00-PROGRESS.md

**Files:**
- Create: `docs/plans/00-PROGRESS.md`

**Step 1: Create progress tracking file**

```markdown
# TubeCAD Implementation Progress

> **Last Updated:** 2026-01-21
> **Current Phase:** Not started
> **Current Task:** None

---

## Quick Status

| Phase | Status | Progress |
|-------|--------|----------|
| Phase 0: Migration | NOT_STARTED | 0/6 tasks |
| Phase 1: Foundation | NOT_STARTED | 0/5 tasks |
| Phase 2: Model Layer | NOT_STARTED | 0/3 tasks |
| Phase 3: Viewer Layer | NOT_STARTED | 0/5 tasks |
| Phase 4: UI Layer | NOT_STARTED | 0/5 tasks |
| Phase 5: Application | NOT_STARTED | 0/3 tasks |
| Phase 6: Assembly | NOT_STARTED | 0/5 tasks |

**Status values:** NOT_STARTED, IN_PROGRESS, BLOCKED, COMPLETED

---

## Current Work

**Phase:** [None]
**Task:** [None]
**Step:** [None]

**Blockers:** None

**Notes:**
- (Add session notes here)

---

## Session Log

### Session 1 - [DATE]
- Started: [time]
- Phase/Task: [phase/task]
- Completed: [what was done]
- Next: [what to do next]
- Notes: [any issues or decisions]

---

## Decisions Made

| Date | Decision | Reason |
|------|----------|--------|
| 2026-01-21 | Split plan into hybrid structure | Context window limit (200k tokens) |

---

## Blocked Items

| Item | Blocked By | Since | Resolution |
|------|------------|-------|------------|
| (none) | - | - | - |
```

**Step 2: Commit**

```bash
git add docs/plans/00-PROGRESS.md
git commit -m "docs: create progress tracking file"
```

---

## Task 3: Create phase-0-migration.md

**Files:**
- Create: `docs/plans/phase-0-migration.md`
- Read: `docs/plans/2026-01-20-tubecad-parametric-cad-architecture.md` (lines 55-584)

**Step 1: Extract Phase 0 content from original plan**

Extract lines 55-584 (Phase 0 + Phase 0.5 + Testing Strategy) into new file.

**Step 2: Add phase header**

```markdown
# Phase 0: Migration Strategy

> **Parent:** See `00-MASTER-PLAN.md` for overview
> **Dependencies:** None
> **Next Phase:** `phase-1-foundation.md`

**Goal:** Establish migration strategy from current codebase to new architecture.

**Tasks:**
- 0.1: Existing Components Mapping
- 0.2: Components to Remove
- 0.3: Migration Order
- 0.4: Backward Compatibility (Adapter pattern)
- 0.5: Feature Flag Mechanism
- 0.6: Data Migration Plan

---

[Content from original plan lines 55-584]
```

**Step 3: Commit**

```bash
git add docs/plans/phase-0-migration.md
git commit -m "docs: extract phase 0 migration strategy"
```

---

## Task 4: Create phase-1-foundation.md

**Files:**
- Create: `docs/plans/phase-1-foundation.md`
- Read: `docs/plans/2026-01-20-tubecad-parametric-cad-architecture.md` (lines 694-761, 1825-2248)

**Step 1: Extract Phase 1 content + SolveSpace build instructions**

Include:
- SolveSpace Build Instructions (694-761)
- Phase 1 tasks (1825-2248)

**Step 2: Add phase header**

```markdown
# Phase 1: Foundation Setup

> **Parent:** See `00-MASTER-PLAN.md` for overview
> **Dependencies:** Phase 0 complete
> **Next Phase:** `phase-2-model-layer.md`

**Goal:** Set up project structure, build system, and core libraries.

**Tasks:**
- 1.1: Create directory structure
- 1.2: Setup TubeCAD.Geometry with OCCT wrappers
- 1.3: Integrate SolveSpace (CRITICAL - blocker if fails)
- 1.4: Setup TubeCAD.Parametric
- 1.5: Update root CMakeLists.txt

---

[Content from original plan]
```

**Step 3: Commit**

```bash
git add docs/plans/phase-1-foundation.md
git commit -m "docs: extract phase 1 foundation setup"
```

---

## Task 5: Create phase-2-model-layer.md

**Files:**
- Create: `docs/plans/phase-2-model-layer.md`
- Read: `docs/plans/2026-01-20-tubecad-parametric-cad-architecture.md` (lines 762-951, 2249-2679)

**Step 1: Extract Phase 2 + Serialization content**

Include:
- Serialization & Persistence Format (762-951)
- Phase 2 tasks (2249-2679)

**Step 2: Add phase header**

```markdown
# Phase 2: Model Layer

> **Parent:** See `00-MASTER-PLAN.md` for overview
> **Dependencies:** Phase 1 complete
> **Next Phase:** `phase-3-viewer-layer.md`

**Goal:** Implement Sketch entities, Feature system, and PartDocument.

**Tasks:**
- 2.1: Implement Sketch Entities
- 2.2: Implement Feature System (IFeature, TubeFeature)
- 2.3: Implement PartDocument

**Includes:** File format specification (JSON v2.0), FeatureSerializer

---

[Content from original plan]
```

**Step 3: Commit**

```bash
git add docs/plans/phase-2-model-layer.md
git commit -m "docs: extract phase 2 model layer"
```

---

## Task 6: Create phase-3-viewer-layer.md

**Files:**
- Create: `docs/plans/phase-3-viewer-layer.md`
- Read: `docs/plans/2026-01-20-tubecad-parametric-cad-architecture.md` (lines 2680-3343)

**Step 1: Extract Phase 3 content**

**Step 2: Add phase header**

```markdown
# Phase 3: Viewer Layer

> **Parent:** See `00-MASTER-PLAN.md` for overview
> **Dependencies:** Phase 2 complete
> **Next Phase:** `phase-4-ui-layer.md`

**Goal:** Implement VTK-based 3D viewer with selection and interaction modes.

**Tasks:**
- 3.1: Implement ViewerWidget
- 3.2: Implement SelectionManager
- 3.3: Implement ViewerModes (Normal, Sketch, TubeDrawing)
- 3.4: Implement Sketch Tools
- 3.5: Implement Tube Drawing Tools (preserve existing workflow)

---

[Content from original plan]
```

**Step 3: Commit**

```bash
git add docs/plans/phase-3-viewer-layer.md
git commit -m "docs: extract phase 3 viewer layer"
```

---

## Task 7: Create phase-4-ui-layer.md

**Files:**
- Create: `docs/plans/phase-4-ui-layer.md`
- Read: `docs/plans/2026-01-20-tubecad-parametric-cad-architecture.md` (lines 3344-4059)

**Step 1: Extract Phase 4 content**

**Step 2: Add phase header**

```markdown
# Phase 4: UI Layer

> **Parent:** See `00-MASTER-PLAN.md` for overview
> **Dependencies:** Phase 3 complete
> **Next Phase:** `phase-5-application.md`

**Goal:** Implement Qt-based UI panels, toolbars, and dialogs.

**Tasks:**
- 4.1: Implement FeatureTreePanel
- 4.2: Implement PropertyPanel
- 4.3: Implement Sketch Toolbar
- 4.4: Implement Tube Toolbar
- 4.5: Keyboard Shortcuts Specification

---

[Content from original plan]
```

**Step 3: Commit**

```bash
git add docs/plans/phase-4-ui-layer.md
git commit -m "docs: extract phase 4 ui layer"
```

---

## Task 8: Create phase-5-application.md

**Files:**
- Create: `docs/plans/phase-5-application.md`
- Read: `docs/plans/2026-01-20-tubecad-parametric-cad-architecture.md` (lines 952-1206, 1207-1410, 1411-1697, 4060-4697)

**Step 1: Extract Phase 5 + supporting sections**

Include:
- Error Handling Strategy (952-1206)
- Performance & Threading Model (1207-1410)
- Undo/Redo System Details (1411-1697)
- Phase 5 tasks (4060-4697)

**Step 2: Add phase header**

```markdown
# Phase 5: Application Layer

> **Parent:** See `00-MASTER-PLAN.md` for overview
> **Dependencies:** Phase 4 complete
> **Next Phase:** `phase-6-assembly-drawing.md`

**Goal:** Implement MainWindow, command system, and document management.

**Tasks:**
- 5.1: Implement new MainWindow
- 5.2: Implement Command System
- 5.3: Implement DocumentManager

**Includes:** Error handling, threading model, undo/redo system

---

[Content from original plan]
```

**Step 3: Commit**

```bash
git add docs/plans/phase-5-application.md
git commit -m "docs: extract phase 5 application layer"
```

---

## Task 9: Create phase-6-assembly-drawing.md

**Files:**
- Create: `docs/plans/phase-6-assembly-drawing.md`
- Read: `docs/plans/2026-01-20-tubecad-parametric-cad-architecture.md` (lines 4698-5377)

**Step 1: Extract Phase 6 content**

**Step 2: Add phase header**

```markdown
# Phase 6: Assembly & Drawing

> **Parent:** See `00-MASTER-PLAN.md` for overview
> **Dependencies:** Phase 5 complete
> **Next Phase:** None (final phase)

**Goal:** Implement Assembly document with constraints and Drawing document.

**Tasks:**
- 6.1: Implement AssemblyDocument
- 6.2: Implement Assembly Constraints
- 6.3-6.5: Implement DrawingDocument, DrawingView, Annotations

---

[Content from original plan]
```

**Step 3: Commit**

```bash
git add docs/plans/phase-6-assembly-drawing.md
git commit -m "docs: extract phase 6 assembly and drawing"
```

---

## Task 10: Archive Original Plan

**Files:**
- Move: `docs/plans/2026-01-20-tubecad-parametric-cad-architecture.md` → `docs/plans/archive/`

**Step 1: Create archive directory and move**

```bash
mkdir -p docs/plans/archive
mv docs/plans/2026-01-20-tubecad-parametric-cad-architecture.md docs/plans/archive/
```

**Step 2: Commit**

```bash
git add docs/plans/archive/
git commit -m "docs: archive original monolithic plan"
```

---

## Task 11: Final Verification

**Step 1: Verify all files exist**

```bash
ls -la docs/plans/*.md
```

Expected:
- 00-MASTER-PLAN.md
- 00-PROGRESS.md
- phase-0-migration.md
- phase-1-foundation.md
- phase-2-model-layer.md
- phase-3-viewer-layer.md
- phase-4-ui-layer.md
- phase-5-application.md
- phase-6-assembly-drawing.md

**Step 2: Count lines in each file**

```bash
wc -l docs/plans/*.md
```

Expected: Each phase file < 800 lines, total < 4500 lines (excluding archive)

**Step 3: Final commit**

```bash
git add .
git commit -m "docs: complete hybrid plan structure

Split 5,400-line monolithic plan into:
- 00-MASTER-PLAN.md: Overview and navigation
- 00-PROGRESS.md: Session tracking
- 7 phase files: Detailed implementation

Purpose: Reduce context load from ~40k to ~12k tokens per session"
```

---

## Summary

| Task | Output | Lines (est.) |
|------|--------|--------------|
| 1 | 00-MASTER-PLAN.md | ~200 |
| 2 | 00-PROGRESS.md | ~60 |
| 3 | phase-0-migration.md | ~400 |
| 4 | phase-1-foundation.md | ~600 |
| 5 | phase-2-model-layer.md | ~500 |
| 6 | phase-3-viewer-layer.md | ~700 |
| 7 | phase-4-ui-layer.md | ~750 |
| 8 | phase-5-application.md | ~900 |
| 9 | phase-6-assembly-drawing.md | ~700 |
| 10 | Archive original | - |
| 11 | Verify | - |

**Total active plan lines:** ~4,810 (vs 5,406 original)
**Max context per session:** ~12k tokens (vs ~40k)
