# Checklist function Mini CAD lấy cảm hứng từ SolidWorks

Ngày: 2026-11-08. User xác nhận ưu tiên **bracket/gá đỡ + khung ống/roll cage**; vỏ cong làm sau.

Đọc cùng [audit 65 nhóm chức năng](audit-mini-cad-features-2026-11-08.md), [research workflow và nguồn](research-scan-reference-solidworks-2026-11-08.md), [bản tổng hợp và roadmap](mini-cad-scan-design-review-2026-11-08.md).

## Quy ước và phạm vi

- Mỗi dòng dưới đây là một **function cần đạt acceptance**, không phải một task nhỏ có effort bằng nhau. Không tính % dự án bằng số dòng.
- `[ ]` nghĩa acceptance chưa được xác nhận trong lượt audit này. Cột hiện trạng cho biết phần đã có để tái dùng; không xóa bỏ tiến độ đã làm.
- `Có/Phần/Core/Stub/Chưa` theo định nghĩa audit; các mã Axx trỏ tới audit. Không có dòng nào được nâng thành nghiệm thu chỉ vì class hoặc QAction tồn tại.
- **G0/P0:** nền tảng chặn workflow đúng; **G1/P1:** scan → reference dùng chung; **G2/P1:** bracket MVP; **G3/P1:** frame + bracket MVP; **G4/P2:** tăng hiệu suất/hoàn thiện sản xuất; **F/P3:** tương lai.
- G0–G3 là đường găng hai workflow ưu tiên. Các item G4 không mặc nhiên chặn MVP nếu fixture/nhu cầu đầu tiên không cần. Các tên API/module sau đây là mô tả function đề xuất, chưa phải class/interface đã chốt.
- Source/version của các nhóm feature SolidWorks nằm ở từng mục research. Đây là functional inspiration; không cam kết đọc/ghi SLDPRT/SLDASM hoặc tương đương mọi tùy chọn của SolidWorks.

## F — Nền tảng, P0

Phụ thuộc: app entry point, model/solver hiện có. Hoàn thành các contract này trước khi ghép thêm nhiều QAction.

| Check | ID / mốc | Hiện trạng | Function cần hoàn thiện | Acceptance để đánh dấu x |
|---|---|---|---|---|
| [ ] | F01 / G0 | Phần, A08/A55/A63 | Workspace chứa ScanReference, Part, Body, TubeMember với active editable part | Hai part và một scan cùng hiện; tạo/sửa đúng part; scan lock không bị feature commit sửa |
| [ ] | F02 / G0 | Phần, A17/A18 | Một sketch frame origin/u/v/n cho screen→local→world→wire/export | Sketch trên XY/XZ/YZ và plane nghiêng có cùng kích thước; pick/render/extrude cùng vị trí, không còn đường giả định Z=0 |
| [ ] | F03 / G0 | Phần, A06 | Raw scan immutable, display LOD tách biệt, query provenance | Chuyển LOD không đổi datum/anchor/measurement; raw hash và source IDs giữ nguyên |
| [ ] | F04 / G0 | Chưa, A07 | Unit/scale/transform contract cho scan và CAD | Cùng fixture ở mm và inch cho geometry chuẩn hóa tương đương; không scale hai lần; units ghi trong project/export report |
| [ ] | F05 / G0 | Phần, A34/A59 | Body ownership, consumed inputs, final result selection | Base→Cut chỉ có final body đúng, volume giảm theo expected; base trung gian không xuất hiện lại trong scene/export |
| [ ] | F06 / G0 | Phần, A58 | Rebuild theo dependency, error/stale state, giữ last valid result có nhãn | Sửa upstream update downstream; lỗi chặn export mới và báo đúng feature; preview lỗi không được coi là geometry hiện hành |
| [ ] | F07 / G0 | Phần, A61 | Native project schema lưu entities/constraints/frames/features/body graph/scan refs/tubes | Save→close→open→edit→rebuild cho W1/W2; không chỉ lưu tên sketch; missing asset có relink/recovery rõ ràng |
| [ ] | F08 / G0 | Phần, A47/A58 | Stable IDs và source/reference revision, policy stale/broken/reattach | Reload hoặc đổi topology không âm thầm dùng lại triangle/face index; user xác nhận reattach khi cần |
| [ ] | F09 / G0 | Phần, A60 | Command transaction dùng chung cho sketch/feature/datum/tube | Undo/redo create/edit/delete/transform phục hồi cả geometry, references, tree và dirty state |
| [ ] | F10 / G0 | Phần, A57 | Command state: select inputs → parameters → preview → validate → commit/cancel | Cancel không để feature rác; input thiếu/invalid không commit; chỉ một chế độ tương tác active |
| [ ] | F11 / G0 | Stub, A62 | Export CAD Part/body STEP, STL với selected objects/units và re-import validation | Export bracket có geometry đúng, không đi nhầm TubeBuilder; không chứa scan hoặc intermediate bodies ngoài lựa chọn |
| [ ] | F12 / G0 | Phần, SC-G0-01 / DEC-SC-014/015 | Release wrong43 exit3; solver wrong101 exit1; truthful PartDocument name; full35/35 tests và35 assertion guards PASS | [Non-GUI verification](../debug_output/mini-cad-g0-01/20261109_g001_01/verification.json), production4/4 unchanged/source403 delta0. [Actual MainWindow checklist](upgrades/mini-cad/reports/2026-11-09-g0-01-ui-smoke.md): window returned, capture timeout; menu/render/manual outcome pending, chưa đủ F12 |

