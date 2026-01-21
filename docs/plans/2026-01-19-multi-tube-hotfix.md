# Multi-Tube Hotfix Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Fix critical issues identified in Code Audit before merging Multi-Tube feature.

**Architecture:** Minimal targeted fixes - memory leak, legacy flag cleanup, improved error handling. No architectural changes.

**Tech Stack:** C++17, Qt6, OpenCASCADE, VTK

**Audit Reference:** Code Audit conducted 2026-01-19, identified 1 critical + 4 medium issues.

---

## Task 1: Fix Memory Leak in RemoveTubeMemberCommand

**Priority:** 🔴 CRITICAL - Must fix before merge

**Problem:** `RemoveTubeMemberCommand` allocates `TubeMember*` with `new` but never `delete`s it.

**Files:**
- Modify: `src/commands/TubeCommands.h:331`
- Modify: `src/commands/TubeCommands.cpp:418-432`

**Step 1: Add memory include to header**

File: `src/commands/TubeCommands.h`

Add at top with other includes (around line 14):
```cpp
#include <memory>
```

**Step 2: Change raw pointer to unique_ptr**

File: `src/commands/TubeCommands.h:331`

BEFORE:
```cpp
    TubeMember* m_tubeBackup;  // Stored copy for undo
```

AFTER:
```cpp
    std::unique_ptr<TubeMember> m_tubeBackup;  // Stored copy for undo
```

**Step 3: Update constructor to use make_unique**

File: `src/commands/TubeCommands.cpp:418-422`

BEFORE:
```cpp
    // Backup tube for undo
    const TubeMember* tube = project->getTube(tubeId);
    if (tube) {
        m_tubeBackup = new TubeMember(*tube);
    }
```

AFTER:
```cpp
    // Backup tube for undo
    const TubeMember* tube = project->getTube(tubeId);
    if (tube) {
        m_tubeBackup = std::make_unique<TubeMember>(*tube);
    }
```

**Step 4: Verify build compiles**

Run:
```bash
cmake --build build --target TubeCAD
```
Expected: Build SUCCESS with no errors

**Step 5: Commit**

```bash
git add src/commands/TubeCommands.h src/commands/TubeCommands.cpp
git commit -m "fix: memory leak in RemoveTubeMemberCommand

Use unique_ptr instead of raw pointer for m_tubeBackup to ensure
automatic cleanup when command is destroyed.

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 2: Add Tolerance Constant for Diameter Comparison

**Priority:** 🟠 MEDIUM

**Problem:** Hardcoded `0.01` tolerance in diameter comparison.

**Files:**
- Modify: `src/core/occt/RollCageProject.h` (add constant)
- Modify: `src/core/occt/RollCageProject.cpp:569-570`

**Step 1: Add constant to header**

File: `src/core/occt/RollCageProject.h`

Add after line 483 (inside private section):
```cpp
    // Constants
    static constexpr double DIAMETER_TOLERANCE = 0.01;  // mm - for equal diameter comparison
