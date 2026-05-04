# Straight Notched Tube Export Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a new, independent TubeCAD export feature that converts selected or all bent/notched tubes into straight 3D STEP/STL tubes with preserved notch/coping geometry, bend-zone annotations, and JSON reports.

**Architecture:** Add a new `src/core/export` module. It does not change current `RollCageProject::exportSTEP()`, `exportSTL()`, or `TubeBuilder::exportLRA()` behavior. The module maps bent geometry to material coordinates `(s, theta, r)`, rebuilds a straight hollow tube, applies normalized notch cuts, writes STEP/STL/report files, and exposes separate UI actions.

**Tech Stack:** C++17, Qt6, OpenCASCADE 7.9, CMake/CTest, existing `TubeMember`, `CenterlineSegment`, `RollCageProject`.

---

## Required Context

- Spec: `docs/superpowers/specs/2026-05-01-straight-notched-tube-export-design.md`
- Research: `docs/research-straight-notched-tube-export.md`
- Tube types: `src/core/occt/RollCageProject.h`, `src/core/occt/TubeBuilder.h`
- UI: `src/app/MainWindow.h`, `src/app/MainWindow.cpp`
- Build: `CMakeLists.txt`, `tests/CMakeLists.txt`

## New Files

- `src/core/export/StraightExportTypes.h`
- `src/core/export/DevelopedCenterline.h/.cpp`
- `src/core/export/TubeMaterialMapper.h/.cpp`
- `src/core/export/StraightTubeBuilder.h/.cpp`
- `src/core/export/CutNormalizer.h/.cpp`
- `src/core/export/NotchLoopExtractor.h/.cpp`
- `src/core/export/StraightTubeStepWriter.h/.cpp`
- `src/core/export/StraightNotchedTubeExporter.h/.cpp`
- `tests/Unit/test_straight_notched_export.cpp`
- `docs/straight-notched-tube-export-verification.md`

## Modified Files

- `CMakeLists.txt`
- `tests/CMakeLists.txt`
- `src/app/MainWindow.h`
- `src/app/MainWindow.cpp`
- `src/core/occt/RollCageProject.h/.cpp` only if const accessors are missing.

---

## Task 1: Test Harness and Shared Types

**Files:**
- Create: `src/core/export/StraightExportTypes.h`
- Create: `tests/Unit/test_straight_notched_export.cpp`
- Modify: `tests/CMakeLists.txt`
- Modify: `CMakeLists.txt`

- [ ] **Step 1: Create `StraightExportTypes.h`**

Define namespace `TubeCAD::Export` with these exact types:

```cpp
#pragma once
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>
#include <TopoDS_Shape.hxx>
#include <vector>

namespace TubeCAD::Export {
constexpr double kDistanceToleranceMm = 1.0e-6;

enum class DevelopedSegmentType { Line, Arc };
enum class CutNormalizationMode { NormalToTubeSurface, PreserveOriginalFaceAngle };

inline QString cutNormalizationModeName(CutNormalizationMode mode) {
    return mode == CutNormalizationMode::NormalToTubeSurface
        ? QStringLiteral("normalToTubeSurface")
        : QStringLiteral("preserveOriginalFaceAngle");
}

struct TubeFrame { gp_Pnt origin; gp_Dir tangent{1,0,0}; gp_Dir normal{0,1,0}; gp_Dir binormal{0,0,1}; };
struct BendZone { QString id; double sStartMm=0; double sEndMm=0; double bendAngleDeg=0; double radiusMm=0; };
struct MaterialPoint { double sMm=0; double thetaRad=0; double radiusMm=0; };
struct NotchLoop { QString id; int tubeId=-1; int relatedTubeId=-1; std::vector<gp_Pnt> bentPoints; };
struct MappedNotchLoop { QString id; int tubeId=-1; int relatedTubeId=-1; std::vector<MaterialPoint> materialPoints; double sMinMm=0; double sMaxMm=0; bool overlapsBend=false; QStringList overlapBendIds; QStringList warnings; };
struct NormalizedCut { QString id; CutNormalizationMode mode=CutNormalizationMode::NormalToTubeSurface; TopoDS_Shape cuttingTool; QStringList warnings; };

struct StraightExportOptions { bool writeStep=true; bool writeStl=false; bool writeReport=true; bool includeStepAnnotations=true; CutNormalizationMode cutNormalizationMode=CutNormalizationMode::NormalToTubeSurface; double notchSampleToleranceMm=0.25; };
struct StraightExportResult { bool success=false; QStringList outputFiles; QStringList warnings; QString errorMessage; };
struct StraightTubeReport { int tubeId=-1; QString tubeName; double outerDiameterMm=0; double wallThicknessMm=0; double developedLengthMm=0; QString cutNormalizationMode=QStringLiteral("normalToTubeSurface"); QString bendCompensationMode=QStringLiteral("geometricOnly"); std::vector<BendZone> bendZones; std::vector<MappedNotchLoop> notches; QStringList warnings; QStringList outputFiles; QJsonObject toJson() const; };
}
```

- [ ] **Step 2: Create smoke test**

Create `tests/Unit/test_straight_notched_export.cpp`:

