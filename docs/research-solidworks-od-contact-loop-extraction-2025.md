# Research: SolidWorks OD Contact Loop Extraction For Tube Notches

Date: 2026-05-03
Context: SolidWorks 2025 C# add-in exporting `tube_metadata.json` for TubeCAD straight tube conversion.

## Current failure evidence

Latest run: `debug_output/solidworks_addin/20260503_171200`.

- `worker_result.json`: `success=true`, but `camSafeStep=false`, `camSafeFaceCount=0`, `camSafeCylindricalSurfaceCount=0`.
- `straight.step`: 12.25 MB, indicating faceted fallback instead of analytic cylindrical STEP.
- Worker warnings:
  - `Could not map notch AutoNotch_1_body_od_loop_1 point to tube material coordinates.`
  - `Could not map notch AutoNotch_4_body_od_loop_1 point to tube material coordinates.`
  - `CAM-safe builder currently supports one open slot per tube end.`
  - `Failed to build CAM-safe outer boundary wire.`
- Payload diagnostics show `ReleaseSlotFix3` did load, but it still selected large body OD loops:
  - `AutoNotch_1_body_od_loop_1`: 100 points, bounds `x=-85.35..21.85`, `fitRatio=0.90`, `maxErr=8.63 mm`.
  - `AutoNotch_4_body_od_loop_1`: same large loop and same mapping failures.
- Same final-body OD loop was assigned to multiple features (`AutoNotch_1`, `AutoNotch_3`, `AutoNotch_4`), so per-feature nearest bounding-box matching is not sufficient.

## Source findings

### 1. `IFeature.GetFaces()` is not the UI-highlighted face set

Official SOLIDWORKS API docs state that a face is the result of evaluating a feature and can be owned by several features. `IFeature.GetFaces()` returns all faces owned by a feature, unlike the UI selection highlight which filters multiple-feature faces. The docs recommend `IFace2.GetFeature()` for filtering multiple-feature faces, but that only returns the oldest owning feature. This matches our observed problem: cut features may expose cutter/generated faces rather than the modified tube OD face.

Source: https://help.solidworks.com/2025/English/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.IFeature~GetFaces.html

### 2. `IFeature.GetAffectedFaces()` exists for faces modified by a feature

Official docs list `IFeature.GetAffectedFaces()` / `GetAffectedFaceCount()` as the API intended to get faces modified by a feature. Examples show it returning faces affected by a selected feature. This should be tried before global body scanning, because the desired OD cylinder is a modified existing face for many cut features.

Sources:
- https://help.solidworks.com/2021/english/api/sldworksapi/solidworks.interop.sldworks~solidworks.interop.sldworks.ifeature~getaffectedfaces.html
- https://help.solidworks.com/2024/english/api/sldworksapi/Get_Faces_Affected_by_Feature_Example_CSharp.htm

### 3. `ILoop2.IsOuter()` is unreliable by itself on cylindrical faces

Official `ILoop2.IsOuter()` docs explicitly warn that some situations have no clear outer loop; a cylindrical face of an extruded circle can have two loops that could be considered outer. This explains why final-body OD scan can misclassify open-boundary loops as inner loops.

Sources:
- https://help.solidworks.com/2020/english/api/sldworksapi/SolidWorks.Interop.sldworks~SolidWorks.Interop.sldworks.ILoop2~IsOuter.html
- https://help.solidworks.com/2024/English/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.ILoop2~GetEdges.html

### 4. Loop edge order is available, but edge sense must be considered

`ILoop2.GetEdges()` returns loop edges in CW/CCW loop order, but an edge is shared by multiple loops and its direction might be opposite to the loop direction; docs point to `IEdge.EdgeInFaceSense`/`IEdgeInFaceSense2`. Current sampling via edge curve parameters may not preserve loop sense on all edges.

Source: https://help.solidworks.com/2024/English/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.ILoop2~GetEdges.html

