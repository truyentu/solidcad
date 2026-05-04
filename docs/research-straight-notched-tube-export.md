# Research: Straight Notched Tube Export

> Date: 2026-05-01  
> Goal: verify whether similar commercial systems/methods exist for converting bent tube CAD with holes/notches/coping into straight laser-cut tube geometry/programs.

## Summary

The proposed TubeCAD feature is aligned with existing industrial workflows. Commercial tools do this under names such as **unbend tube for laser**, **bent tube analysis**, **curved tube to linear design**, **stretch compensation**, and **normal-to-surface/vertical cut preparation**.

The strongest verified references are:

- TubeWorks for SOLIDWORKS: explicitly supports unbending 3D tube parts for laser/plasma preparation, flattening/unbending with bend-location marking, cut/notch/hole normalization, stretch compensation, and bend-region compensation.
- BLM ArTube / All-In-One: imports curved tubes, creates a single linear design for Lasertube, corrects cutting geometry positions based on material elongation, and accounts for springback/elongation in an integrated laser+bending workflow.
- Laser tube manufacturing guides: straight, extruded tube solids with subtractive through-cut features are the expected input model for many tube laser workflows; cuts are typically interpreted as normal/perpendicular to tube surface.

## Verified Similar Products / Workflows

### TubeWorks SOLIDWORKS Add-in

Source:

- https://www.solidworks.com/es/partner-product/tubeworks
- https://files.solidworks.com/partners/pdfs/tubeworks_feature_list38.pdf

Relevant findings:

- SOLIDWORKS partner page says TubeWorks extracts manufacturing information from native/imported STEP, IGES, and Parasolid tube models and can automatically generate CNC bend data, drawings, and an **unbent configuration for tube laser**.
- The 2024 feature list says TubeWorks can **unbend 3D part tube** for file preparation on 2D/3D tube lasers and plasma machines.
- It applies stretch compensation and developed tube length calculations.
- It states that TubeWorks unbends tubes for laser cutting, applies stretch compensation to bend regions, and marks bend locations for alignment in post-bending operations.
- It also "normalizes cuts, notches, and holes" for laser cutting without a 6th axis/head tilt.

Implication for TubeCAD:

- Our separate feature is validated by a known SOLIDWORKS commercial add-in.
- We should include bend-region markers and warnings.
- We should add cut normalization as part of the straight tube reconstruction, especially for 3-axis tube laser workflows.
- Full stretch/springback compensation should be a later calibrated option, not assumed in MVP.

### BLM ArTube / All-In-One

Sources:

- https://www.blmgroup.com/software/artube
- https://www.blmgroup.com/en-us/all-in-one

Relevant findings:

- ArTube is CAD/CAM software for Lasertube and can import 3D files to generate part programs.
- ArTube includes joint management of cutting and bending.
- The All-In-One page says the tube bending machine calculates material elongation and sends it to the Lasertube, then the Lasertube corrects cutting geometry positions along the tube.
- It explicitly says ArTube can import curved tubes and create a single linear design for Lasertube, estimating bending deformation such as springback and elongation.
- It calculates elongations for the next bending step.

Implication for TubeCAD:

- The industrial method is not just rigid geometric unbend. Production-grade systems adjust cutting positions based on bending elongation and springback.
- For TubeCAD MVP, geometric material-coordinate mapping is acceptable if marked as uncompensated/reference when cut features overlap bend zones.
- Later phase should support calibration tables/material/tooling logs for bend-zone compensation.

### Laser Tube Cutting Design Rules

Sources:

- OSH Cut tube design rules: https://www.oshcut.com/design-guide/design-rules
- Xometry normal-to-surface cuts: https://www.xometry.com/resources/tube/normal-tube-cuts/
- Xometry normalized coped cuts: https://www.xometry.com/resources/tube/designing-coped-cuts-round-tube/

Relevant findings:

- OSH Cut recommends starting from an extruded tube solid and adding holes/cutouts subtractively. It also asks each tube part to be prepared separately.
- Xometry states that normal-to-surface cuts are the industry standard for laser tube cutting.
- Xometry explains that many CAD tube workflows do not automatically normalize cut surfaces, and describes SolidWorks methods using ruled surfaces normal to tube surface or delete-face/thicken workflows.
- Xometry notes that thickening a bent tube often does not produce correct normal-to-surface cuts; this supports rebuilding the straight tube instead of trying to thicken/deform the bent solid.

Implication for TubeCAD:

- Exporting each straight tube as a separate STEP/STL is correct.
- The straight export should rebuild a clean straight tube solid and reconstruct notches as through-wall cuts.
- Cut-loop reconstruction should preserve laser-normal cut intent, not blindly carry arbitrary slanted Boolean faces from bent geometry.

## Method Pattern Observed

The verified commercial pattern is:

1. Import or design bent tube geometry.
2. Extract centerline, bend radii, bend angles, tube OD, wall thickness, and cut features.
3. Convert the bent tube into a developed/linear representation.
4. Move holes/notches/coping features to developed positions along the straight tube.
5. Correct positions in bend zones using stretch/elongation/springback data when production calibration is available.
6. Mark bend locations on the linear output for alignment or downstream bending.
7. Normalize cuts for tube laser, especially when using 2D/3-axis cutting with no head tilt.

## Recommended TubeCAD Method

For MVP:

- Implement geometric material-coordinate mapping:
  - `s`: developed distance along centerline.
  - `theta`: angular clocking around the tube.
  - `r`: radius from centerline.
- Rebuild a new straight hollow tube.
- Recreate notch/coping through-wall geometry from mapped loops.
- Mark bend zones and bend boundaries as reference annotations.
- Warn when any notch/coping overlaps bend zones.
- Do not claim bend compensation accuracy when a notch overlaps a bend region.

For later production-grade phase:

- Add material/tooling-specific stretch compensation.
- Add over-bend/springback compensation tables.
- Add per-bender calibration data from measured parts.
- Add "normal-to-surface" cut reconstruction mode.
- Add optional output formats expected by tube laser CAM if needed.

## Risk Notes

- A pure geometric unbend preserves CAD positions but may not compensate physical deformation caused by bending.
- Notches inside bend zones are the highest-risk case. Commercial systems specifically compensate these using machine/material feedback.
- STEP can carry colors/annotations if exported with an appropriate AP/XCAF workflow; STL cannot reliably carry annotation metadata.
- A 3D straight STEP/STL is useful for CAM import, review, and quoting, but machine-ready output still depends on the tube laser CAM's interpretation.