## S — Scan workspace, dùng chung cho cả hai workflow

Phụ thuộc G0 về units, raw/display, identity và persistence.

| Check | ID / mốc | Hiện trạng | Function / inspiration | Acceptance |
|---|---|---|---|---|
| [ ] | S01 / G1 | Chưa, A03 | Import XYZ/ASC và PLY point-only; point-cloud display/pick | Đọc schema/units/NaN/missing normals có diagnostic; point-only không bị xử lý như triangle mesh |
| [ ] | S02 / G4 | Chưa, A02 | Import OBJ và PLY mesh qua adapter | Connectivity/normals/bounds đúng; thông báo capability với texture/colors thay vì im lặng mất dữ liệu |
| [ ] | S03 / G1 | Chưa, A08 | Asset tree nhiều scan, show/hide/isolate/lock | Mỗi asset giữ ID/units/transform riêng và khôi phục qua save/reopen |
| [ ] | S04 / G1 | Chưa, A09 | Move/Rotate scan, enter transform, reset/lock | Preview và inverse transform đo được; commit/undo nhất quán; export CAD không chứa display-only offset |
| [ ] | S05 / G1 | Chưa, A09 | 3-point/datum-based alignment | Reject collinear points; user xác nhận axis direction; residual và source→model transform được lưu |
| [ ] | S06 / G1 | Phần, A10 | ROI brush/lasso/box/radius với source indices | Chọn patch đo/fit không lấy lẫn mặt phía sau khi không cho phép; selection truy được về raw source |
| [ ] | S07 / G1 | Chưa, A10 | Crop/exclude region dạng mask, không sửa raw | Có thể bật/tắt mask và undo; raw file/hash không đổi; datum ghi mask revision |
| [ ] | S08 / G4 | Phần, A11 | Outlier removal, normals và cleanup có preview | Inlier/outlier hiện riêng; tham số/đơn vị được lưu; thao tác không xóa reference âm thầm |
| [ ] | S09 / G1 | Chưa, A14 | Section/clipping view để nhìn vùng khuất | Slider plane đúng model frame; không sửa geometry; viewer pick tuân clipping/selection policy |
| [ ] | S10 / G1 | Phần, A12/A15 | Raw scan query/locator cho point/triangle/nearest-surface | Query dùng raw hoặc sample có provenance rõ; trả asset/source revision và khoảng cách với units |
| [ ] | S11 / G1 | Phần, A05 | Async import/query với progress/cancel và stale-result guard | Đổi asset khi worker chạy không áp kết quả cũ; cancel không làm hỏng document; benchmark lưu time/memory/FPS |
| [ ] | S12 / G1 | Phần, A61 | Relink/reload scan, fingerprint và invalidation | File mất hoặc thay hash không silently accept; references chuyển stale/broken và có đường khôi phục |

## R — Datum, measurement và section từ scan

Phụ thuộc S01/S03–S07/S10 và F02/F04/F08. Fit features là nguồn tham chiếu dùng chung cho bracket và frame.