```cpp
#include <core/export/StraightExportTypes.h>
#include <cmath>
#include <iostream>
#define EXPECT_TRUE(e) do{if(!(e)){std::cerr<<"FAIL " #e " line "<<__LINE__<<std::endl;return 1;}}while(0)
#define EXPECT_EQ(a,b) do{if(!((a)==(b))){std::cerr<<"FAIL EQ line "<<__LINE__<<std::endl;return 1;}}while(0)
#define EXPECT_NEAR(a,b,t) do{if(std::abs((a)-(b))>(t)){std::cerr<<"FAIL NEAR line "<<__LINE__<<std::endl;return 1;}}while(0)
int main(){ using namespace TubeCAD::Export; StraightExportOptions o; EXPECT_TRUE(o.writeStep); EXPECT_TRUE(!o.writeStl); EXPECT_EQ(cutNormalizationModeName(o.cutNormalizationMode), QStringLiteral("normalToTubeSurface")); MaterialPoint p{12.5,1.0,19.05}; EXPECT_NEAR(p.sMm,12.5,1e-9); std::cout<<"Straight notched export tests passed"<<std::endl; return 0; }
```

- [ ] **Step 3: Update `tests/CMakeLists.txt`**

Append:

```cmake
add_executable(test_straight_notched_export Unit/test_straight_notched_export.cpp)
target_include_directories(test_straight_notched_export PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_straight_notched_export PRIVATE Qt6::Core TKernel TKMath)
set_target_properties(test_straight_notched_export PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StraightNotchedExportTest COMMAND test_straight_notched_export)
```

- [ ] **Step 4: Update root `CMakeLists.txt`**

Add to `HEADERS`:

```cmake
src/core/export/StraightExportTypes.h
```

- [ ] **Step 5: Build and run**

```powershell
cmake -S . -B build -DTUBECAD_BUILD_TESTS=ON -DTUBECAD_BUILD_NEW_LIBS=ON
cmake --build build --config Debug --target test_straight_notched_export
ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure
```

Expected: PASS.

- [ ] **Step 6: Commit**

```powershell
git add CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_straight_notched_export.cpp src/core/export/StraightExportTypes.h
git commit -m "test: add straight notched export harness"
```

---

## Task 2: DevelopedCenterline

**Files:**
- Create: `src/core/export/DevelopedCenterline.h`
- Create: `src/core/export/DevelopedCenterline.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

- [ ] **Step 1: Add failing tests**

Extend the test file with:

```cpp
#include <core/export/DevelopedCenterline.h>
#include <core/occt/TubeBuilder.h>
static int testDevelopedLine(){ using namespace TubeCAD::Export; CenterlineSegment s; s.type=CenterlineSegmentType::Line; s.p1=gp_Pnt(0,0,0); s.p2=gp_Pnt(100,0,0); DevelopedCenterline c; EXPECT_TRUE(c.buildFromSegments({s})); EXPECT_NEAR(c.totalLengthMm(),100,1e-6); EXPECT_EQ(c.bendZones().size(),size_t(0)); auto f=c.frameAt(50); EXPECT_TRUE(f.has_value()); EXPECT_NEAR(f->origin.X(),50,1e-6); return 0; }
static int testDevelopedArc(){ using namespace TubeCAD::Export; CenterlineSegment a; a.type=CenterlineSegmentType::Arc; a.center=gp_Pnt(0,0,0); a.radius=50; a.normal=gp_Dir(0,0,1); a.p1=gp_Pnt(50,0,0); a.p2=gp_Pnt(35.3553390593,35.3553390593,0); a.p3=gp_Pnt(0,50,0); DevelopedCenterline c; EXPECT_TRUE(c.buildFromSegments({a})); EXPECT_NEAR(c.totalLengthMm(),50*M_PI/2,1e-6); EXPECT_EQ(c.bendZones().size(),size_t(1)); EXPECT_NEAR(c.bendZones()[0].bendAngleDeg,90,1e-6); return 0; }
```

Call both from `main()`.

- [ ] **Step 2: Implement header**

`src/core/export/DevelopedCenterline.h`:

```cpp
#pragma once
#include "StraightExportTypes.h"
#include <core/occt/TubeBuilder.h>
#include <core/occt/RollCageProject.h>
#include <optional>
namespace TubeCAD::Export {
struct DevelopedSegment { DevelopedSegmentType type=DevelopedSegmentType::Line; double sStartMm=0,sEndMm=0,lengthMm=0; gp_Pnt p1,p2,p3,center; gp_Dir arcNormal{0,0,1}; double radiusMm=0,signedSweepRad=0; };
class DevelopedCenterline { public: bool buildFromTube(const TubeMember& tube); bool buildFromSegments(const std::vector<CenterlineSegment>& segments); double totalLengthMm() const {return m_totalLengthMm;} const std::vector<DevelopedSegment>& segments() const {return m_segments;} const std::vector<BendZone>& bendZones() const {return m_bendZones;} std::optional<gp_Pnt> pointAt(double sMm) const; std::optional<TubeFrame> frameAt(double sMm) const; std::optional<double> projectPointToS(const gp_Pnt& point) const; private: bool appendLine(const CenterlineSegment& s); bool appendArc(const CenterlineSegment& s); double arcSweepThroughMidpoint(const CenterlineSegment& s) const; std::vector<DevelopedSegment> m_segments; std::vector<BendZone> m_bendZones; double m_totalLengthMm=0; };
}
```

- [ ] **Step 3: Implement cpp**

`src/core/export/DevelopedCenterline.cpp` implements:

- `buildFromTube(tube)` calls `buildFromSegments(tube.builderSegments)`.
- line length with `p1.Distance(p2)`.
- arc sweep using signed angle from `p1` to `p3` around `normal`; if midpoint is not on positive sweep, use negative sweep.
- `pointAt(s)` evaluates line interpolation or arc rotation.
- `frameAt(s)` returns tangent and stable normal/binormal.
- `projectPointToS(point)` samples each segment at 64 intervals and returns nearest `s`.

Use this core formula in the cpp:

```cpp
double angle = std::atan2(gp_Vec(normal).Dot(v1.Crossed(v2)), v1.Dot(v2));
if (angle < 0) angle += 2.0 * M_PI;
```

For arc frame use radial as `normal`, tangent as `arcNormal x radial` reversed for negative sweep, and `binormal = tangent x normal`.

- [ ] **Step 4: CMake**

Add to root `SOURCES`/`HEADERS` and test target:

```cmake
src/core/export/DevelopedCenterline.cpp
src/core/export/DevelopedCenterline.h
../src/core/export/DevelopedCenterline.cpp
```

- [ ] **Step 5: Verify**

```powershell
cmake --build build --config Debug --target test_straight_notched_export
ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure
```

Expected: PASS.

- [ ] **Step 6: Commit**

```powershell
git add CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_straight_notched_export.cpp src/core/export/DevelopedCenterline.h src/core/export/DevelopedCenterline.cpp
git commit -m "feat: add developed tube centerline mapping"
```

---

## Task 3: TubeMaterialMapper

**Files:**
- Create: `src/core/export/TubeMaterialMapper.h/.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

