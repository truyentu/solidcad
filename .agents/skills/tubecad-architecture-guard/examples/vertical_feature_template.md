# Vertical Feature Slice Template (Mayo / Dune3D / Fusion 360 Pattern)

Use this structure for every new CAD, Scan, or Tube feature so adding Feature #49 never requires touching `MainWindow.cpp`.

## 1. Layer 2 — Pure Kernel Feature (Zero VTK, Zero QtWidgets)

Path: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/<Name>Feature.h` (<= 220 lines)

```cpp
#pragma once

#include <string>
#include <vector>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

struct TwoClickNotchParams {
    std::string targetTubeId;
    std::string cutterTubeId;
    double weldClearanceMm = 0.0;
    enum class LaserWallMode { InnerDiameter, OuterDiameter } wallMode = LaserWallMode::InnerDiameter;
    bool flipSide = false;
};

struct FeatureDiagnostic {
    enum class Severity { Info, Warning, Error } severity = Severity::Info;
    std::string code;
    std::string message;
};

struct FeatureResult {
    bool ok = false;
    TopoDS_Shape shape;
    std::vector<FeatureDiagnostic> diagnostics;
};

class TwoClickNotchFeature {
public:
    static FeatureResult evaluate(
        const TwoClickNotchParams& params,
        const TopoDS_Shape& targetTube,
        const TopoDS_Shape& cutterTube);
};

} // namespace TubeCAD::Model
```

## 2. Layer 4 — Declarative Property Schema + Interactive Tool State Machine

Path: `libs/TubeCAD.App/tools/<name>/<Name>Tool.h`

```cpp
#pragma once

#include "TubeCAD/App/CommandContract.h"
#include "TubeCAD/Model/Features/TwoClickNotchFeature.h"

namespace TubeCAD::App {

class TwoClickNotchTool final : public IInteractiveTool {
public:
    CommandDescriptor descriptor() const override {
        return {
            "tube.two_click_notch",          // stable ID
            "2-Click Quick Notch",           // UI label
            WorkflowTab::TubeFrame,          // Tab 4
            "Notch & Joint",                 // Ribbon group
            ":/icons/fusion/tube_notch.svg", // Fusion HIG SVG
            "N"                              // shortcut
        };
    }

    PropertySchema propertySchema() const override;   // Auto-builds Floating Command Card
    void onActivate(ToolContext& ctx) override;      // Sets SelectionArbitrator filter + prompt
    void onEntityPicked(const PickHit& hit) override;// Step 1 -> Step 2 -> Live Preview
    void onPropertyChanged(const std::string& key, const PropertyValue& val) override;
    ValidationSummary validate() const override;     // Checks BRep validity & DFM warnings
    std::unique_ptr<QUndoCommand> commit() override; // Single atomic Undo/Redo transaction
    void onCancel() override;                        // Clears temporary preview actors
};

} // namespace TubeCAD::App
```

## 3. Command Registry Wiring (Zero Edits to `MainWindow.cpp`)

Path: `libs/TubeCAD.App/src/CommandRegistryInit.cpp`

```cpp
registry.registerTool([] { return std::make_unique<TwoClickNotchTool>(); });
```

## 4. Layer 2 — Headless Quantitative Geometry Test (Write BEFORE Implementation)

Path: `tests/Unit/test_two_click_notch.cpp`

- Construct analytic cylinders in OCCT (no GUI, no VTK, no external binary dependency).
- Assert `result.ok == true`, `BRepCheck_Analyzer(result.shape).IsValid() == true`, expected OD/ID clearance envelope within tolerance, and explicit failure diagnostic when tubes do not intersect.