| Check | ID / mốc | Hiện trạng | Function / SolidWorks inspiration | Acceptance |
|---|---|---|---|---|
| [ ] | R01 / G1 | Chưa, A13 | Fit Plane từ ROI → Reference Plane | Hiện inliers/residual/spatial coverage; reject patch gần line; chọn normal sign; expected plane đúng trên fixture có noise |
| [ ] | R02 / G1 | Phần, A13 | Fit Circle/Hole Center/Axis trong plane | Tái dùng circle math chọn lọc; report arc coverage; reject dữ liệu không đủ; fitted và nominal diameter tách riêng |
| [ ] | R03 / G1 | Phần, A12 | Fit Cylinder/Axis thành reference feature tổng quát | Tái dùng SnapPicker, thêm quality/uncertainty contract; không coi inlier ratio là metrology accuracy |
| [ ] | R04 / G1 | Chưa, A58 | Datum feature có parameters/source mask/dependencies/revision | Sửa fit ROI/units/transform invalidate downstream; user accept trước khi dùng datum mới |
| [ ] | R05 / G1 | Phần, A17 | Plane offset/parallel/3-point và axis+point | Inputs chọn được; reject degenerate; giữ in-plane orientation ổn định qua save/rebuild |
| [ ] | R06 / G1 | Chưa, A09 | Coordinate System / symmetry plane | User chọn origin/axes/handedness; kiểm rigid transform và sign; dùng được cho mirror, layout và export |
| [ ] | R07 / G1 | Chưa, A14 | Mesh Slicing theo plane hoặc nhiều plane | Giao raw triangles, giữ loop/component IDs; báo empty/degenerate/open contour, không nối qua lỗ scan |
| [ ] | R08 / G1 | Chưa, A14 | Cloud slab section + projection có thickness | Không giả gọi exact intersection; lưu thickness/density/coverage; hai lớp gần nhau không tự gộp |
| [ ] | R09 / G1 | Chưa, A14/A31 | Section polyline ordering, loop split, gaps | Closed/open được phân loại; không sort toàn bộ theo tọa độ; không tạo chord qua gap/seam vô căn cứ |
| [ ] | R10 / G1 | Phần, A29 | Fit line/arc/circle section rồi promote to sketch | Hiện residual so raw reference; giữ constraint/design intent; có đường sửa fit và nominal values |
| [ ] | R11 / G1 | Chưa, A15 | Measure point/axis/plane/distance/angle | Đo trong một frame/units xác định; fitted value/measurement/raw sample được phân biệt; rigid-transform invariance |
| [ ] | R12 / G1 | Chưa, A15 | Part-to-scan distance/clearance overlay + coverage | Trả min distance/location và vùng unknown; không suy signed inside/outside cho open/cloud input không đủ điều kiện |

## K — Sketch cần cho bracket/frame

Phụ thuộc F02/F08–F10 và các datum R04–R06. Các công cụ hiện có được hoàn thiện trong cùng pipeline.

| Check | ID / mốc | Hiện trạng | Function / inspiration | Acceptance |
|---|---|---|---|---|
| [ ] | K01 / G2 | Phần, A20 | Pick/filter/multiselect point/line/circle/arc | Chọn entity không phụ thuộc zoom bất hợp lý; line/circle/arc dùng được trong constraints và Smart Dimension |
| [ ] | K02 / G2 | Phần, A16–A18 | Sketch primitives trên datum/planar face, edit/exit | XY/XZ/YZ/oblique đạt F02; không chỉ đổi camera; sketch plane/reference được lưu |
| [ ] | K03 / G2 | Phần, A21 | Coincident/H/V/Parallel/Perpendicular/Equal/Fix | Test geometry và DOF expected; selection đúng kiểu; overconstraint không làm mất model cũ |
| [ ] | K04 / G2 | Phần, A22/A23 | Smart Dimension distance/length/angle/radius/diameter | Double-click edit cập nhật sketch + dependent solid; solve fail có recovery; units rõ |
| [ ] | K05 / G2 | Phần, A24 | Constraint/DOF state, Display/Delete Relations | Symbols phản ánh constraints thật; phân biệt under/fully/over constrained và lỗi entity liên quan |
| [ ] | K06 / G4 | Phần, A25 | Trim/Extend tại giao điểm | Cắt đúng đoạn, giữ phần còn lại và repair relations; không chỉ xóa nguyên line |
| [ ] | K07 / G4 | Stub, A26 | Offset Entities một/both sides | Loop/arc/line đúng offset; reject self-intersection hoặc report; giữ radius/length relations hợp lệ |
| [ ] | K08 / G2 | Chưa, A28 | Convert/Project Entities từ datum/section/CAD | Có source ID + projection policy; update/reject broken reference có kiểm soát |
| [ ] | K09 / G4 | Chưa, A28 | Intersection Curve giữa CAD reference và sketch plane | Curve đúng source/frame; phân biệt CAD intersection với scan-derived approximation |
| [ ] | K10 / G4 | Chưa, A27 | Straight/centerpoint Slot | Length convention center-center hoặc overall rõ ràng; closed contour, dimension và Cut được |
| [ ] | K11 / G2 | Phần, A31 | Contour selection, nested loops, sketch repair | Chọn đúng outer/inner loops; reject open/self-crossing profile; lỗ không bị đổ kín |
| [ ] | K12 / G2 | Phần, A19 | Endpoint/midpoint/center/grid/ortho snap | Snap trong local frame đúng và không neo nhầm LOD; auto relation có thể xem/undo |

