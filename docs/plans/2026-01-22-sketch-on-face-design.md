# Sketch on Face Design

**Date**: 2026-01-22
**Status**: Ready for Implementation

## Overview

Implement SolidWorks-style "Sketch on Face" functionality - allowing users to create sketches directly on planar faces of existing 3D features.

## User Workflow

1. User has a 3D solid (from Extrude, Revolve, etc.)
2. User clicks "New Sketch" or presses S
3. System displays:
   - Reference planes (Front, Top, Right)
   - Message: "Select a plane or face"
4. User can click:
   - Reference plane → create sketch on that plane
   - Face of solid → check if planar → create sketch
5. If clicked face is not planar → show warning message
6. Camera orients to plane/face normal

## Technical Design

### 1. Face Picking (VTK → OCCT Face)

**Challenge**: VTK renders triangulated mesh, doesn't preserve TopoDS_Face info.

**Solution**: Maintain mapping between VTK cells and OCCT faces.

```cpp
struct FaceMapping {
    TopoDS_Face face;
    int startCellIndex;
    int endCellIndex;
};
std::vector<FaceMapping> m_faceMappings;
```

When meshing the shape, record face boundaries:
- Before each face's triangles: record start index
- After each face's triangles: record end index

### 2. Face Analysis (Check Planar)

Use `BRepAdaptor_Surface` to analyze surface type:

```cpp
#include <BRepAdaptor_Surface.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <gp_Pln.hxx>

bool isPlanarFace(const TopoDS_Face& face, gp_Pln& outPlane) {
    BRepAdaptor_Surface adaptor(face);

    if (adaptor.GetType() == GeomAbs_Plane) {
        outPlane = adaptor.Plane();

        // Handle face orientation
        if (face.Orientation() == TopAbs_REVERSED) {
            outPlane = gp_Pln(outPlane.Location(),
                              outPlane.Axis().Direction().Reversed());
        }
        return true;
    }
    return false;
}
```

### 3. Surface Types

| Surface Type | Sketch Allowed? | Reason |
|--------------|-----------------|--------|
| `GeomAbs_Plane` | ✅ | Flat surface |
| `GeomAbs_Cylinder` | ❌ | Curved |
| `GeomAbs_Cone` | ❌ | Curved |
| `GeomAbs_Sphere` | ❌ | Curved |
| `GeomAbs_Torus` | ❌ | Curved |
| `GeomAbs_BSplineSurface` | ❌ | Freeform |

### 4. Plane Conversion

```cpp
TubeCAD::Geometry::Plane planeFromOcct(const gp_Pln& pln) {
    gp_Pnt origin = pln.Location();
    gp_Dir normal = pln.Axis().Direction();

    return TubeCAD::Geometry::Plane(
        TubeCAD::Geometry::Point3(origin.X(), origin.Y(), origin.Z()),
        TubeCAD::Geometry::Vector3(normal.X(), normal.Y(), normal.Z())
    );
}
```

## Implementation Tasks

### Phase 1: Face Picking Infrastructure
- [ ] Add FaceMapping struct to VTKViewerWidget
- [ ] Modify setPartDocumentShape() to build face mappings
- [ ] Add pickFaceAtScreenPos() method
- [ ] Test face picking works correctly

### Phase 2: Face Analysis
- [ ] Add isPlanarFace() utility function
- [ ] Add planeFromOcct() conversion function
- [ ] Add FaceInfo struct with face type info

### Phase 3: Integration
- [ ] Modify onNewSketch() to handle face clicks
- [ ] Add face highlight on hover (planar = green, non-planar = red)
- [ ] Create sketch on selected face
- [ ] Orient camera to face normal

### Phase 4: Polish
- [ ] Show tooltip with face type on hover
- [ ] Add visual feedback during selection mode
- [ ] Handle edge cases (no solid, empty shape)

## Files to Modify

```
src/viewer/VTKViewerWidget.h/cpp  - Face picking, face mapping
src/app/MainWindow.cpp            - onNewSketch integration
libs/TubeCAD.Geometry/            - Add plane conversion utilities
```

## Optional Enhancements (Future)

- Face offset plane (create plane parallel to face with offset)
- Sketch on curved surfaces (wrap sketch)
- Multi-face selection for complex operations