- [ ] **Step 1: Add tests**

Add:

```cpp
#include <core/export/TubeMaterialMapper.h>
static int testMapperLine(){ using namespace TubeCAD::Export; CenterlineSegment s; s.type=CenterlineSegmentType::Line; s.p1=gp_Pnt(0,0,0); s.p2=gp_Pnt(100,0,0); DevelopedCenterline c; EXPECT_TRUE(c.buildFromSegments({s})); TubeMaterialMapper m(c); auto mp=m.bentPointToMaterial(gp_Pnt(25,10,0)); EXPECT_TRUE(mp.has_value()); EXPECT_NEAR(mp->sMm,25,1e-3); EXPECT_NEAR(mp->radiusMm,10,1e-3); gp_Pnt p=m.materialToStraightPoint(*mp); EXPECT_NEAR(p.X(),25,1e-6); return 0; }
static int testMapperBendWarning(){ using namespace TubeCAD::Export; CenterlineSegment a; a.type=CenterlineSegmentType::Arc; a.center=gp_Pnt(0,0,0); a.radius=50; a.normal=gp_Dir(0,0,1); a.p1=gp_Pnt(50,0,0); a.p2=gp_Pnt(35.3553390593,35.3553390593,0); a.p3=gp_Pnt(0,50,0); DevelopedCenterline c; EXPECT_TRUE(c.buildFromSegments({a})); TubeMaterialMapper m(c); MappedNotchLoop loop; loop.id="N1"; loop.materialPoints.push_back({10,0,20}); loop.materialPoints.push_back({20,0.2,20}); m.annotateBendOverlap(loop); EXPECT_TRUE(loop.overlapsBend); EXPECT_EQ(loop.overlapBendIds.size(),1); return 0; }
```

Call both from `main()`.

- [ ] **Step 2: Implement header**

```cpp
#pragma once
#include "DevelopedCenterline.h"
namespace TubeCAD::Export {
class TubeMaterialMapper { public: explicit TubeMaterialMapper(const DevelopedCenterline& c); std::optional<MaterialPoint> bentPointToMaterial(const gp_Pnt& p) const; gp_Pnt materialToStraightPoint(const MaterialPoint& mp) const; void annotateBendOverlap(MappedNotchLoop& loop) const; private: const DevelopedCenterline& m_centerline; };
}
```

- [ ] **Step 3: Implement cpp**

