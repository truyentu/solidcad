# Straight Notched Tube Export - Design Spec

> Date: 2026-05-01  
> Project: TubeCAD  
> Feature type: New export feature, independent from current bent tube exports

## 1. Goal

Add a new feature that exports a tube as a **straight 3D tube with real notch/coping geometry**, while preserving the notch positions from the original bent tube.

The normal project workflow remains unchanged:

1. User draws a bent tube in TubeCAD.
2. TubeCAD builds the bent tube solid.
3. TubeCAD trims/copes the tube at intersections.
4. New feature exports a separate straight version of that tube.

The output straight tube must:

- Have the same developed length as the bent tube.
- Preserve outer diameter and wall thickness.
- Preserve notch/coping locations using material coordinates along the tube.
- Mark bend-origin regions with visual reference annotations.
- Support both selected-tube export and batch export.

## 2. Non-Goals

This feature must not change the behavior of existing exports.

Out of scope for this feature:

- Changing `RollCageProject::exportSTEP()`, `exportSTL()`, or existing LRA export behavior.
- Replacing the current bent/notched tube output.
- Generating 2D unwrapped DXF cutting profiles.
- Simulating post-bend material deformation, thinning, springback, or K-factor compensation.
- Driving a real laser machine directly.

The feature creates a manufacturing/reference geometry output, not a full bend simulation.

Production-grade bend compensation is a future extension. The MVP preserves geometric material coordinates and reports any bend-region risk instead of silently applying unverified stretch/springback corrections.

## 3. User Workflows

### 3.1 Export Selected Tube

User selects one tube and runs:

```text
Tube > Export Selected as Straight Notched Tube...
```

The app opens a save dialog and exports:

- `TubeName_straight.step` if STEP is selected.
- `TubeName_straight.stl` if STL is selected.
- `TubeName_straight_report.json` always.

### 3.2 Batch Export All Tubes

User runs:

```text
Tube > Export All as Straight Notched Tubes...
```

The app asks for an output folder and writes:

```text
output/
  Tube_001_straight.step
  Tube_001_straight.stl
  Tube_001_straight_report.json
  Tube_002_straight.step
  Tube_002_straight.stl
  Tube_002_straight_report.json
  _straight_export_summary.json
```

Batch export continues on non-fatal tube failures and records failures in the summary.

## 4. Output Requirements

### 4.1 STEP Output

STEP output should contain:

- Straight tube solid with notch/coping cutouts.
- Bend-origin zones marked with a distinct color, e.g. orange.
- Bend boundary marker rings at each bend start/end.
- Optional named objects/layers if supported by the selected STEP writer.

The preferred implementation is colored STEP using OCCT XCAF.

### 4.2 STL Output

STL output should contain:

- Straight tube mesh with actual notch/coping geometry.

STL does not reliably preserve colors or CAD annotations. Therefore marker/color information is recorded in the JSON report. If visual STL markers are needed later, they should be added as a separate optional geometry-marker mode, not enabled by default.

### 4.3 JSON Report

Every export writes a report containing:

- Tube ID and tube name.
- Outer diameter and wall thickness.
- Developed length.
- Bend zones in developed coordinates.
- Notch ranges in developed coordinates.
- Warnings when any notch overlaps a bend zone.
- Marker positions.
- Cut normalization mode used for each notch.
- Compensation mode, e.g. `geometricOnly`.
- Export status and error messages.

Example:

```json
{
  "tubeId": 12,
  "tubeName": "A-Pillar Left",
  "outerDiameterMm": 38.1,
  "wallThicknessMm": 2.0,
  "developedLengthMm": 1842.6,
  "bendZones": [
    {
      "id": "B1",
      "sStartMm": 420.0,
      "sEndMm": 565.7,
      "bendAngleDeg": 72.0,
      "radiusMm": 120.0
    }
  ],
  "notches": [
    {
      "id": "N2",
      "sMinMm": 510.2,
      "sMaxMm": 548.9,
      "overlapsBend": true,
      "overlapBendIds": ["B1"]
    }
  ],
  "warnings": [
    "Notch N2 overlaps bend zone B1. Straight export preserved material coordinates and marked the bend-origin region."
  ],
  "cutNormalizationMode": "normalToTubeSurface",
  "bendCompensationMode": "geometricOnly"
}
```

## 5. Research-Aligned Manufacturing Model

Research found similar commercial workflows in TubeWorks for SOLIDWORKS and BLM ArTube/All-In-One. These tools convert bent tube designs into linear tube laser outputs, mark bend locations, normalize cut features, and in production systems compensate positions using stretch, elongation, and springback data.