## B — Part modeling cho bracket/gá đỡ

Phụ thuộc G0 và subset K/R cần cho fixture. Có core không phải viết lại core: ưu tiên input selection, body scope, preview, validation và commit.

| Check | ID / mốc | Hiện trạng | Function / SolidWorks inspiration | Acceptance |
|---|---|---|---|---|
| [ ] | B01 / G2 | Phần, A32/A34 | Extruded Boss/Base từ selected sketch/contour | Không tự lấy sketch kín đầu tiên; depth/direction/target body rõ; volume/bounds đúng |
| [ ] | B02 / G2 | Phần, A33 | Mid-plane/symmetric extrusion | Hình đối xứng thật quanh plane, đủ hai phía; depth convention và volume có expected test |
| [ ] | B03 / G4 | Phần, A34 | Up To Plane/Surface/Offset From reference | Dùng reference CAD đủ điều kiện, update khi datum đổi; unsupported scan/cloud target bị báo rõ |
| [ ] | B04 / G2 | Core, UI Stub, A35 | Cut Extrude blind/through-all, selected scope | Nút thực sự tạo cut; chọn sketch/body; lỗ xuyên đúng, không cắt part khác ngoài scope |
| [ ] | B05 / G2 | Chưa, A43 | Hole cơ bản theo tâm/axis/reference points | Tái dùng Cut core; giữ reference tới fitted/nominal hole pattern; diameter/depth/edit/persistence đúng |
| [ ] | B06 / G4 | Chưa, A43 | Counterbore/Countersink/clearance hole subset | Parameters và depth/angle rõ; hình học expected đúng; không tự giả định bảng tiêu chuẩn chưa kiểm |
| [ ] | B07 / G4 | Core, UI Stub, A38 | Fillet chọn edge, radius, preview/error | Chọn được edges; invalid radius giữ model hợp lệ; dependency sau rebuild không chọn nhầm edge |
| [ ] | B08 / G4 | Core, UI Stub, A39 | Chamfer chọn edge, distance/angle | Preview/commit đúng scope; geometry và export kiểm được; rollback lỗi rõ |
| [ ] | B09 / G4 | Core, UI Stub, A36/A37 | Revolve Boss/Cut với axis/range | Profile + axis chọn được; full/partial rotation đúng; không mặc định global Z |
| [ ] | B10 / G4 | Core, A40 | Combine Add/Subtract/Common | Body IDs/scope đúng; có fixture thể tích cho cả 3 operation, không chỉ Union |
| [ ] | B11 / G4 | Chưa general, A44 | Mirror feature/body qua reference plane | Transform/reflection đúng; identity và recompute policy rõ; tube mirror riêng không bị phá |
| [ ] | B12 / G4 | Chưa, A44 | Linear/Circular pattern cho hole/feature | Count/spacing/axis/skip và dependency được lưu; không nhầm pattern thành copy geometry mất history |
| [ ] | B13 / G3 | Chưa, A45/A55 | Simple gusset/rib/bracket nối frame | Có thể bắt đầu bằng sketch+extrude/cut; gắn đúng tube/body references; không cần full Rib wizard ngay |
| [ ] | B14 / G2 | Phần, A23/A58 | Re-edit bracket theo thay đổi mount datums | Sửa plane/hole spacing/thickness cập nhật đúng part; mất reference báo stale/broken; save/reopen vẫn editable |