```cpp
#include "TubeMaterialMapper.h"
#include <gp_Vec.hxx>
#include <cmath>
#include <limits>
namespace TubeCAD::Export {
TubeMaterialMapper::TubeMaterialMapper(const DevelopedCenterline& c):m_centerline(c){}
std::optional<MaterialPoint> TubeMaterialMapper::bentPointToMaterial(const gp_Pnt& p) const { auto s=m_centerline.projectPointToS(p); if(!s) return std::nullopt; auto f=m_centerline.frameAt(*s); if(!f) return std::nullopt; gp_Vec v(f->origin,p); double r=v.Magnitude(); if(r<=kDistanceToleranceMm) return std::nullopt; double n=v.Dot(gp_Vec(f->normal)); double b=v.Dot(gp_Vec(f->binormal)); return MaterialPoint{*s,std::atan2(b,n),r}; }
gp_Pnt TubeMaterialMapper::materialToStraightPoint(const MaterialPoint& mp) const { return gp_Pnt(mp.sMm, mp.radiusMm*std::cos(mp.thetaRad), mp.radiusMm*std::sin(mp.thetaRad)); }
void TubeMaterialMapper::annotateBendOverlap(MappedNotchLoop& loop) const { if(loop.materialPoints.empty()) return; loop.sMinMm=std::numeric_limits<double>::max(); loop.sMaxMm=-std::numeric_limits<double>::max(); for(const auto& p:loop.materialPoints){loop.sMinMm=std::min(loop.sMinMm,p.sMm); loop.sMaxMm=std::max(loop.sMaxMm,p.sMm);} for(const auto& z:m_centerline.bendZones()){ if(loop.sMaxMm>=z.sStartMm && loop.sMinMm<=z.sEndMm){ loop.overlapsBend=true; loop.overlapBendIds.push_back(z.id); loop.warnings.push_back(QStringLiteral("Notch %1 overlaps bend zone %2 with geometric-only compensation.").arg(loop.id,z.id)); } } }
}
```

- [ ] **Step 4: CMake, verify, commit**

Add files to root and test CMake, then run:

```powershell
cmake --build build --config Debug --target test_straight_notched_export
ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure
git add CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_straight_notched_export.cpp src/core/export/TubeMaterialMapper.h src/core/export/TubeMaterialMapper.cpp
git commit -m "feat: map bent tube points to material coordinates"
```

---

## Task 4: StraightTubeBuilder

**Files:**
- Create: `src/core/export/StraightTubeBuilder.h/.cpp`
- Modify: tests and CMake.

- [ ] **Step 1: Add tests**

Add:

```cpp
#include <core/export/StraightTubeBuilder.h>
#include <BRepCheck_Analyzer.hxx>
static int testStraightTubeBuilder(){ using namespace TubeCAD::Export; StraightTubeBuilder b; TopoDS_Shape s=b.buildHollowTube(100,20,2); EXPECT_TRUE(!s.IsNull()); BRepCheck_Analyzer a(s); EXPECT_TRUE(a.IsValid()); auto rings=b.buildBendMarkerRings({{"B1",10,20,45,50}},10); EXPECT_EQ(rings.size(),size_t(2)); EXPECT_TRUE(!rings[0].IsNull()); return 0; }
```

Call from `main()`.

- [ ] **Step 2: Implement header**

```cpp
#pragma once
#include "StraightExportTypes.h"
namespace TubeCAD::Export { class StraightTubeBuilder { public: TopoDS_Shape buildHollowTube(double lengthMm,double outerDiameterMm,double wallThicknessMm) const; std::vector<TopoDS_Shape> buildBendMarkerRings(const std::vector<BendZone>& zones,double outerRadiusMm) const; }; }
```

- [ ] **Step 3: Implement cpp**

```cpp
#include "StraightTubeBuilder.h"
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
namespace TubeCAD::Export {
TopoDS_Shape StraightTubeBuilder::buildHollowTube(double length,double od,double wt) const { double ro=od*0.5; double ri=ro-wt; if(length<=0||ro<=0||ri<=0) return {}; TopoDS_Shape outer=BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0,0,0),gp_Dir(1,0,0)),ro,length).Shape(); TopoDS_Shape inner=BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(-1,0,0),gp_Dir(1,0,0)),ri,length+2).Shape(); BRepAlgoAPI_Cut cut(outer,inner); cut.SetFuzzyValue(1e-5); cut.Build(); if(!cut.IsDone()) return {}; TopoDS_Shape r=cut.Shape(); BRepCheck_Analyzer a(r); return a.IsValid()?r:TopoDS_Shape(); }
std::vector<TopoDS_Shape> StraightTubeBuilder::buildBendMarkerRings(const std::vector<BendZone>& zones,double radius) const { std::vector<TopoDS_Shape> out; for(const auto& z:zones){ for(double s:{z.sStartMm,z.sEndMm}){ gp_Circ c(gp_Ax2(gp_Pnt(s,0,0),gp_Dir(1,0,0)),radius*1.002); TopoDS_Edge e=BRepBuilderAPI_MakeEdge(c); out.push_back(BRepBuilderAPI_MakeWire(e)); } } return out; }
}
```

- [ ] **Step 4: CMake, verify, commit**

Add source/header to root and test CMake. Test target needs `TKBRep TKTopAlgo TKPrim TKBool TKBO TKGeomBase TKG3d`.

```powershell
cmake --build build --config Debug --target test_straight_notched_export
ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure
git add CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_straight_notched_export.cpp src/core/export/StraightTubeBuilder.h src/core/export/StraightTubeBuilder.cpp
git commit -m "feat: build straight hollow tube export geometry"
```

---

## Task 5: CutNormalizer

**Files:**
- Create: `src/core/export/CutNormalizer.h/.cpp`
- Modify: tests and CMake.

- [ ] **Step 1: Add test**

