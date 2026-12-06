# SC-G0-01 — PG1 aligned scan intake

Updated: 2026-11-09 (Asia/Bangkok). AC-G001-06 / Q01: PARTIAL; units/purpose and full-resolution product read verified; default pipeline/UI outcome and exact measurement ROI remain open.

User supplied `C:\Users\admin\Documents\coding_project\stl_CAD\PG1_aligned.stl` in response to the real-scan intake question. This is a user-supplied scan candidate; acquisition device/date, alignment transform and physical ground truth are unconfirmed. The file was read without modification, scaling, repair or copying into the synthetic fixture set.

User subsequently confirmed: “đơn vị mm,mục đích là mặt gá bracket,khung ống”. [Metadata confirmation](../fixtures/pg1-aligned.metadata.json) binds mm units and both purposes to the observed SHA256. The original byte-read JSON retains its historical null metadata; this separate record supplies the later confirmation without altering the evidence.

| Observation | Evidence |
|---|---|
| Bytes | 366432134 (366.43 MB decimal) |
| Format/read | Exact binary STL layout, 84 + 50 × 7328641 bytes; all 7328641 triangle records read |
| SHA256 | `30af652d8223afa25539d6be36426701df440cdff24114c140155d2c6a40cc1e` |
| Numerical checks | 0 triangles with non-finite vertex/normal coordinates, 0 zero normals, 0 exact zero-area triangles, 0 nonzero attribute words |
| Observed bounds, minimum XYZ (mm, user-confirmed units) | (-831.735107421875, -642.893798828125, -386.45196533203125) |
| Observed bounds, maximum XYZ (mm, user-confirmed units) | (595.2515869140625, 1199.6624755859375, 379.69577026367188) |
| Units / frame | mm confirmed by user; frame/alignment transform unconfirmed |
| Purpose | Mặt gá bracket và khung ống, confirmed by user |
| Coverage/ROI / reference tolerance | Exact faces/tube members/spatial ROI and tolerance not specified; filename `aligned` does not establish alignment quality or frame |
| Product StlLoader / GUI | Full-resolution product async read PASS72.602s; default pipeline timed out180s; actual GUI import/render not observed |

Method: [11-real-scan-intake.ps1](../../../../debug_output/mini-cad-g0-01/20261109_g001_01/11-real-scan-intake.ps1), .NET streaming read of every record and SHA256 under a read-only handle; process exit0. [Machine-readable observation](../../../../debug_output/mini-cad-g0-01/20261109_g001_01/real-scan-intake.json). Independent PowerShell `Get-FileHash -Algorithm SHA256 -LiteralPath PG1_aligned.stl` matched the digest. File size/mtime remained stable during intake. Exact-zero area is a degeneracy count, not a selected geometric/scanner tolerance.

No watertightness, manifold, self-intersection, duplicate-face, fitting or measurement accuracy claim is made. Confirmed mm scale does not turn observed bounds into independent expected dimensions. Coordinate convention, exact ROI and applicable reference/tolerance remain unspecified. The four-synthetic fixture manifest stays unchanged and `realScan.status=pending-user-input` still covers the remaining intake metadata; consult the separate confirmation for the current units/purpose. This intake does not count as an accepted Q01 fixture.

Execution resumed in DEC-SC-015. Deployment corrected and non-GUI build/full35-case evidence passes. Product read probe compiles unchanged src/core/stl/StlLoader.cpp/h into a Release/MD QCoreApplication harness under debug_output/import-probe, using P1 Qt6.8.3/VTK9.3.1 and the deployed runtime PATH. First configure exposed Windows-backslash path parsing; normalized source path in diagnostic CMake only, then configure/build exit0.

Default StlLoader::loadAsync options did not complete within the harness180-second cap: [native command stderr](../../../../debug_output/mini-cad-g0-01/20261109_g001_01/product-import-run-20261109_033753_065.stderr.log), exit3. This is a bounded diagnostic timeout, not evidence of invalid STL or a located production defect. No production source/default option was changed.

Second diagnostic sets only enableDecimation=false: actual StlLoader::loadAsync/full completion signal PASS,7328641 original/output polygons, nonempty finite mesh/bounds,72.602s. All6 VTK-order bounds match independent binary-byte intake within1e-6 mm numerical comparison budget; this checks coordinate preservation, not scanner accuracy. Input SHA256 remained unchanged before/after. [Product read JSON](../../../../debug_output/mini-cad-g0-01/20261109_g001_01/product-import-full-resolution.json), [native output](../../../../debug_output/mini-cad-g0-01/20261109_g001_01/product-import-full-resolution-20261109_034231_963.stdout.log). This proves the full-resolution read option works for this asset; it does not certify default LOD completion/performance or rendered GUI.

Verification coverage is the entire supplied mesh, with no cropped bracket-face/tube-member measurement ROI. Existing raw/display alias is a source finding for SC-G0-03; alias in the non-decimated probe simply refers to the same full mesh and is not new evidence about LOD preservation. Acquisition completeness/frame/physical dimensions remain unconfirmed. Synthetic fixture manifest is unchanged and does not yet promote this candidate to completed Q01 acceptance.

Actual MainWindow window identity was returned, but Computer Use app approval/capture timed out after recovery. [UI report](2026-11-09-g0-01-ui-smoke.md) awaits manual outcome; agent did not select/import a file or observe rendered scan. Any headless read result is separate from this actual GUI path. AC06/Q01/F12 remain open. Exact bracket faces/tube-frame measurement ROI/frame/reference are still unspecified; no physical measurement acceptance inferred.
