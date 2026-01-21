# Hybrid CAD Design - Sketch/Extrude + Tube on STL

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:writing-plans to create implementation plan from this design.

**Goal:** Mở rộng TubeCAD thành Hybrid CAD app với cả Sketch/Extrude/3D commands và Tube drawing trên STL trong cùng project.

**Date:** 2026-01-21

---

## 1. Kiến Trúc Tổng Quan

**PartDocument mở rộng:**

```
PartDocument
├── Reference Geometry
│   ├── Origin (XY, XZ, YZ planes)
│   └── Imported STL Mesh (for tube workflow)
│
├── Sketches[]
│   ├── Sketch on XY plane
│   ├── Sketch on Face of solid
│   └── Sketch on custom plane
│
├── Features[] (ordered, parametric)
│   ├── ExtrudeFeature (from Sketch)
│   ├── RevolveFeature (from Sketch)
│   ├── CutExtrudeFeature
│   ├── FilletFeature
│   ├── ChamferFeature
│   ├── TubeFeature (existing - tubes on STL)
│   └── BooleanFeature (union/cut/intersect)
│
└── Combined Shape (TopoDS_Compound)
```

**Workflow ví dụ:**
1. Import STL mesh làm reference
2. Vẽ Sketch trên XY plane → Extrude thành base plate
3. Vẽ tubes trên STL mesh (Workflow B existing)
4. Cut holes trong plate cho tubes đi qua
5. Export STEP/STL

---

## 2. SolveSpace Integration cho Sketch Constraints

**Vấn đề hiện tại:** `SketchSolver` chỉ là stub - đếm DOF thủ công, không solve thật.

**Giải pháp:** Integrate SolveSpace library (libslvs)

```
Sketch Workflow:
┌─────────────────────────────────────────────────────────┐
│  User draws line/circle/arc                             │
│           ↓                                             │
│  SketchEntity created (SketchLine, SketchCircle...)    │
│           ↓                                             │
│  User adds constraint (Horizontal, Equal, Tangent...)   │
│           ↓                                             │
│  SketchSolver.solve() ← SolveSpace libslvs             │
│           ↓                                             │
│  Entities updated với positions mới                     │
│           ↓                                             │
│  Viewer refresh                                         │
└─────────────────────────────────────────────────────────┘
```

**Constraint types cần support:**

| Basic | Dimensional | Advanced |
|-------|-------------|----------|
| Coincident | Distance | Tangent |
| Horizontal | Angle | Symmetric |
| Vertical | Radius | Equal |
| Parallel | Diameter | Midpoint |
| Perpendicular | | PointOnLine |

**Decision:** Sử dụng **libslvs** (SolveSpace C library) - đã proven trong FreeCAD.

---

## 3. Feature System - Extrude, Revolve, Boolean

**IFeature hierarchy mở rộng:**

```
IFeature (abstract)
├── SketchBasedFeature (abstract)
│   ├── ExtrudeFeature      ← BRepPrimAPI_MakePrism
│   ├── CutExtrudeFeature   ← Extrude + Boolean cut
│   ├── RevolveFeature      ← BRepPrimAPI_MakeRevol
│   └── CutRevolveFeature   ← Revolve + Boolean cut
│
├── DressUpFeature (abstract)
│   ├── FilletFeature       ← BRepFilletAPI_MakeFillet
│   └── ChamferFeature      ← BRepFilletAPI_MakeChamfer
│
├── BooleanFeature
│   ├── Union               ← BRepAlgoAPI_Fuse
│   ├── Cut                 ← BRepAlgoAPI_Cut
│   └── Intersect           ← BRepAlgoAPI_Common
│
└── TubeFeature (existing)  ← Workflow B tubes
```

**ExtrudeFeature implementation:**

```cpp
class ExtrudeFeature : public SketchBasedFeature {
    Sketch* m_sketch;           // Source sketch
    double m_depth = 10.0;      // Extrusion depth
    bool m_symmetric = false;   // Extrude both directions

    bool recompute() override {
        // 1. Get closed wire from sketch
        TopoDS_Wire wire = m_sketch->toWire();

        // 2. Make face from wire
        BRepBuilderAPI_MakeFace faceMaker(wire);
        TopoDS_Face face = faceMaker.Face();

        // 3. Extrude face
        gp_Vec direction = m_sketch->plane().normal() * m_depth;
        BRepPrimAPI_MakePrism prism(face, direction);

        m_shape = prism.Shape();
        return true;
    }
};
```