## T — Khung ống/roll cage, ưu tiên cùng bracket

Phụ thuộc G0/G1; nhiều function có core/UI legacy để tận dụng. Kiểm chứng W2 sau khi W1 tối thiểu chạy được, rồi nối hai loại part trong một workspace.

| Check | ID / mốc | Hiện trạng | Function / Weldments inspiration | Acceptance |
|---|---|---|---|---|
| [ ] | T01 / G3 | Stub bridge, A53 | Adapter TubeMember/TubeBuilder vào Part/Body/Reference graph | Gọi builder legacy thật, giữ IDs/parameters; không đánh BUILT nếu chưa có valid shape |
| [ ] | T02 / G3 | Phần, A48/A54 | BentTube và CutWeldMember là hai chế độ rõ | Bent liên tục giữ line/arc/CLR; member thẳng dùng end cuts; export metadata/cut list không lẫn ý nghĩa |
| [ ] | T03 / G3 | Có legacy, A47 | 3D layout theo hardpoints, symmetry plane, dimensions | Vẽ/edit path theo cùng scan frame; không chỉ drag theo camera; constraint/reference có provenance |
| [ ] | T04 / G3 | Phần, A52 | Scan cylinder/centerline fitting có quality gate | Source patch/fit residual/coverage lưu được; user có thể dùng đường tâm nominal thay best-fit |
| [ ] | T05 / G3 | Có round, A48/A54 | Round tube profile với OD/wall; profile library mở rộng sau | OD/wall hợp lệ và geometry hollow đúng; square/custom profile không được nhận là đã hỗ trợ nếu chưa có builder |
| [ ] | T06 / G3 | Phần, A48 | Bend/tangent/CLR validation theo khả năng thiết kế | Reject đoạn quá ngắn/bend suy biến; giữ tangent và expected sweep; tooling limit là input rõ, không tự suy từ scan |
| [ ] | T07 / G3 | Chưa, A15 | Tube outer-envelope clearance với scan | Kiểm OD/wall/profile envelope tại line và bend; centerline xa scan không đủ để báo clear |
| [ ] | T08 / G3 | Có legacy, A49 | Duplicate/mirror tube trong frame chung | IDs mới hợp lệ, references/corner policy theo lựa chọn; mirror qua plane nghiêng và save/reopen đúng |
| [ ] | T09 / G3 | Phần, A50/A58 | Node/hardpoint reference và update dependency | Dời một mount datum cập nhật member liên quan hoặc báo cần reconfirm, không silently tách anchor |
| [ ] | T10 / G3 | Có legacy, A51 | Trim/Extend/Cope policy: header/branch, butt/miter/gap | Chọn và lưu treatment; expected end contour/solid/length; bend không tự bị đổi thành joint hàn |
| [ ] | T11 / G3 | Chưa, A55 | Bracket/gusset tham chiếu tube axis/face và ngược theo DAG | Thay tube OD/pose cập nhật bracket có kiểm soát; chặn dependency cycle |
| [ ] | T12 / G3 | Phần, A56 | Cut list/BOM từ geometry hiện hành | Length/bend count/material/weight/quantity có expected values; cutLength không mặc định 0; density không hardcode mọi material là steel |
| [ ] | T13 / G3 | Có nhiều phần, A56 | Export selected member/frame và bend data phù hợp | STEP đúng selected bodies; cut-weld member và bent tube có report riêng; YBC baseline giữ status thực, không giả match |
| [ ] | T14 / G3 | Phần, A61 | Save/reload/rebuild frame + bracket + anchors | Giữ datums/source transform, line/arc/CLR, trim policy và link bracket; geometry round-trip đúng |

## Q — Kiểm chứng và bàn giao

Các test kiểm tra outcome hình học độc lập và workflow quan trọng; không tạo test chỉ lặp implementation hoặc test cho các thay đổi tài liệu nhỏ.

