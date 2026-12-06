# Phase E: Hybrid CAD Completion Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Hoàn thiện các tính năng còn thiếu của Hybrid CAD: ChamferFeature, CutRevolveFeature, và Integration UI.

**Architecture:** Thêm 2 features còn thiếu theo pattern đã có, sau đó kết nối UI components với backend.

**Tech Stack:** OpenCASCADE 7.9, Qt 6.8, VTK 9.3

---

## Task 1: ChamferFeature

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/ChamferFeature.h`
- Create: `libs/TubeCAD.Model/src/Features/ChamferFeature.cpp`
- Modify: `libs/TubeCAD.Model/CMakeLists.txt`

**Step 1: Create ChamferFeature.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ChamferFeature.h
#pragma once

#include "IFeature.h"
#include <QString>
#include <vector>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Edge.hxx>

namespace TubeCAD::Model {

class ChamferFeature : public IFeature {
public:
    ChamferFeature(int id);
    ~ChamferFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return "ChamferFeature"; }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override;
    QString errorMessage() const override { return m_errorMessage; }

    // === IFeature ===
    const TopoDS_Shape& shape() const override { return m_shape; }
    bool hasShape() const override { return !m_shape.IsNull(); }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }

    // === Chamfer Parameters ===
    void setBaseFeature(IFeature* feature);
    IFeature* baseFeature() const { return m_baseFeature; }

    void setDistance(double distance);
    double distance() const { return m_distance; }

    void setDistance2(double distance);  // For asymmetric chamfer
    double distance2() const { return m_distance2; }

    void addEdge(const TopoDS_Edge& edge);
    void setChamferAllEdges(bool all);
    bool isChamferAllEdges() const { return m_chamferAllEdges; }
    void clearEdges();

private:
    int m_id;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_baseFeature = nullptr;
    double m_distance = 2.0;
    double m_distance2 = 2.0;  // Same as distance for symmetric
    std::vector<TopoDS_Edge> m_edges;
    bool m_chamferAllEdges = false;

    TopoDS_Shape m_shape;
};

} // namespace TubeCAD::Model
```

**Step 2: Create ChamferFeature.cpp**

```cpp
// libs/TubeCAD.Model/src/Features/ChamferFeature.cpp
#include <TubeCAD/Model/Features/ChamferFeature.h>

#include <BRepFilletAPI_MakeChamfer.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

namespace TubeCAD::Model {

ChamferFeature::ChamferFeature(int id)
    : m_id(id)
    , m_name(QString("Chamfer%1").arg(id))
{
}

ChamferFeature::~ChamferFeature() = default;

std::vector<int> ChamferFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_baseFeature) {
        deps.push_back(m_baseFeature->id());
    }
    return deps;
}

bool ChamferFeature::recompute()
{
    m_errorMessage.clear();
    m_shape = TopoDS_Shape();

    if (!m_baseFeature) {
        m_errorMessage = "No base feature assigned";
        m_isDirty = false;
        return false;
    }

    if (!m_baseFeature->hasShape()) {
        m_errorMessage = "Base feature has no shape";
        m_isDirty = false;
        return false;
    }

    if (m_distance <= 0.0) {
        m_errorMessage = "Invalid chamfer distance";
        m_isDirty = false;
        return false;
    }

    try {
        BRepFilletAPI_MakeChamfer chamfer(m_baseFeature->shape());

        if (m_chamferAllEdges) {
            TopExp_Explorer explorer(m_baseFeature->shape(), TopAbs_EDGE);
            for (; explorer.More(); explorer.Next()) {
                TopoDS_Edge edge = TopoDS::Edge(explorer.Current());
                chamfer.Add(m_distance, m_distance2, edge);
            }
        } else {
            if (m_edges.empty()) {
                m_errorMessage = "No edges selected for chamfer";
                m_isDirty = false;
                return false;
            }

            for (const auto& edge : m_edges) {
                chamfer.Add(m_distance, m_distance2, edge);
            }
        }

        chamfer.Build();

        if (!chamfer.IsDone()) {
            m_errorMessage = "Failed to create chamfer";
            m_isDirty = false;
            return false;
        }

        m_shape = chamfer.Shape();

    } catch (const Standard_Failure& e) {
        m_errorMessage = QString("OCCT error: %1").arg(e.GetMessageString());
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

bool ChamferFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void ChamferFeature::setBaseFeature(IFeature* feature)
{
    if (m_baseFeature != feature) {
        m_baseFeature = feature;
        m_isDirty = true;
    }
}

void ChamferFeature::setDistance(double distance)
{
    if (m_distance != distance) {
        m_distance = distance;
        m_isDirty = true;
    }
}

void ChamferFeature::setDistance2(double distance)
{
    if (m_distance2 != distance) {
        m_distance2 = distance;
        m_isDirty = true;
    }
}

void ChamferFeature::addEdge(const TopoDS_Edge& edge)
{
    m_edges.push_back(edge);
    m_isDirty = true;
}

void ChamferFeature::setChamferAllEdges(bool all)
{
    if (m_chamferAllEdges != all) {
        m_chamferAllEdges = all;
        m_isDirty = true;
    }
}

void ChamferFeature::clearEdges()
{
    m_edges.clear();
    m_isDirty = true;
}

} // namespace TubeCAD::Model
```