```cpp
#include <core/export/CutNormalizer.h>
static int testCutNormalizer(){ using namespace TubeCAD::Export; NotchLoop loop; loop.id="N1"; std::vector<MaterialPoint> pts={{20,-0.2,10},{20,0.2,10},{30,0.2,10},{30,-0.2,10}}; CutNormalizer n; auto cut=n.buildCuttingTool(loop,pts,10,8,CutNormalizationMode::NormalToTubeSurface); EXPECT_TRUE(!cut.cuttingTool.IsNull()); EXPECT_EQ(cut.mode,CutNormalizationMode::NormalToTubeSurface); return 0; }
```

Call from `main()`.

- [ ] **Step 2: Implement header**

```cpp
#pragma once
#include "StraightExportTypes.h"
namespace TubeCAD::Export { class CutNormalizer { public: NormalizedCut buildCuttingTool(const NotchLoop& loop,const std::vector<MaterialPoint>& materialLoop,double outerRadiusMm,double innerRadiusMm,CutNormalizationMode mode) const; private: gp_Pnt straightPointAt(double s,double theta,double r) const; }; }
```

- [ ] **Step 3: Implement cpp**

```cpp
#include "CutNormalizer.h"
#include <BRep_Builder.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopoDS_Compound.hxx>
#include <cmath>
namespace TubeCAD::Export {
gp_Pnt CutNormalizer::straightPointAt(double s,double th,double r) const { return gp_Pnt(s,r*std::cos(th),r*std::sin(th)); }
NormalizedCut CutNormalizer::buildCuttingTool(const NotchLoop& loop,const std::vector<MaterialPoint>& pts,double ro,double ri,CutNormalizationMode mode) const { NormalizedCut out; out.id=loop.id; out.mode=mode; if(mode!=CutNormalizationMode::NormalToTubeSurface){ out.warnings<<"PreserveOriginalFaceAngle is not implemented; using normalToTubeSurface."; out.mode=CutNormalizationMode::NormalToTubeSurface; } if(pts.size()<3||ro<=ri){ out.warnings<<"Notch loop has insufficient points for cut normalization."; return out; } BRep_Builder builder; TopoDS_Compound comp; builder.MakeCompound(comp); for(size_t i=0;i<pts.size();++i){ const auto&a=pts[i]; const auto&b=pts[(i+1)%pts.size()]; BRepBuilderAPI_MakePolygon poly; poly.Add(straightPointAt(a.sMm,a.thetaRad,ro+1)); poly.Add(straightPointAt(b.sMm,b.thetaRad,ro+1)); poly.Add(straightPointAt(b.sMm,b.thetaRad,std::max(0.1,ri-1))); poly.Add(straightPointAt(a.sMm,a.thetaRad,std::max(0.1,ri-1))); poly.Close(); if(poly.IsDone()){ TopoDS_Face f=BRepBuilderAPI_MakeFace(poly.Wire()); if(!f.IsNull()) builder.Add(comp,f); } } out.cuttingTool=comp; return out; }
}
```

- [ ] **Step 4: CMake, verify, commit**

Add source/header to root and test CMake. Run:

```powershell
cmake --build build --config Debug --target test_straight_notched_export
ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure
git add CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_straight_notched_export.cpp src/core/export/CutNormalizer.h src/core/export/CutNormalizer.cpp
git commit -m "feat: add normal-to-surface tube cut normalizer"
```

---

## Task 6: NotchLoopExtractor MVP

**Files:**
- Create: `src/core/export/NotchLoopExtractor.h/.cpp`
- Modify: tests and CMake.

- [ ] **Step 1: Add test**

```cpp
#include <core/export/NotchLoopExtractor.h>
static int testNotchExtractorEmpty(){ using namespace TubeCAD::Export; TubeMember t; t.id=7; t.name="Untrimmed"; t.isBuilt=true; t.isTrimmed=false; NotchLoopExtractor e; auto loops=e.extractFromTube(t,0.25); EXPECT_EQ(loops.size(),size_t(0)); return 0; }
```

Call from `main()`.

- [ ] **Step 2: Implement header**

```cpp
#pragma once
#include "StraightExportTypes.h"
#include <core/occt/RollCageProject.h>
namespace TubeCAD::Export { class NotchLoopExtractor { public: std::vector<NotchLoop> extract(const RollCageProject& project,const TubeMember& tube,double sampleToleranceMm) const; std::vector<NotchLoop> extractFromTube(const TubeMember& tube,double sampleToleranceMm) const; private: std::vector<NotchLoop> extractFallbackBoundaryLoops(const TubeMember& tube,double sampleToleranceMm) const; }; }
```

- [ ] **Step 3: Implement cpp**