| Check | ID / mốc | Hiện trạng | Function/QA cần có | Acceptance |
|---|---|---|---|---|
| [ ] | Q01 / G0 | Phần, SC-G0-01 / DEC-SC-014/015 |4 analytic synthetic fixtures/negatives; PG1 hash/mm/purpose confirmed, actual product full-resolution async read7328641 polygons/bounds PASS72.602s | [Real-scan intake](upgrades/mini-cad/reports/2026-11-09-g0-01-real-scan-intake.md): entire-asset read coverage; default pipeline timeout180s, UI/render/manual outcome pending; exact measurement ROI/frame/reference chưa rõ. Candidate chưa promoted thành completed real-fixture manifest; Q01 chưa đủ |
| [x] | Q02 / G0 | VERIFIED / PASS_WITH_LIMITATIONS | Build/test reproducible trên máy hiện tại | Fresh baseline20261109_baseline_03 configure/build/runtime PASS, CTest33/33, SolveSpace thật, source391/delta0 sau F1 fixture corrections. [Summary](../debug_output/mini-cad-g0-00/20261109_baseline_03/summary.json), [limitations/disposition](upgrades/mini-cad/reports/2026-11-09-baseline-failures.md); F12/Q01/G0/GUI/production conversion vẫn mở |
| [ ] | Q03 / G2 | Chưa | W1 mesh và point-cloud variant | Import→fit plane/holes→sketch→extrude/cut→clearance→edit→save/reopen→export thành công và đúng expected |
| [ ] | Q04 / G3 | Chưa | W2 frame + bracket integration | Import→datum→layout→build→trim→bracket→clearance→update→save/reopen→cut list/export đúng |
| [ ] | Q05 / G2 | Phần, nhánh tube có test riêng | Unit/frame/rigid-transform invariance cho workflow scan CAD | Xoay/dịch hoặc đổi units không đổi kích thước, fit-relative reference và clearance ngoài budget |
| [ ] | Q06 / G1 | Chưa | LOD/mask/query invariance | Display-only LOD không đổi kết quả; mask thay đổi có revision và invalidation đúng |
| [ ] | Q07 / G3 | Chưa | Stale/broken reference, missing/replaced scan recovery | Không dùng lại sai source index; user thấy affected parts và có repair/freeze/relink policy |
| [ ] | Q08 / G2 | Chưa CAD part | Export→re-import→compare | Kiểm units, body count, bounds/volume/holes/selected part; feature history chỉ kiểm trong native file, không hứa STEP giữ history |
| [ ] | Q09 / G3 | Chưa | Performance/cancel trên scan benchmark | Báo dataset/hardware/time/memory/FPS; UI không chạy nặng trên main thread, cancellation và stale-result tests pass |
| [ ] | Q10 / G2 | Chưa | Negative geometry/scan cases | Empty/noisy/sparse/occluded/collinear/nonmanifold/NaN/unit-unknown phải báo lý do hoặc unknown; không false success |
| [ ] | Q11 / G3 | Phần | Report measurement/fit/clearance/design assumptions | Ghi source/units/revision/coverage/residual/tolerance/design clearance/nominal-vs-fit và trạng thái verified thực |
| [ ] | Q12 / G4 | Stub Drawing, A64 | Bản vẽ/bracket outline DXF và BOM/PDF tối thiểu | Scale/units/projection/dimensions/cut list đúng; không coi metadata DrawingDocument là drawing render/export đã xong |

## X — Sau MVP, vỏ cong và CAD nâng cao

Các dòng sau là backlog tương lai; không là điều kiện trước khi user có thể làm bracket và khung ống.