**Step 3: Update CMakeLists.txt**

Add to MODEL_SOURCES:
```
src/Features/ChamferFeature.cpp
```

Add to MODEL_HEADERS:
```
include/TubeCAD/Model/Features/ChamferFeature.h
```

**Step 4: Build and verify**

Run: `cmake --build build --config Release --target TubeCAD.Model`
Expected: Build succeeds

**Step 5: Commit**

```bash
git add libs/TubeCAD.Model/include/TubeCAD/Model/Features/ChamferFeature.h
git add libs/TubeCAD.Model/src/Features/ChamferFeature.cpp
git add libs/TubeCAD.Model/CMakeLists.txt
git commit -m "feat: add ChamferFeature using BRepFilletAPI_MakeChamfer"
```

---

## Task 2: CutRevolveFeature

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/CutRevolveFeature.h`
- Create: `libs/TubeCAD.Model/src/Features/CutRevolveFeature.cpp`
- Modify: `libs/TubeCAD.Model/CMakeLists.txt`

**Step 1: Create CutRevolveFeature.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Features/CutRevolveFeature.h
#pragma once

#include "SketchBasedFeature.h"
#include <gp_Ax1.hxx>

namespace TubeCAD::Model {

class CutRevolveFeature : public SketchBasedFeature {
public:
    CutRevolveFeature(int id);
    ~CutRevolveFeature() override;

    // === IParametricObject ===
    QString typeName() const override { return "CutRevolveFeature"; }
    std::vector<int> dependencies() const override;
    bool recompute() override;

    // === Cut Revolve Parameters ===
    void setTargetBody(IFeature* body);
    IFeature* targetBody() const { return m_targetBody; }

    void setAngle(double angleDegrees);
    double angle() const { return m_angle; }

    void setAxis(double px, double py, double pz,
                 double dx, double dy, double dz);
    void useSketchXAxis();
    void useSketchYAxis();
    gp_Ax1 axis() const { return m_axis; }

private:
    IFeature* m_targetBody = nullptr;
    double m_angle = 360.0;
    gp_Ax1 m_axis;
    bool m_useSketchXAxis = true;
    bool m_useSketchYAxis = false;
};

} // namespace TubeCAD::Model
```

**Step 2: Create CutRevolveFeature.cpp**