```

**Step 2: Use constant in trimAllIntersections**

File: `src/core/occt/RollCageProject.cpp:569-570`

BEFORE:
```cpp
                // Primary: larger diameter is header
                if (std::abs(ta->outerDiameter - tb->outerDiameter) > 0.01) {
```

AFTER:
```cpp
                // Primary: larger diameter is header
                if (std::abs(ta->outerDiameter - tb->outerDiameter) > DIAMETER_TOLERANCE) {
```

**Step 3: Verify build compiles**

Run:
```bash
cmake --build build --target TubeCAD
```
Expected: Build SUCCESS

**Step 4: Commit**

```bash
git add src/core/occt/RollCageProject.h src/core/occt/RollCageProject.cpp
git commit -m "refactor: extract DIAMETER_TOLERANCE constant

Replace hardcoded 0.01 with named constant for better maintainability.

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 3: Add State Validation Before Trim

**Priority:** 🟠 MEDIUM

**Problem:** `trimAllIntersections()` doesn't validate that tubes are in BUILT state.

**Files:**
- Modify: `src/core/occt/RollCageProject.cpp:548-560`

**Step 1: Add validation at start of trimAllIntersections**

File: `src/core/occt/RollCageProject.cpp`

After line 552 (after `detectNodes();` call), add:
```cpp
    // Validate all tubes are built
    for (const auto& tube : m_tubes) {
        if (tube.state < TubeState::BUILT) {
            m_lastError = QString("Tube '%1' must be built before trimming").arg(tube.name);
            emit errorOccurred(m_lastError);
            return false;
        }
    }
```

**Step 2: Verify build compiles**

Run:
```bash
cmake --build build --target TubeCAD
```
Expected: Build SUCCESS

**Step 3: Commit**

```bash
git add src/core/occt/RollCageProject.cpp
git commit -m "fix: validate tube state before trimAllIntersections

Ensure all tubes are in BUILT state before attempting trim operations.
Prevents undefined behavior when trimming unbuilt tubes.

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 4: Improve Weld Gap Offset Error Logging

**Priority:** 🟠 MEDIUM

**Problem:** `BRepOffsetAPI_MakeOffsetShape` failure logs generic message without details.

**Files:**
- Modify: `src/core/occt/RollCageProject.cpp:501-514`

**Step 1: Add detailed error logging**

File: `src/core/occt/RollCageProject.cpp:501-514`

BEFORE:
```cpp
    if (m_weldGap > 0.0) {
        // Offset the header shape outward by weld gap amount
        // This creates a larger cutting tool, leaving a gap on the branch
        try {
            BRepOffsetAPI_MakeOffsetShape offsetMaker;
            offsetMaker.PerformByJoin(header.solidShape, m_weldGap, fuzzy);

            if (offsetMaker.IsDone()) {
                cuttingTool = offsetMaker.Shape();
            } else {
                // Offset failed, use original shape (no gap)
                qWarning() << "RollCageProject: Offset failed for weld gap, using original shape";
            }
        } catch (...) {
            // Offset exception, use original shape
            qWarning() << "RollCageProject: Offset exception for weld gap";
        }
    }
```

AFTER:
```cpp
    if (m_weldGap > 0.0) {
        // Offset the header shape outward by weld gap amount
        // This creates a larger cutting tool, leaving a gap on the branch
        try {
            BRepOffsetAPI_MakeOffsetShape offsetMaker;
            offsetMaker.PerformByJoin(header.solidShape, m_weldGap, fuzzy);

            if (offsetMaker.IsDone()) {
                cuttingTool = offsetMaker.Shape();
                qDebug() << "RollCageProject: Weld gap offset applied successfully:"
                         << m_weldGap << "mm for header" << header.name;
            } else {
                // Offset failed, use original shape (no gap)
                qWarning() << "RollCageProject: Offset failed for weld gap on header"
                           << header.name << "- using original shape (no gap applied)";
            }
        } catch (const Standard_Failure& e) {
            qWarning() << "RollCageProject: OCCT exception during weld gap offset:"
                       << e.GetMessageString() << "- using original shape";
        } catch (const std::exception& e) {
            qWarning() << "RollCageProject: Exception during weld gap offset:"
                       << e.what() << "- using original shape";
        } catch (...) {
            qWarning() << "RollCageProject: Unknown exception during weld gap offset"
                       << "- using original shape";
        }
    }
```

**Step 2: Add OCCT exception include if missing**

Check if `Standard_Failure.hxx` is included. If not, add at top of file:
```cpp
#include <Standard_Failure.hxx>
```

**Step 3: Verify build compiles**

Run:
```bash
cmake --build build --target TubeCAD
```
Expected: Build SUCCESS

**Step 4: Commit**

```bash
git add src/core/occt/RollCageProject.cpp
git commit -m "fix: improve weld gap offset error logging

Add detailed error messages including OCCT exception info and tube names.
Helps debugging when offset operations fail.

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 5: Add Comment for Cascading Trim Sequential Dependency

**Priority:** 🟢 LOW - Documentation only

**Problem:** Cascading trim logic depends on sequential execution but this isn't documented.

**Files:**
- Modify: `src/core/occt/RollCageProject.cpp:594-605`

**Step 1: Add explanatory comment**

File: `src/core/occt/RollCageProject.cpp`

BEFORE line 594, add comment:
```cpp
            // IMPORTANT: Cascading trim - also cut against previously processed branches
            // This loop MUST be sequential (not parallelized) because each iteration
            // depends on the trimmedShape from previous iterations being complete.
            // tube[i] is trimmed against tube[1..i-1]'s updated trimmedShapes.
```

**Step 2: Commit**

```bash
git add src/core/occt/RollCageProject.cpp
git commit -m "docs: add comment explaining cascading trim sequential dependency

Clarify that the cascading trim loop cannot be parallelized due to
data dependencies between iterations.

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 6: Final Build and Verification

**Priority:** Required before merge

**Step 1: Clean build**

```bash
cmake --build build --clean-first --target TubeCAD
```
Expected: Build SUCCESS with no errors or warnings related to our changes

**Step 2: Run application smoke test**

```bash
./build/TubeCAD
```
Manual test:
1. Create 2 tubes
2. Build both
3. Trim intersections
4. Undo remove tube operation
5. Verify no crashes

**Step 3: Create final commit summary (optional)**

If all tasks are in separate commits, no action needed.
If squashing:
```bash
git log --oneline -6
```

---

## Summary

| Task | Description | Priority | Status |
|------|-------------|----------|--------|
| 1 | Fix memory leak (unique_ptr) | 🔴 CRITICAL | ⬜ |
| 2 | Extract DIAMETER_TOLERANCE constant | 🟠 MEDIUM | ⬜ |
| 3 | Add state validation before trim | 🟠 MEDIUM | ⬜ |
| 4 | Improve weld gap error logging | 🟠 MEDIUM | ⬜ |
| 5 | Document cascading trim dependency | 🟢 LOW | ⬜ |
| 6 | Final build verification | Required | ⬜ |

**Estimated Total Time:** 20-30 minutes

**After completion:** Code ready for merge to main branch.