---

## 4. Sketch → Wire → Face Conversion

**Geometry pipeline:**

```
SketchEntities          OCCT Geometry           Topology
─────────────────────────────────────────────────────────
SketchPoint      →      gp_Pnt           →      TopoDS_Vertex
SketchLine       →      GC_MakeLine      →      TopoDS_Edge
SketchCircle     →      GC_MakeCircle    →      TopoDS_Edge
SketchArc        →      GC_MakeArcOfCircle →    TopoDS_Edge
                              ↓
                    BRepBuilderAPI_MakeWire
                              ↓
                        TopoDS_Wire
                              ↓
                    BRepBuilderAPI_MakeFace
                              ↓
                        TopoDS_Face
```

**Sketch class extensions:**

```cpp
class Sketch {
public:
    // New methods needed
    TopoDS_Wire toWire() const;           // For extrude
    TopoDS_Face toFace() const;           // Convenience
    bool isClosed() const;                // Can extrude?
    std::vector<TopoDS_Wire> allWires();  // Multiple profiles

    // Validation
    bool hasOpenEndpoints() const;
    std::vector<gp_Pnt> openEndpoints() const;
};
```

**Profile validation before Extrude:**

| Check | Action if fail |
|-------|----------------|
| Profile closed? | Highlight open endpoints |
| Self-intersecting? | Error message |
| Multiple loops? | Ask: outer + holes? |
| Zero area? | Error message |

---

## 5. UI/UX Workflow - Hybrid Mode Switching

**App Modes:**

| Mode | Trigger | UI Changes |
|------|---------|------------|
| Normal | Default, Escape | 3D navigation, selection |
| Sketch | Double-click Sketch | 2D view, constraint toolbar |
| Tube | Click "New Tube" | Click on STL mesh |

**Sketch Mode UI:**

```
┌─────────────────────────────────────────────────────────┐
│ Sketch Toolbar:                                          │
│ [Line] [Rectangle] [Circle] [Arc] [Trim] [Offset]       │
│ ─────────────────────────────────────────────────────── │
│ Constraint Toolbar:                                      │
│ [Coincident] [Horizontal] [Vertical] [Parallel] [Equal] │
│ [Distance] [Angle] [Radius] [Fix]                       │
│ ─────────────────────────────────────────────────────── │
│ Status: DOF = 3 (underconstrained)                      │
│ [Close Sketch] [Cancel]                                  │
└─────────────────────────────────────────────────────────┘
```

---

## 6. Implementation Roadmap

### Phase A: SolveSpace Integration (Foundation)
- A1. Build libslvs từ source
- A2. Wrap libslvs trong SketchSolver
- A3. Test: 2 lines + perpendicular constraint

### Phase B: Sketch Enhancement (2D drawing)
- B1. Sketch → TopoDS_Wire conversion
- B2. Profile validation (closed check)
- B3. Sketch editing trong Viewer
- B4. Constraint visualization

### Phase C: 3D Features (Extrude, Cut, Boolean)
- C1. ExtrudeFeature
- C2. CutExtrudeFeature
- C3. RevolveFeature
- C4. FilletFeature
- C5. BooleanFeature

### Phase D: UI Integration (Mode switching)
- D1. Mode switching (Normal/Sketch/Tube)
- D2. Sketch toolbar
- D3. Feature tree với edit
- D4. Property panel cho features

---

## 7. Tech Stack

| Component | Technology |
|-----------|------------|
| Constraint Solver | libslvs (SolveSpace) |
| 3D Kernel | OpenCASCADE 7.9 |
| 3D Viewer | VTK 9.3 |
| UI Framework | Qt 6.8 |
| Build System | CMake 3.20+ |

---

## 8. Success Criteria

- [ ] Vẽ sketch với constraints, DOF = 0
- [ ] Extrude sketch thành solid
- [ ] Cut hole trong solid
- [ ] Vẽ tube trên STL mesh (existing workflow)
- [ ] Export combined result to STEP
- [ ] Undo/redo cho tất cả operations