```cpp
// libs/TubeCAD.Model/src/Features/CutRevolveFeature.cpp
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Geometry/Math/Plane.h>

#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Model {

CutRevolveFeature::CutRevolveFeature(int id)
    : SketchBasedFeature(id)
    , m_axis(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0))
{
    m_name = QString("CutRevolve%1").arg(id);
}

CutRevolveFeature::~CutRevolveFeature() = default;

std::vector<int> CutRevolveFeature::dependencies() const
{
    auto deps = SketchBasedFeature::dependencies();
    if (m_targetBody) {
        deps.push_back(m_targetBody->id());
    }
    return deps;
}

bool CutRevolveFeature::recompute()
{
    clearError();
    m_shape = TopoDS_Shape();

    if (!m_sketch) {
        setError("No sketch assigned");
        m_isDirty = false;
        return false;
    }

    if (!m_targetBody) {
        setError("No target body assigned");
        m_isDirty = false;
        return false;
    }

    if (!m_targetBody->hasShape()) {
        setError("Target body has no shape");
        m_isDirty = false;
        return false;
    }

    if (m_sketch->isDirty()) {
        if (!m_sketch->recompute()) {
            setError("Sketch recompute failed: " + m_sketch->errorMessage());
            m_isDirty = false;
            return false;
        }
    }

    if (!m_sketch->isClosed()) {
        setError("Sketch profile is not closed");
        m_isDirty = false;
        return false;
    }

    TopoDS_Face face = TopoDS::Face(m_sketch->toFace());
    if (face.IsNull()) {
        setError("Failed to create face from sketch");
        m_isDirty = false;
        return false;
    }

    // Update axis based on sketch if using sketch axes
    if (m_useSketchXAxis || m_useSketchYAxis) {
        const auto& plane = m_sketch->plane();
        gp_Pnt origin(plane.origin().x(), plane.origin().y(), plane.origin().z());

        if (m_useSketchXAxis) {
            gp_Dir xDir(1, 0, 0);
            m_axis = gp_Ax1(origin, xDir);
        } else {
            gp_Dir yDir(0, 1, 0);
            m_axis = gp_Ax1(origin, yDir);
        }
    }

    double angleRad = m_angle * M_PI / 180.0;

    try {
        // Create revolution tool shape
        BRepPrimAPI_MakeRevol revol(face, m_axis, angleRad);
        if (!revol.IsDone()) {
            setError("Failed to create revolution for cut");
            m_isDirty = false;
            return false;
        }

        TopoDS_Shape toolShape = revol.Shape();

        // Perform boolean cut
        BRepAlgoAPI_Cut cut(m_targetBody->shape(), toolShape);
        cut.Build();

        if (!cut.IsDone()) {
            setError("Boolean cut operation failed");
            m_isDirty = false;
            return false;
        }

        m_shape = cut.Shape();

    } catch (const Standard_Failure& e) {
        setError(QString("OCCT error: %1").arg(e.GetMessageString()));
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

void CutRevolveFeature::setTargetBody(IFeature* body)
{
    if (m_targetBody != body) {
        m_targetBody = body;
        m_isDirty = true;
    }
}

void CutRevolveFeature::setAngle(double angleDegrees)
{
    if (m_angle != angleDegrees) {
        m_angle = angleDegrees;
        m_isDirty = true;
    }
}

void CutRevolveFeature::setAxis(double px, double py, double pz,
                                 double dx, double dy, double dz)
{
    m_axis = gp_Ax1(gp_Pnt(px, py, pz), gp_Dir(dx, dy, dz));
    m_useSketchXAxis = false;
    m_useSketchYAxis = false;
    m_isDirty = true;
}

void CutRevolveFeature::useSketchXAxis()
{
    m_useSketchXAxis = true;
    m_useSketchYAxis = false;
    m_isDirty = true;
}

void CutRevolveFeature::useSketchYAxis()
{
    m_useSketchXAxis = false;
    m_useSketchYAxis = true;
    m_isDirty = true;
}

} // namespace TubeCAD::Model
```

**Step 3: Update CMakeLists.txt**

Add to MODEL_SOURCES:
```
src/Features/CutRevolveFeature.cpp
```

Add to MODEL_HEADERS:
```
include/TubeCAD/Model/Features/CutRevolveFeature.h
```

**Step 4: Build and verify**

Run: `cmake --build build --config Release --target TubeCAD.Model`
Expected: Build succeeds

**Step 5: Commit**

```bash
git add libs/TubeCAD.Model/include/TubeCAD/Model/Features/CutRevolveFeature.h
git add libs/TubeCAD.Model/src/Features/CutRevolveFeature.cpp
git add libs/TubeCAD.Model/CMakeLists.txt
git commit -m "feat: add CutRevolveFeature (Revolve + Boolean cut)"
```

---

## Task 3: Update FeaturePropertyPanel for new features

**Files:**
- Modify: `src/ui/FeaturePropertyPanel.h`
- Modify: `src/ui/FeaturePropertyPanel.cpp`

**Step 1: Add include for new features**

Add to FeaturePropertyPanel.cpp:
```cpp
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
```

**Step 2: Add setupChamferProperties method**