```cpp
#include "NotchLoopExtractor.h"
#include <BRep_Tool.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <Geom_Curve.hxx>
namespace TubeCAD::Export {
std::vector<NotchLoop> NotchLoopExtractor::extract(const RollCageProject&,const TubeMember& tube,double tol) const { return extractFromTube(tube,tol); }
std::vector<NotchLoop> NotchLoopExtractor::extractFromTube(const TubeMember& tube,double tol) const { if(!tube.isBuilt||!tube.isTrimmed||tube.trimmedShape.IsNull()) return {}; return extractFallbackBoundaryLoops(tube,tol); }
std::vector<NotchLoop> NotchLoopExtractor::extractFallbackBoundaryLoops(const TubeMember& tube,double tol) const { std::vector<NotchLoop> loops; int idx=0; int samples=std::max(8,int(10.0/std::max(0.05,tol))); for(TopExp_Explorer ex(tube.trimmedShape,TopAbs_EDGE);ex.More();ex.Next()){ TopoDS_Edge edge=TopoDS::Edge(ex.Current()); Standard_Real first=0,last=0; TopLoc_Location loc; Handle(Geom_Curve) c=BRep_Tool::Curve(edge,loc,first,last); if(c.IsNull()) continue; NotchLoop loop; loop.id=QStringLiteral("N%1").arg(++idx); loop.tubeId=tube.id; for(int i=0;i<=samples;++i){ double u=first+(last-first)*double(i)/samples; gp_Pnt p=c->Value(u); p.Transform(loc.Transformation()); loop.bentPoints.push_back(p); } if(loop.bentPoints.size()>=3) loops.push_back(loop); } return loops; }
}
```

- [ ] **Step 4: CMake, verify, commit**

Add source/header to root and test CMake. If RollCage symbols are needed in tests, add `../src/core/occt/RollCageProject.cpp` only after verifying the link error.

```powershell
cmake --build build --config Debug --target test_straight_notched_export
ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure
git add CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_straight_notched_export.cpp src/core/export/NotchLoopExtractor.h src/core/export/NotchLoopExtractor.cpp
git commit -m "feat: add notch loop extraction entry point"
```

---

## Task 7: Writers and JSON Report

**Files:**
- Create: `src/core/export/StraightTubeStepWriter.h/.cpp`
- Modify: tests and CMake.

- [ ] **Step 1: Add JSON test**

```cpp
#include <core/export/StraightTubeStepWriter.h>
#include <QJsonArray>
static int testReportJson(){ using namespace TubeCAD::Export; StraightTubeReport r; r.tubeId=3; r.tubeName="Tube 3"; r.outerDiameterMm=25; r.wallThicknessMm=2; r.developedLengthMm=500; r.warnings<<"sample warning"; QJsonObject j=r.toJson(); EXPECT_EQ(j.value("tubeId").toInt(),3); EXPECT_EQ(j.value("cutNormalizationMode").toString(),QStringLiteral("normalToTubeSurface")); EXPECT_EQ(j.value("bendCompensationMode").toString(),QStringLiteral("geometricOnly")); EXPECT_TRUE(j.value("warnings").toArray().size()==1); return 0; }
```

Call from `main()`.

- [ ] **Step 2: Implement header**

```cpp
#pragma once
#include "StraightExportTypes.h"
namespace TubeCAD::Export { class StraightTubeStepWriter { public: bool writeStep(const TopoDS_Shape& tubeShape,const std::vector<TopoDS_Shape>& markerShapes,const QString& path,bool includeAnnotations,QStringList& warnings) const; bool writeStl(const TopoDS_Shape& tubeShape,const QString& path,QString& errorMessage) const; bool writeReport(const StraightTubeReport& report,const QString& path,QString& errorMessage) const; }; }
```

- [ ] **Step 3: Implement cpp**

```cpp
#include "StraightTubeStepWriter.h"
#include <BRepMesh_IncrementalMesh.hxx>
#include <StlAPI_Writer.hxx>
#include <STEPControl_Writer.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
namespace TubeCAD::Export {
QJsonObject StraightTubeReport::toJson() const { QJsonObject o; o["tubeId"]=tubeId; o["tubeName"]=tubeName; o["outerDiameterMm"]=outerDiameterMm; o["wallThicknessMm"]=wallThicknessMm; o["developedLengthMm"]=developedLengthMm; o["cutNormalizationMode"]=cutNormalizationMode; o["bendCompensationMode"]=bendCompensationMode; QJsonArray zs; for(const auto& z:bendZones){ QJsonObject j; j["id"]=z.id; j["sStartMm"]=z.sStartMm; j["sEndMm"]=z.sEndMm; j["bendAngleDeg"]=z.bendAngleDeg; j["radiusMm"]=z.radiusMm; zs.append(j);} o["bendZones"]=zs; QJsonArray ns; for(const auto& n:notches){ QJsonObject j; j["id"]=n.id; j["sMinMm"]=n.sMinMm; j["sMaxMm"]=n.sMaxMm; j["overlapsBend"]=n.overlapsBend; QJsonArray ids; for(const auto& id:n.overlapBendIds) ids.append(id); j["overlapBendIds"]=ids; ns.append(j);} o["notches"]=ns; QJsonArray ws; for(const auto& w:warnings) ws.append(w); o["warnings"]=ws; QJsonArray fs; for(const auto& f:outputFiles) fs.append(f); o["outputFiles"]=fs; return o; }
bool StraightTubeStepWriter::writeStep(const TopoDS_Shape& shape,const std::vector<TopoDS_Shape>& markers,const QString& path,bool include,QStringList& warnings) const { if(shape.IsNull()){warnings<<"Cannot write STEP: tube shape is null."; return false;} STEPControl_Writer w; w.Transfer(shape,STEPControl_AsIs); if(include){ for(const auto& m:markers) if(!m.IsNull()) w.Transfer(m,STEPControl_AsIs); warnings<<"STEP annotation colors are not available in MVP writer; marker geometry was exported without guaranteed color."; } return w.Write(path.toStdString().c_str())==IFSelect_RetDone; }
bool StraightTubeStepWriter::writeStl(const TopoDS_Shape& shape,const QString& path,QString& err) const { if(shape.IsNull()){err="Cannot write STL: tube shape is null."; return false;} BRepMesh_IncrementalMesh mesh(shape,0.5); mesh.Perform(); StlAPI_Writer w; if(!w.Write(shape,path.toStdString().c_str())){err="StlAPI_Writer failed."; return false;} return true; }
bool StraightTubeStepWriter::writeReport(const StraightTubeReport& report,const QString& path,QString& err) const { QFile f(path); if(!f.open(QIODevice::WriteOnly|QIODevice::Text)){err=QStringLiteral("Cannot open report for writing: %1").arg(path); return false;} f.write(QJsonDocument(report.toJson()).toJson(QJsonDocument::Indented)); return true; }
}
```

