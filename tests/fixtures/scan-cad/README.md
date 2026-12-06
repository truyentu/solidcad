# Scan/CAD foundation fixtures

SC-G0-01 revision1, authored2026-11-09. These are synthetic ground truth, not real scanner acquisitions or proof of product fitting/production conversion. Coordinates use mm and a right-handed world XYZ frame. Manifest SHA256 is checked against the stored bytes; validation never refreshes it automatically.

| ID/file | Independent construction and expected | Coverage/purpose |
|---|---|---|
| plane-grid / plane-grid.xyz | p=(10,4,6)+i(2,-2,1)+j(2,1,-2), i,j=-10,0,10. Nine samples, plane x+2y+2z=30; unit normal(1/3,2/3,2/3), offset10, centroid(10,4,6). Bounds(-30,-26,-24)…(50,34,36). | Finite60×60 mm plane patch sampled3×3, zero synthetic noise. Future plane/frame/reference checks; no coverage outside patch. |
| hole-perimeter / hole-perimeter.xyz | Twelve exact radius5 points around(10,-5,6), axisZ, using cardinal and3-4-5 offsets; diameter10, centroid(10,-5,6), bounds(5,-10,6)…(15,0,6). | Closed360-degree perimeter samples, no depth/wall data. Future hole/section checks, not scan reconstruction. |
| bracket-hole / bracket-hole.json | Declarative box80×40×8 minus through-Z cylinder radius5 at(20,20). Volume25600-200π=24971.681469282041 mm³, one solid; bounds(0,0,0)…(80,40,8). | Complete ideal CAD bracket with one through hole; tests volume/body/bounds without product feature implementation. |
| straight-tube / straight-tube.json | Annulus outerR10/innerR8, axisX, length120. Volume4320π=13571.680263507906 mm³, one solid; bounds(0,-10,-10)…(120,10,10). | Complete ideal straight tube, no bend/notch data. Future units/rigid transform/reference tests. |

Point files are literal analytic samples. CAD files are parameter recipes instantiated with OCCT primitives/Boolean in the fixture validator; expected volumes are analytic constants from the formulas above, not measured from the generated shapes. Length tolerances1e-6 mm and volume tolerances0.001 mm³ are numerical budgets for exact synthetic/kernel comparisons, not scanner/machining accuracy.

Real scan intake remains pending. It must identify actual asset bytes/hash, provenance, user-confirmed units, coverage/ROI and intended measurement. No existing STEP inventory file is relabeled as a real scan. F12/Q01 retain their pending actual UI/real-scan acceptance in upgrade status.