TubeCAD should follow the same high-level model, but split it into safe implementation levels:

- **MVP:** geometric unbend using material coordinates, bend-zone marking, warning reports, and normal-to-surface cut reconstruction.
- **Future:** calibrated bend compensation using material, tooling, bender, and measured elongation/springback data.

The design must never imply that a notch in a bend zone is production-compensated unless a compensation profile was explicitly applied and reported.

## 6. Core Concept

The feature maps notch/coping geometry through **tube material coordinates**:

```text
s     = developed distance along tube centerline
theta = angle around tube circumference
r     = radial distance from centerline
```

For a bent tube point `P`:

```text
C(s) = closest/material-corresponding point on bent centerline
T(s) = tangent
N(s), B(s) = stable cross-section frame
v = P - C(s)
theta = atan2(dot(v, B), dot(v, N))
r = length(v)
```

For the straight tube:

```text
C'(s) = (s, 0, 0)
T' = (1, 0, 0)
N' = (0, 1, 0)
B' = (0, 0, 1)
P' = C'(s) + r * cos(theta) * N' + r * sin(theta) * B'
```

This preserves each notch point's position along the developed tube and its angular clocking around the tube.

## 7. Geometry Pipeline

### 7.1 Input Data

For each tube:

- Centerline segments from the current tube model.
- Segment types: line and arc.
- Bend radius and bend angle per arc segment.
- Outer diameter and wall thickness.
- Built bent tube solid.
- Trimmed/notched shape if available.
- Tube intersection/coping curves if available or recomputable.

### 7.2 Developed Centerline

Build a `DevelopedCenterline` representation:

```text
Segment 0: line, s=[0, 250]
Segment 1: arc,  s=[250, 370], bendZone=true
Segment 2: line, s=[370, 880]
```

For each segment, provide:

- `sStart`, `sEnd`
- `length`
- `type`
- `evaluate(s)`
- `frameAt(s)`
- `isBendZone`
- `bendMetadata` if arc

The frame must use a stable transport method, not arbitrary Frenet flips. For line segments, keep previous frame. For arc segments, rotate the frame consistently around the bend axis.

### 7.3 Bend Zone Detection

Any arc segment in the centerline becomes a bend zone:

```text
Bend zone = [arc.sStart, arc.sEnd]
```

The straight output marks this interval. For each bend zone:

- Color the corresponding straight tube band in STEP.
- Add visual marker rings at `sStart` and `sEnd`.
- Record the interval in the report.

### 7.4 Notch/Coping Extraction

Preferred source:

- Recompute or store intersection/coping curves from tube-to-tube relationships using `TubeIntersection`.

Fallback source:

- Extract boundary loops from the trimmed shape.
- Ignore regular circular tube end edges.
- Keep non-planar/non-circular cut loops as notch candidates.

Each notch candidate is sampled into a dense polyline:

```text
NotchLoop {
  id
  sourceTubeId
  relatedTubeId
  sampledBentPoints[]
}
```

Sampling density should be based on chord tolerance, e.g. max chord error `0.25 mm` for export-quality geometry.

### 7.5 Map Notches to Material Coordinates

For each sampled notch point:

1. Find corresponding `s` on the developed centerline.
2. Evaluate centerline frame at `s`.
3. Compute `theta` and `r`.
4. Store `MaterialPoint { s, theta, r }`.

If a notch's `s` range overlaps a bend zone, record a warning but continue export.

### 7.6 Build Straight Tube

Create straight tube geometry:

- Axis along +X.
- Length = developed centerline length.
- Outer radius = `OD / 2`.
- Inner radius = `OD / 2 - wallThickness`.
- Hollow tube solid with open ends unless the current project expects caps.

The straight tube should be split or tagged by zones:

- Normal zones.
- Bend-origin zones.

Splitting is useful for STEP coloring and annotation without changing the existing export behavior.

### 7.7 Cut Normalization

Tube laser workflows commonly expect cut geometry to be normal/perpendicular to the tube surface unless the machine supports tilted-head cutting. A copied Boolean face from the bent tube may preserve visual shape but can create a slanted or non-normal cut that is not appropriate for a standard tube laser.

The exporter should therefore treat notch/coping loops as cutting intent, not as faces to copy directly.

MVP cut normalization mode:

```text
normalToTubeSurface
```

For each mapped notch loop:

1. Map the notch boundary loop to straight tube material coordinates.
2. Reconstruct the loop on the straight tube outer surface.
3. Create cut geometry that passes through the wall along radial/normal directions of the straight cylinder.
4. Remove tube material with an OCCT cut/split operation.
5. Record the normalization mode in the report.

The default output should be suitable for standard tube laser interpretation:

- Through-wall cut.
- Boundary on the straight tube surface.
- Cut direction normal to the local cylindrical surface.
- No hidden dependency on the original bent Boolean face orientation.

Optional future modes:

- `preserveOriginalFaceAngle`: preserve the original 3D cut face angle where physically meaningful.
- `machineTiltAware`: output cut geometry for machines that support tilted-head or 6-axis cutting.

### 7.8 Rebuild Notches on Straight Tube

For each `MaterialPoint`, create a straight 3D point with:

```text
P' = (s, r*cos(theta), r*sin(theta))
```

Then rebuild the notch cutout on the straight tube.

Recommended MVP method:

1. Convert each notch loop to outer and inner loop points when wall thickness is present.
2. Build a cutting surface/knife from the mapped loop using the selected cut normalization mode.
3. Use OCCT Boolean split/cut to remove material from the straight tube.
4. Validate the resulting shape after each notch or after all notches.

Alternative robust method for later:

- Construct a custom B-Rep directly from cylindrical surface patches and notch boundary loops. This can create cleaner topology but requires more implementation.

### 7.9 Bend Annotations

Markers are **reference annotations**, not manufacturing cuts.

For STEP:

- Add colored circular rings/wires or very thin colored bands at bend `sStart` and `sEnd`.
- Color bend-origin surface zones orange.
- Keep tube solid geometry unchanged by annotations.

For STL:

- Do not rely on color/annotation.
- Record markers in JSON.

If an annotation cannot be represented in STEP due to writer limitations, export still succeeds but report includes:

```text
Annotation export degraded: marker rings recorded in JSON only.
```

## 8. Future Bend Compensation

Research shows production systems can compensate tube laser cut positions using elongation, springback, and bend-machine feedback. TubeCAD should not guess these values in the MVP.

Future compensation should be implemented as an explicit opt-in layer after geometric mapping:

```text
material coordinates
  -> compensation model
  -> compensated straight coordinates
  -> straight tube rebuild
```

Possible compensation inputs:

- Material ID and wall thickness.
- Outer diameter.
- Bend radius.
- Bend angle.
- Bend direction.
- Machine/tooling profile.
- Measured elongation per bend.
- Springback/overbend data.
- Neutral-axis/K-factor table.

Suggested API concept:

```cpp
struct BendCompensationProfile {
    QString id;
    QString materialId;
    double outerDiameterMm = 0.0;
    double wallThicknessMm = 0.0;
    double bendRadiusMm = 0.0;
    double kFactor = 0.5;
    double elongationScale = 1.0;
    double springbackDeg = 0.0;
};

class BendCompensator {
public:
    MaterialPoint compensate(const MaterialPoint& mp,
                             const DevelopedCenterline& centerline,
                             const BendCompensationProfile& profile) const;
};
```

Future behavior:

- Default compensation mode remains `geometricOnly`.
- Any non-default compensation must be shown in the export dialog.
- The JSON report must identify the compensation profile and adjusted positions.
- If a notch overlaps a bend zone and no compensation profile is active, warning severity is high.
- If a compensation profile is active, the report must still indicate that the output depends on calibration data.

## 9. Architecture

Add new module/classes under the existing legacy tube path first, because the active workflow uses `src/core/occt` and `RollCageProject`.

Suggested files:

```text
src/core/export/StraightNotchedTubeExporter.h
src/core/export/StraightNotchedTubeExporter.cpp
src/core/export/TubeMaterialMapper.h
src/core/export/TubeMaterialMapper.cpp
src/core/export/DevelopedCenterline.h
src/core/export/DevelopedCenterline.cpp
src/core/export/NotchLoopExtractor.h
src/core/export/NotchLoopExtractor.cpp
src/core/export/CutNormalizer.h
src/core/export/CutNormalizer.cpp
src/core/export/StraightTubeStepWriter.h
src/core/export/StraightTubeStepWriter.cpp
```

### 9.1 `DevelopedCenterline`

Responsibilities:

- Represent line/arc tube segments in developed coordinates.
- Evaluate centerline point and frame at `s`.
- Provide bend zones.
- Provide total developed length.

Key API:

```cpp
class DevelopedCenterline {
public:
    bool buildFromTube(const TubeMember& tube);
    double totalLength() const;
    gp_Pnt pointAt(double s) const;
    TubeFrame frameAt(double s) const;
    std::vector<BendZone> bendZones() const;
    std::optional<double> projectPointToS(const gp_Pnt& point) const;
};
```

### 9.2 `TubeMaterialMapper`

Responsibilities:

- Convert bent tube points to `(s, theta, r)`.
- Convert material points to straight tube points.
- Detect bend-zone overlaps.

Key API:

```cpp
struct MaterialPoint {
    double s = 0.0;
    double theta = 0.0;
    double radius = 0.0;
};

class TubeMaterialMapper {
public:
    explicit TubeMaterialMapper(const DevelopedCenterline& centerline);
    std::optional<MaterialPoint> bentPointToMaterial(const gp_Pnt& p) const;
    gp_Pnt materialToStraightPoint(const MaterialPoint& mp) const;
};
```

### 9.3 `NotchLoopExtractor`

Responsibilities:

- Get notch/coping loops for a tube.
- Prefer explicit intersection/coping data.
- Fall back to trimmed-shape loop extraction.
- Sample loops with controlled tolerance.

Key API:

```cpp
struct NotchLoop {
    QString id;
    int tubeId = -1;
    int relatedTubeId = -1;
    std::vector<gp_Pnt> bentPoints;
};

class NotchLoopExtractor {
public:
    std::vector<NotchLoop> extract(const RollCageProject& project,
                                   const TubeMember& tube) const;
};
```

### 9.4 `CutNormalizer`

Responsibilities:

- Convert mapped notch loops into tube-laser-friendly cut geometry.
- Default to radial/normal-to-cylinder through-wall cuts.
- Keep cut normalization independent from notch extraction and export writing.

Key API:

```cpp
enum class CutNormalizationMode {
    NormalToTubeSurface,
    PreserveOriginalFaceAngle
};

struct NormalizedCut {
    QString id;
    CutNormalizationMode mode = CutNormalizationMode::NormalToTubeSurface;
    TopoDS_Shape cuttingTool;
    QStringList warnings;
};

class CutNormalizer {
public:
    NormalizedCut buildCuttingTool(const NotchLoop& loop,
                                   const std::vector<MaterialPoint>& materialLoop,
                                   double outerRadius,
                                   double innerRadius,
                                   CutNormalizationMode mode) const;
};
```

### 9.5 `StraightNotchedTubeExporter`

Responsibilities:

- Orchestrate the full export.
- Support selected tube and batch modes.
- Write STEP/STL/report files.
- Keep existing export functions untouched.

Key API:

```cpp
struct StraightExportOptions {
    bool writeStep = true;
    bool writeStl = false;
    bool writeReport = true;
    bool includeStepAnnotations = true;
    CutNormalizationMode cutNormalizationMode = CutNormalizationMode::NormalToTubeSurface;
    double notchSampleToleranceMm = 0.25;
};

struct StraightExportResult {
    bool success = false;
    QStringList outputFiles;
    QStringList warnings;
    QString errorMessage;
};

class StraightNotchedTubeExporter {
public:
    StraightExportResult exportTube(const RollCageProject& project,
                                    int tubeId,
                                    const QString& outputBasePath,
                                    const StraightExportOptions& options);

    StraightExportResult exportAll(const RollCageProject& project,
                                   const QString& outputFolder,
                                   const StraightExportOptions& options);
};
```

## 10. UI Design

Add separate actions. Do not reuse existing export actions.

Suggested menu:

```text
Tube
  Export Selected as Straight Notched Tube...
  Export All as Straight Notched Tubes...
```

Dialog options:

- Output format:
  - STEP
  - STL
  - STEP + STL
- Include STEP annotations: default on.
- Cut normalization:
  - Normal to tube surface: default.
  - Preserve original face angle: advanced/future option.
- Bend compensation:
  - Geometric only: default MVP.
  - Calibrated compensation profile: future option.
- Always write JSON report: default on and locked for MVP.

Warnings shown after export:

```text
Export completed with warnings.

Tube A-03:
- Notch N2 overlaps bend zone B1.
- Bend-origin region was marked in STEP and recorded in report.
- Export used geometric-only bend compensation.
```

## 11. Error Handling

Fatal errors for a single tube:

- Tube not found.
- Tube has no valid centerline.
- Tube has invalid OD/wall thickness.
- Tube has not been built.
- Straight tube Boolean rebuild fails and cannot be fixed.

Non-fatal warnings:

- Notch overlaps bend zone.
- Notch overlaps bend zone with geometric-only compensation.
- STEP annotation degraded to report-only.
- Notch loop extraction fallback used.
- Cut normalization degraded or partially failed.
- Some marker rings could not be exported.

Batch behavior:

- Continue after individual tube failure.
- Write per-tube reports for attempted exports.
- Write `_straight_export_summary.json`.
- Return overall success only if all requested tubes exported.

## 12. Validation and Tests

### 12.1 Unit Tests

Add tests for:

- Developed length of line-only tube.
- Developed length of line-arc-line tube.
- Bend zone intervals for arc segments.
- `bentPointToMaterial()` and `materialToStraightPoint()` round-trip for line segments.
- Round-trip on arc segments with stable `theta`.
- Notch overlap detection against bend zones.
- Cut normalization creates radial/normal-to-cylinder cut tools.
- Report records `geometricOnly` compensation mode.

### 12.2 Geometry Tests

Create synthetic tube cases:

1. Straight tube with end cope.
2. Line-arc-line tube with notch on straight region.
3. Line-arc-line tube with notch overlapping bend region.
4. Multi-bend tube with multiple notches.

Expected checks:

- Exported straight tube length equals developed length within tolerance.
- OD and wall thickness remain within tolerance.
- Notch `s` ranges match source material coordinates.
- Normalized notch cuts are through-wall and normal to straight cylinder surface.
- STEP export succeeds.
- STL export succeeds when enabled.

### 12.3 Manual Verification

For each test model:

- Open exported STEP in CAD.
- Confirm tube is straight.
- Confirm notches are present.
- Confirm bend zones are colored/marked in STEP.
- Confirm report warnings match visual model.
- Confirm report lists cut normalization and compensation mode.
- For STL, confirm geometry loads and report contains marker data.

## 13. Safety and Manufacturing Notes

This feature exports geometry for review/manufacturing preparation. It must clearly warn when notch geometry comes from bend regions.

Reason:

- A real tube laser cutting before bending may need machine-specific compensation.
- Notch positions on bend regions may shift due to neutral axis, material stretch, and bend process.

MVP behavior:

- Preserve material-coordinate geometry.
- Normalize cuts to tube-surface normal by default.
- Mark bend-origin zones.
- Warn on notch-over-bend.
- Do not claim compensated manufacturing accuracy for bend-region notches.

## 14. Acceptance Criteria

The feature is complete when:

- Existing STEP/STL/LRA exports behave exactly as before.
- A selected bent/notched tube can be exported as a straight STEP.
- Batch export writes separate straight files for all tubes.
- Notches from straight regions are preserved on the straight output.
- Notches overlapping bend regions are exported and produce warnings.
- STEP output shows bend-origin zones and boundary markers when supported.
- STL output contains straight tube geometry with real notches.
- JSON report records bend zones, marker positions, notch ranges, and warnings.
- JSON report records cut normalization and bend compensation mode.
- Default cut reconstruction is normal to the straight tube surface.
- Bend-region notches are clearly marked as geometric-only unless a future compensation profile is applied.
- Automated tests cover mapper, bend zones, and export orchestration.

## 15. Implementation Phases

### Phase 1 - Data Mapping Core

- Implement `DevelopedCenterline`.
- Implement `TubeMaterialMapper`.
- Add unit tests for line/arc mapping.

### Phase 2 - Notch Extraction

- Implement `NotchLoopExtractor`.
- Prefer `TubeIntersection`/node data.
- Add fallback trimmed-shape extraction.

### Phase 3 - Straight Shape Builder

- Build straight hollow tube.
- Rebuild notch loops as normalized cuts.
- Validate/fix OCCT shapes.

### Phase 4 - Cut Normalization

- Implement `CutNormalizer`.
- Default to normal-to-tube-surface through-wall cuts.
- Record normalization mode and degradation warnings.

### Phase 5 - Export Writers and Reports

- Add STEP writer with annotation support.
- Add STL writer for straight geometry.
- Add JSON report writer.

### Phase 6 - UI Integration

- Add selected-tube export action.
- Add batch export action.
- Add warnings dialog.

### Phase 7 - Verification

- Add synthetic geometry tests.
- Add manual verification checklist models.
- Confirm existing exports are unchanged.

### Future Phase - Calibrated Bend Compensation

- Add `BendCompensationProfile`.
- Add `BendCompensator`.
- Add export dialog selection for compensation profile.
- Add report fields for adjusted positions and calibration source.