- [ ] **Step 4: CMake, verify, commit**

Add source/header to root and test CMake. Test target needs `TKMesh TKSTL TKXSBase TKDE TKDESTEP`.

```powershell
cmake --build build --config Debug --target test_straight_notched_export
ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure
git add CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_straight_notched_export.cpp src/core/export/StraightTubeStepWriter.h src/core/export/StraightTubeStepWriter.cpp
git commit -m "feat: write straight tube export reports and files"
```

---

## Task 8: StraightNotchedTubeExporter Orchestration

**Files:**
- Create: `src/core/export/StraightNotchedTubeExporter.h/.cpp`
- Modify: tests and CMake.
- Modify: `src/core/occt/RollCageProject.h/.cpp` only if const accessors are missing.

- [ ] **Step 1: Add missing-tube test**

```cpp
#include <core/export/StraightNotchedTubeExporter.h>
#include <QTemporaryDir>
static int testExporterRejectsMissingTube(){ using namespace TubeCAD::Export; RollCageProject p; StraightNotchedTubeExporter e; StraightExportOptions o; QTemporaryDir d; EXPECT_TRUE(d.isValid()); auto r=e.exportTube(p,999,d.path()+"/missing",o); EXPECT_TRUE(!r.success); EXPECT_TRUE(r.errorMessage.contains("not found",Qt::CaseInsensitive)); return 0; }
```

Call from `main()`.

- [ ] **Step 2: Ensure const project accessors**

If absent, add to `RollCageProject.h`:

```cpp
const TubeMember* getTube(int tubeId) const;
const std::vector<TubeMember>& tubes() const { return m_tubes; }
```

And to `.cpp`:

```cpp
const TubeMember* RollCageProject::getTube(int tubeId) const { for(const auto& t:m_tubes){ if(t.id==tubeId) return &t; } return nullptr; }
```

- [ ] **Step 3: Implement header**

```cpp
#pragma once
#include "StraightExportTypes.h"
#include <core/occt/RollCageProject.h>
namespace TubeCAD::Export { class StraightNotchedTubeExporter { public: StraightExportResult exportTube(const RollCageProject& project,int tubeId,const QString& outputBasePath,const StraightExportOptions& options) const; StraightExportResult exportAll(const RollCageProject& project,const QString& outputFolder,const StraightExportOptions& options) const; }; }
```

- [ ] **Step 4: Implement cpp orchestration**

`exportTube()` must do these exact checks in order:

1. `project.getTube(tubeId)` exists, else `Tube not found: <id>`.
2. `tube->isBuilt` true, else `must be built before straight export`.
3. valid `outerDiameter` and `wallThickness`.
4. `DevelopedCenterline::buildFromTube(*tube)` succeeds.
5. Build `StraightTubeReport` with `geometricOnly` and `normalToTubeSurface`.
6. Build straight hollow tube with `StraightTubeBuilder`.
7. Extract loops with `NotchLoopExtractor`.
8. Map each loop with `TubeMaterialMapper` and call `annotateBendOverlap()`.
9. Build each cutting tool with `CutNormalizer` and apply `BRepAlgoAPI_Cut` to straight shape.
10. Build marker rings for bend zones.
11. Write STEP/STL/report with `StraightTubeStepWriter`.
12. Return `StraightExportResult` with all output paths and warnings.

`exportAll()` must validate non-empty folder, create it, loop `project.tubes()`, skip unbuilt tubes, call `exportTube()`, continue on failure, and write `_straight_export_summary.json`.

Required includes:

```cpp
#include "DevelopedCenterline.h"
#include "TubeMaterialMapper.h"
#include "NotchLoopExtractor.h"
#include "CutNormalizer.h"
#include "StraightTubeBuilder.h"
#include "StraightTubeStepWriter.h"
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
```

- [ ] **Step 5: CMake, verify, commit**

Add source/header to root and test CMake. If link fails, add required existing sources to test target: `../src/core/occt/RollCageProject.cpp`, `../src/core/occt/TubeBuilder.cpp`, `../src/core/occt/TubeIntersection.cpp`.