### 5. Tracking IDs are useful across modeling operations, but only if assigned before modification

Official docs say tracking IDs can be assigned to faces, edges, loops, vertices, and bodies and can propagate across modeling operations such as split/merge/copy/delete. Their lifetime is until rebuild unless managed via macro feature; they are not a direct solution for already-existing user features unless we roll back/suppress and tag pre-feature entities before replaying.

Sources:
- https://help.solidworks.com/2022/english/api/sldworksapiprogguide/Overview/Tracking_IDs.htm
- https://help.solidworks.com/2025/english/api/sldworksapi/SolidWorks.Interop.sldworks~SolidWorks.Interop.sldworks.IModelDocExtension~FindTrackedObjects.html

### 6. Suppression/rollback are available but destructive unless carefully restored

`IFeature.SetSuppression2()` can suppress/unsuppress features for the specified configuration. Official docs note it requires config options and cannot run while a PropertyManager page is open. Rollback APIs/examples exist, but `IModelDoc2.EditRollback` is obsolete in favor of FeatureManager rollback. This makes before/after topology comparison possible but higher risk for production because it changes document state and must be restored reliably.

Sources:
- https://help.solidworks.com/2026/English/api/sldworksapi/SolidWorks.Interop.sldworks~SolidWorks.Interop.sldworks.IFeature~SetSuppression2.html
- https://help.solidworks.com/2021/English/api/sldworksapi/Roll_Back_Model_Example_CSharp.htm

## Recommended method

### Primary extraction order

1. Feature-local created faces: keep current `IFeature.GetFaces()` path for simple cases where cut faces expose OD-adjacent edges.
2. Affected OD faces: add `IFeature.GetAffectedFaces()` path and filter faces whose surface is the tube OD cylinder. Harvest loops on those affected OD faces only.
3. Final-body OD scan: keep only as last fallback, and only for compact closed side-hole candidates.

### Critical guardrails

- Do not use final-body OD inner loops for features that are likely end-copes, through-slots, or open-boundary slots. Those are not closed inner holes on the OD face and should remain legacy/open-slot boundary loops for the worker.
- Do not rely on `ILoop2.IsOuter()` alone on cylindrical faces.
- Make body-loop assignment global and one-to-one: one final-body OD loop can be assigned to at most one feature. Use score matrix and reject ambiguous matches.
- Reject body OD loop candidates if:
  - loop bbox is much larger than the feature-generated boundary bbox,
  - loop has high centerline radius error,
  - loop unwrap touches tube start/end domain unless the feature is explicitly classified as an open/end cut,
  - same candidate is nearest to multiple features without a clear score gap.
- Worker should ignore/drop explicit OD loops with mapping failures instead of letting them force faceted fallback for the whole export.

### Implementation implication for TubeCAD

The most robust fix is not to make the add-in guess harder. Export richer diagnostics/candidates, but let TubeCAD's material-coordinate mapper classify/reject them. A bad `odBoundaryLoops` should be downgraded to legacy `boundaryLoops` or skipped, not poison CAM-safe construction.

## 2026-05-03 Slot-cut notch exact-method research update

Latest run: `debug_output/solidworks_addin/20260503_175034`.

### Evidence from log

- `worker_result.json`: `success=true`, `camSafeStep=false`, `camSafeFaceCount=0`, `camSafeCylindricalSurfaceCount=0`.
- `straight.step` is `1,913,885 bytes`; not the previous 21 MB faceted explosion, but still not CAM-safe analytic STEP.
- Add-in did not obtain real affected OD loops: every notch has `affectedOdInnerLoopCount=0` and OD loops are still `bodyOdFaceInnerLoop`.
- Worker now reports 6 loops: duplicate over-processing is improved, but two bad body OD loops are still dropped and legacy loop for `AutoNotch_4` is used.
- `AutoNotch_4_loop_4__legacy` produces a visible slot, but it is not the true OD contact curve of the slot cut, so the displayed shape is wrong.