```cpp
void FeaturePropertyPanel::setupChamferProperties()
{
#ifdef TUBECAD_NEW_MODEL
    auto* chamfer = dynamic_cast<TubeCAD::Model::ChamferFeature*>(m_currentFeature);
    if (!chamfer) return;

    // Distance
    m_distanceSpin = new QDoubleSpinBox(this);
    m_distanceSpin->setRange(0.1, 1000.0);
    m_distanceSpin->setDecimals(2);
    m_distanceSpin->setSuffix(" mm");
    m_distanceSpin->setValue(chamfer->distance());
    m_formLayout->addRow(tr("Distance:"), m_distanceSpin);
    connect(m_distanceSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);

    // Distance2
    m_distance2Spin = new QDoubleSpinBox(this);
    m_distance2Spin->setRange(0.1, 1000.0);
    m_distance2Spin->setDecimals(2);
    m_distance2Spin->setSuffix(" mm");
    m_distance2Spin->setValue(chamfer->distance2());
    m_formLayout->addRow(tr("Distance 2:"), m_distance2Spin);
    connect(m_distance2Spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);

    // Chamfer All Edges
    m_chamferAllEdgesCheck = new QCheckBox(this);
    m_chamferAllEdgesCheck->setChecked(chamfer->isChamferAllEdges());
    m_formLayout->addRow(tr("All Edges:"), m_chamferAllEdgesCheck);
    connect(m_chamferAllEdgesCheck, &QCheckBox::toggled, this, &FeaturePropertyPanel::onValueChanged);
#endif
}
```

**Step 3: Add setupCutRevolveProperties method**

```cpp
void FeaturePropertyPanel::setupCutRevolveProperties()
{
#ifdef TUBECAD_NEW_MODEL
    auto* cutRevolve = dynamic_cast<TubeCAD::Model::CutRevolveFeature*>(m_currentFeature);
    if (!cutRevolve) return;

    // Angle
    m_angleSpin = new QDoubleSpinBox(this);
    m_angleSpin->setRange(1.0, 360.0);
    m_angleSpin->setDecimals(1);
    m_angleSpin->setSuffix(" deg");
    m_angleSpin->setValue(cutRevolve->angle());
    m_formLayout->addRow(tr("Angle:"), m_angleSpin);
    connect(m_angleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);
#endif
}
```

**Step 4: Update setFeature to handle new types**

Add cases in setFeature():
```cpp
} else if (typeName == "ChamferFeature") {
    setupChamferProperties();
} else if (typeName == "CutRevolveFeature") {
    setupCutRevolveProperties();
}
```

**Step 5: Add apply methods**

```cpp
void FeaturePropertyPanel::applyChamferChanges()
{
#ifdef TUBECAD_NEW_MODEL
    auto* chamfer = dynamic_cast<TubeCAD::Model::ChamferFeature*>(m_currentFeature);
    if (!chamfer) return;

    if (m_distanceSpin) {
        chamfer->setDistance(m_distanceSpin->value());
    }
    if (m_distance2Spin) {
        chamfer->setDistance2(m_distance2Spin->value());
    }
    if (m_chamferAllEdgesCheck) {
        chamfer->setChamferAllEdges(m_chamferAllEdgesCheck->isChecked());
    }
#endif
}

void FeaturePropertyPanel::applyCutRevolveChanges()
{
#ifdef TUBECAD_NEW_MODEL
    auto* cutRevolve = dynamic_cast<TubeCAD::Model::CutRevolveFeature*>(m_currentFeature);
    if (!cutRevolve) return;

    if (m_angleSpin) {
        cutRevolve->setAngle(m_angleSpin->value());
    }
#endif
}
```

**Step 6: Build and verify**

Run: `cmake --build build --config Release`
Expected: Build succeeds

**Step 7: Commit**

```bash
git add src/ui/FeaturePropertyPanel.h src/ui/FeaturePropertyPanel.cpp
git commit -m "feat: add property panel support for Chamfer and CutRevolve"
```

---

## Task 4: Build and Final Commit

**Step 1: Full build**

Run: `cmake --build build --config Release`
Expected: All targets build successfully

**Step 2: Final commit for Phase E**

```bash
git add -A
git commit -m "feat: complete Phase E - Hybrid CAD feature completion

Added missing features:
- ChamferFeature: edge chamfering with BRepFilletAPI_MakeChamfer
- CutRevolveFeature: revolve cut using BRepPrimAPI_MakeRevol + BRepAlgoAPI_Cut

Updated FeaturePropertyPanel to support new feature types.

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Summary

| Task | Description | Files |
|------|-------------|-------|
| 1 | ChamferFeature | ChamferFeature.h/.cpp, CMakeLists.txt |
| 2 | CutRevolveFeature | CutRevolveFeature.h/.cpp, CMakeLists.txt |
| 3 | FeaturePropertyPanel update | FeaturePropertyPanel.h/.cpp |
| 4 | Build and commit | - |