| Check | ID / mốc | Hiện trạng | Function / SolidWorks inspiration | Acceptance hướng tương lai |
|---|---|---|---|---|
| [ ] | X01 / F | Chưa | Spline/BSpline và curve fit có continuity control | Tolerance/residual/knots/control points và edit/rebuild có fixture |
| [ ] | X02 / F | Chưa | Loft/Boundary qua sections/guide curves | Guide-profile intersection/order đúng; continuity và twist có validation |
| [ ] | X03 / F | Chưa | Surface Trim/Extend/Fill/Knit | Gaps/topology/orientation được report, sew đúng; không tự làm kín vùng scan thiếu mà không provenance |
| [ ] | X04 / F | Chưa | Offset Surface/Thicken | Offset direction/thickness/self-intersection được kiểm; output valid |
| [ ] | X05 / F | Chưa | Shell với selected openings | Thickness/curvature conflict rõ; có negative fixtures |
| [ ] | X06 / F | Chưa | Draft và surface-quality analysis | Pull direction/angle và face scope đúng; visualization và export consistent |
| [ ] | X07 / F | Chưa | Sheet Metal: base/edge flange, bends, flat pattern | Thickness/bend allowance/relief và unfold/refold có data/calibration đúng |
| [ ] | X08 / F | Stub, A63 | General assembly mate solver | Coincident/concentric/distance/angle thật, DOF và conflict diagnostic; không trả true placeholder |
| [ ] | X09 / F | Chưa | Guided/automatic scan surface reconstruction | Có coverage/uncertainty; không giả khôi phục feature history gốc; kiểm deviation với raw |
| [ ] | X10 / F | Chưa | Multi-scan global registration/ICP refinement | Coarse alignment/overlap/quality gate; reject local minimum/symmetry ambiguity |
| [ ] | X11 / G4/F | Phần tube, A41/A37 | General profile/path Sweep Boss/Cut và Cut Revolve UI | Profile transport/corner/self-intersection/body scope kiểm được; không thay core tube đang chạy bằng feature stub |
| [ ] | X12 / F | Chưa | Configurations/equations/feature suppression variants | Parameter dependencies không cycle, native persistence và rebuild/export theo variant đúng |

## MVP bắt buộc và thứ tự nghiệm thu

| Gate | Checklist trọng tâm | Kết quả user phải làm được | Điều kiện chuyển gate |
|---|---|---|---|
| G0 — Core đáng tin | F01–F12, Q01–Q02 | Tạo/sửa/lưu/reopen CAD đơn giản ở plane tùy ý và export đúng body | Fresh test hình học/persistence/frame còn hiệu lực ở Release |
| G1 — Scan thành reference | S01, S03–S07, S09–S12, R01–R12, Q06 | Chọn vùng scan, fit plane/hole/axis, section, đo và lưu references | Mesh và cloud fixtures đều có source provenance; raw/display không lẫn |
| G2 — Bracket | K01–K05, K08, K11–K12, B01–B02, B04–B05, B14, Q03/Q05/Q08/Q10 | W1: bracket editable theo vùng lắp/lỗ scan, check clearance, save/export | Chạy trọn W1 ở plane nghiêng và variant point cloud; manual UI outcome được ghi |
| G3 — Frame + bracket | T01–T14, B13, Q04/Q07/Q09/Q11 | W2: frame multi-tube theo scan, trim, bracket/gusset và cut list | Thay datum/OD/pose giữ update đúng; save/reopen/export giữ model và refs |
| G4 — Productivity/manufacturing | Các dòng G4, Q12 | Thao tác nhanh hơn, fillet/chamfer/pattern, thêm formats, DXF/drawing | Chỉ thêm sau khi baseline W1/W2 ổn và nhu cầu cần |
| F — Freeform/advanced | X01–X10, X12 và phần advanced X11 | Vỏ cong hoặc assembly/scan processing nâng cao | Có spec riêng, fixture và acceptance theo use case mới |

G0 không nhất thiết là một lần refactor lớn: chia thành lát nhỏ có thể kiểm chứng, ưu tiên F02/F03/F04/F05/F07/F11/F12. Làm G2 trước G3 nhằm có đường scan→CAD part hoàn chỉnh để bracket/gusset dùng được trong frame; cả hai vẫn thuộc ưu tiên hiện tại của user.

## Definition of done cho một function

1. Model/core có implementation đúng với input và output contract, không placeholder.
2. UI chọn đúng inputs/part/body/frame, preview/commit/cancel và lỗi dễ hiểu.
3. References, dependency invalidation, undo/redo và save/reload không làm đổi ý nghĩa geometry.
4. Relevant tests kiểm outcome độc lập pass trên fresh build; manual test nếu chức năng tương tác cần.
5. Export/report chỉ chứa dữ liệu được chọn và trạng thái đã kiểm chứng; chưa có golden/coverage thì ghi đúng giới hạn.

Không triển khai source trong task research này. Backlog này là kết quả để review/chốt milestone tiếp theo, không phải toàn bộ 100 function được ngầm phê duyệt để code ngay.