### Research conclusion

The robust method for slot/sketch cut notches is not to search final-body loops. For a SolidWorks cut-extrude, the true laser path is the intersection between:

1. The tube outer cylindrical surface.
2. The cutter volume generated by extruding the selected sketch contour along the cut direction.

This means the payload should export **cutter intent**, not guessed OD loops:

- selected contour/profile segments from `IExtrudeFeatureData2.IGetContours()` or sketch contour segments,
- sketch-to-model transform from `ISketch.ModelToSketchTransform` inverse / math point transform,
- extrude direction/end condition/depth from `IExtrudeFeatureData2`,
- optional body scope from feature data.

Then TubeCAD/OCCT should reconstruct the cutter prism and section it with the analytic tube OD cylinder:

- build contour wire/face from profile segments in model coordinates,
- sweep it along the cut direction with `BRepPrimAPI_MakePrism`,
- intersect the prism with the tube OD cylindrical face using `BRepAlgoAPI_Section` or equivalent surface/shape section,
- map the resulting section edges to tube material coordinates,
- use that section as `odBoundaryLoops`/laser path.

### Why this is better

- Slot sketch arcs remain arcs; the contact curve on the cylinder is computed geometrically, not approximated from SolidWorks generated cut-face loops.
- It handles slot, polygon, spline, and arbitrary closed contours through the same cutter-volume method.
- It removes ambiguity from `Loop2.IsOuter` on cylinders and from final-body OD loops that can include end/open-boundary loops.
- It matches how the actual SolidWorks cut is defined: sketch contour + extrusion direction/end condition.

### Source basis

- SolidWorks `IExtrudeFeatureData2` exposes contour count/contours, depth, direction reference, end condition, and feature scope bodies.
- `AccessSelections` is the required workflow to access selections defining a feature, and it must be released with `ReleaseSelectionAccess` if not modifying.
- `ISketchContour.GetSketchSegments()` gets contour segments; C# should use `GetSketchSegments()` rather than `IGetSketchSegments()`.
- 2D sketch coordinates need sketch/model transforms (`ISketch.ModelToSketchTransform` and `IMathPoint.MultiplyTransform`) before use in model space.
- OCCT `BRepPrimAPI_MakePrism` builds linear swept volumes; `BRepAlgoAPI_Section` computes section edges between shapes.

### Implementation recommendation

Next plan should be:

1. Extend payload schema with `notches[].cutterContours[]` / `cutExtrude` block.
2. Add-in reads selected cut-extrude contour and extrusion metadata via `IExtrudeFeatureData2`.
3. Worker reconstructs cutter prism and computes OD section against tube surface.
4. Use computed OD section as primary laser path; keep body/legacy loops only diagnostic/fallback.
5. Add diagnostics comparing computed section bbox/point count against SolidWorks body/legacy loops.

## 2026-05-03 Implementation note: ordered cutter-boundary OD projection

During implementation, raw OCCT section edges from the cutter prism were geometrically valid but not ordered for CAM-safe pcurve hole construction. The unordered section-edge collection created self-intersecting side-hole wires after smoothing, so the worker now uses an equivalent ordered method for the MVP:

1. Build an ordered cutter contour chain from `line`, `arc`, `splinePolyline`, or sampled `circle` segments.
2. Sample the ordered cutter boundary.
3. For each boundary sample, cast along the SolidWorks cut direction and solve the analytic intersection with the straight tube OD cylinder `y^2 + z^2 = R^2`.
4. Keep intersections within the cut depth (or use a `4R` fallback for non-blind end conditions), map to `{s=x, theta=atan2(z,y), radius}`.
5. Reverse the resulting loop orientation so `OuterSurfaceCamSafeCylinderBuilder` receives a valid inner-hole pcurve orientation.

This still implements the intended cutter-volume/OD-surface intersection, but preserves the contour order from SolidWorks, which is critical for LaserCAM-safe trimmed cylindrical surfaces.