```powershell
cmake --build build --config Debug --target test_straight_notched_export
ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure
git add CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_straight_notched_export.cpp src/core/export/StraightNotchedTubeExporter.h src/core/export/StraightNotchedTubeExporter.cpp src/core/occt/RollCageProject.h src/core/occt/RollCageProject.cpp
git commit -m "feat: orchestrate straight notched tube export"
```

---

## Task 9: Separate UI Actions

**Files:**
- Modify: `src/app/MainWindow.h`
- Modify: `src/app/MainWindow.cpp`

- [x] **Step 1: Add slots**

Add to `MainWindow.h` private slots:

```cpp
void onExportSelectedStraightNotchedTube();
void onExportAllStraightNotchedTubes();
```

- [x] **Step 2: Add include and menu actions**

In `MainWindow.cpp`:

```cpp
#include "core/export/StraightNotchedTubeExporter.h"
```

In the existing menu setup, add separate actions without changing existing export actions:

```cpp
QAction* exportSelectedStraightAction = fileMenu->addAction(tr("Export Selected as Straight Notched Tube..."));
connect(exportSelectedStraightAction, &QAction::triggered, this, &MainWindow::onExportSelectedStraightNotchedTube);
QAction* exportAllStraightAction = fileMenu->addAction(tr("Export All as Straight Notched Tubes..."));
connect(exportAllStraightAction, &QAction::triggered, this, &MainWindow::onExportAllStraightNotchedTubes);
```

- [x] **Step 3: Implement handlers**

Selected handler: find `m_rollCageProject->tubes()` item with `isSelected`, ask `QFileDialog::getSaveFileName`, set options `writeStep=true`, `writeStl=false`, `writeReport=true`, call `StraightNotchedTubeExporter::exportTube()`, show `QMessageBox` with output paths and warnings.

Batch handler: ask `QFileDialog::getExistingDirectory`, set same options, call `exportAll()`, show success/warning message.

Use title `Straight Tube Export` for dialogs.

- [x] **Step 4: Verify and commit**

```powershell
cmake --build build --config Debug --target TubeCAD
ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure
git add src/app/MainWindow.h src/app/MainWindow.cpp
git commit -m "feat: add straight notched tube export actions"
```

Note: Task 9 implementation and Release verification completed locally; commit was not run.

---

## Task 10: Verification

**Files:**
- Create: `docs/straight-notched-tube-export-verification.md`

- [x] **Step 1: Run focused tests**

```powershell
cmake --build build --config Debug --target test_straight_notched_export
ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure
```

Expected: PASS.

- [x] **Step 2: Build main app**

```powershell
cmake --build build --config Debug --target TubeCAD
```

Expected: build succeeds.

- [x] **Step 3: Run all configured tests**

```powershell
ctest --test-dir build -C Debug --output-on-failure
```

Expected: all configured tests pass, or any pre-existing failures are documented as unrelated.

- [ ] **Step 4: Manual checks**

1. Launch TubeCAD.
2. Open/create a project with one built tube.
3. Select one tube and run `Export Selected as Straight Notched Tube...`.
4. Confirm `*_straight.step` and `*_straight_report.json` exist.
5. Confirm report has `bendCompensationMode: geometricOnly` and `cutNormalizationMode: normalToTubeSurface`.
6. Open STEP in CAD and confirm it is straight.
7. Run batch export on multiple built tubes and confirm `_straight_export_summary.json` exists.
8. Run existing STEP/STL/LRA exports and confirm behavior is unchanged.

- [x] **Step 5: Write verification note**

Create `docs/straight-notched-tube-export-verification.md`:

```markdown
# Straight Notched Tube Export Verification

## Automated

- `cmake --build build --config Debug --target test_straight_notched_export`: PASS/FAIL
- `ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure`: PASS/FAIL
- `cmake --build build --config Debug --target TubeCAD`: PASS/FAIL
- `ctest --test-dir build -C Debug --output-on-failure`: PASS/FAIL

## Manual

- Selected tube export: PASS/FAIL
- Batch export: PASS/FAIL
- Existing STEP/STL/LRA exports unchanged: PASS/FAIL

## Notes

Record sample file paths, warnings, and CAD viewer observations here.
```

Replace `PASS/FAIL` with actual results.

- [ ] **Step 6: Commit**

```powershell
git add docs/straight-notched-tube-export-verification.md
git commit -m "docs: record straight tube export verification"
```

---

## Known Risks

- `NotchLoopExtractor` starts with an edge-candidate fallback. Production-quality extraction must group connected edges and filter regular tube-end circles.
- STEP annotation color is not guaranteed in the MVP writer. Marker geometry is exported; XCAF colored STEP can be added after the core feature works.
- `CutNormalizer` uses radial face compounds. If Boolean cuts are unreliable, replace them with sewed shells or prism solids.
- Bend-zone notches are geometric-only in MVP. Reports must continue warning unless a future calibrated compensation profile is implemented.

## Self-Review

- Spec coverage: selected export Task 9, batch export Task 8/10, material mapping Task 2/3, bend zones Task 2/4, notch extraction Task 6, cut normalization Task 5, reports Task 7/8, existing exports unchanged Task 9/10.
- Red-flag scan: no unresolved markers.
- Type consistency: all shared types are defined in `StraightExportTypes.h` before use.
