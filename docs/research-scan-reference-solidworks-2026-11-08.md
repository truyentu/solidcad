# Deep research: từ scan 3D đến bracket và khung ống trong Mini CAD

Ngày nghiên cứu: 2026-11-08. Nguồn chính: tài liệu chính thức SOLIDWORKS 2025/2026; một số trang 2023/2024/2016 được đánh dấu riêng. Stack dự án: C++17, Qt6, VTK, OCCT 7.9, Eigen, SolveSpace.

User đã chọn ưu tiên **(1) bracket/gá đỡ và (2) khung ống/roll cage**; **(3) vỏ cong để tương lai**. Đây là research và đề xuất phạm vi, chưa phải spec implementation đã phê duyệt. [Audit source](audit-mini-cad-features-2026-11-08.md) và [checklist function](checklist-mini-cad-scan-design-2026-11-08.md) đi kèm.

## 1. Quy trình cần xây là gì?

Tên mô tả phù hợp là **scan-referenced parametric design**: scan làm bối cảnh và nguồn tham chiếu đo/fit; part mới được dựng bằng sketch, constraints và CAD features. Khi cần nhiều part cùng nằm trong bối cảnh scan, bổ sung **in-context/top-down design**. Không cần bắt đầu bằng việc tự động tái tạo toàn bộ vật thể scan thành solid.

SOLIDWORKS mô tả riêng các hướng dùng graphics mesh làm tham chiếu, reverse engineering sang standard BREP, và tiếp tục chỉnh sửa bằng mesh/hybrid BREP. Direct Mesh Referencing cho phép lấy mesh vertices làm tham chiếu để dựng curve/surface. Mini CAD nên chọn hướng tham chiếu làm nền tảng cho hai mục tiêu hiện tại. Đây là **khuyến nghị của nghiên cứu cho dự án**, không phải yêu cầu rằng mọi workflow SolidWorks đều bắt buộc như vậy. Nguồn: [S02 — Mesh workflows](https://help.solidworks.com/2023/english/SolidWorks/sldworks/c_mesh_workflows.htm?id=23.2.1), [S03 — Direct Mesh Referencing](https://help.solidworks.com/2025/english/SolidWorks/scanto3d/t_Direct_Mesh_Referencing.htm?id=18.19.4).

## 2. Phân biệt các loại dữ liệu

| Loại | Có gì | Dùng thế nào trong mini CAD |
|---|---|---|
| Point cloud | Mẫu tọa độ rời rạc; có thể thêm màu/normals | Chọn điểm/vùng, fit primitive, lấy thin slab để ước lượng section; không có triangle intersection thật |
| Triangle mesh | Vertices + connectivity/facets | Pick triangle, section bằng plane, đo khoảng cách tới bề mặt mesh |
| Graphics/reference mesh | Vai trò hiển thị/tham chiếu của mesh | Không tự biến thành analytic CAD face hoặc feature history |
| CAD BREP | Topology vertex/edge/wire/face/shell/solid + geometry | Input của extrude/cut/fillet, body ownership và STEP |
| Mesh BREP/hybrid | Kiểu biểu diễn và workflow cụ thể của CAD hỗ trợ mesh | Không đồng nhất với vtkPolyData và không mặc nhiên có trong OCCT app này |

Point cloud nhìn như một mặt liên tục khi render vẫn là dữ liệu điểm. Voxel downsampling là bước tạo dữ liệu giảm mẫu, không tạo topology hay đo uncertainty. Nguồn: [S25 — Open3D Point cloud, 0.19](https://open3d.org/docs/release/tutorial/geometry/pointcloud.html).

STL hoặc XYZ không được mặc nhiên coi có đơn vị đã xác nhận. Project phải lưu units do user/file metadata xác nhận và transform vào model mm. Chỉ normalize ở một nơi; camera/preview offset không được trộn vào tọa độ export. Đây là data contract đề xuất của mini CAD.

## 3. Ba cách tiếp cận và lựa chọn đề xuất

| Cách | Ưu điểm | Chi phí/giới hạn | Phù hợp |
|---|---|---|---|
| A. Reference scan + datum/section + part tham số mới | Giữ scan lớn ở viewer; dễ sửa design intent; tái dùng code hiện có | Phải xây reference graph, fitting quality và picking đúng | **Chọn cho bracket + frame** |
| B. Reconstruct chọn lọc các mặt/chỗ lắp | Có plane/cylinder/surface CAD để model dựa theo | Fit phải được kiểm bằng residual/coverage; organic surface khó hơn | Bổ sung cục bộ cho A; freeform để tương lai |
| C. Convert toàn bộ mesh thành editable mesh/hybrid BREP | Hữu ích khi chỉnh trực tiếp vật thể mesh | Nhiều facets, topology khó, body-type restrictions, history gốc không tự có lại | Chưa chọn làm đường chính |

Surface From Mesh của SOLIDWORKS phù hợp hơn với vùng plane/cylinder/cone/sphere; trang hướng dẫn 2024 nêu giới hạn với hình organic phức tạp. Vì vậy fit mặt lắp của bracket là mục tiêu nhỏ và rõ hơn automatic reconstruction toàn bộ scan. Nguồn: [S07 — Surface From Mesh, 2024](https://help.solidworks.com/2024/english/SolidWorks/sldworks/t_surface_from_mesh.htm?id=23.2.6).

## 4. Workflow chung và feature tương ứng

```mermaid
flowchart TD
  A[Import scan / point cloud] --> B[Units + alignment + raw/display]
  B --> C[Chọn ROI + kiểm tra chất lượng]
  C --> D[Fit datum / axis / section]
  D --> E[Sketch có constraints trong frame đúng]
  E --> F[Bracket: Extrude + Cut + Hole + Fillet]
  E --> G[Frame: 3D path + Tube/Member + Trim]
  F --> H[Clearance + reference/rebuild validation]
  G --> H
  H --> I[Save editable project + export part/frame]
```

### Bước 1 — Import scan và xác nhận bối cảnh

Người dùng mở STL/OBJ/PLY mesh hoặc XYZ/PLY-point cloud. UI phải cho biết loại dữ liệu, số điểm/facets, bounds, units, asset ID, source path/hash và transform. Giữ bản raw; tạo LOD riêng để tương tác. Không ghi ngược scan nguồn.

ScanTo3D có thể bắt đầu từ mesh hoặc point cloud. Nó là một tập công cụ chuẩn bị dữ liệu và tái tạo, không phải bằng chứng rằng mọi imported graphics body có tất cả thao tác CAD. Nguồn: [S01 — ScanTo3D Overview](https://help.solidworks.com/2025/english/SolidWorks/scanto3d/c_Scanto3d_overview.htm?id=18.19.0), [S04 — Features supporting Mesh BREP](https://help.solidworks.com/2025/english/SolidWorks/sldworks/r_features_support_mesh_brep_bodies.htm).

**Function cần:** import adapters, unit dialog, asset tree, transform/lock, display LOD, full-resolution query service, cancel/progress.

### Bước 2 — Căn chỉnh và chọn vùng cần thiết

Đặt scan vào một frame có nghĩa: ví dụ sàn là XY, trục xe là X, mặt đối xứng là XZ. Có manual transform/3-point hoặc datum-based alignment; hiển thị before/after và residual. Nhiều scan cần registration, nhưng ICP là bước refine sau initial alignment, không phải lời giải tự động duy nhất cho mọi scan. Nguồn: [S27 — ICP, Open3D 0.19 tensor tutorial](https://www.open3d.org/docs/release/tutorial/t_pipelines/t_icp_registration.html).

Chỉ chọn vùng chân gá/lỗ lắp/không gian cần đi ống. Crop/mask/denoise là thao tác có preview và lưu provenance. Smoothing/fill hole tạo giả định hình học; không được biến một vùng chưa scan thành mặt đo đã xác nhận. Mesh Prep Wizard có các nhóm orientation, noise removal, extraneous data removal, simplification và smoothing; chi tiết nguồn dùng ở đây là bản 2016, tham khảo workflow chứ không khẳng định nguyên UI cho 2026. Nguồn: [S08 — Mesh Prep Wizard, 2016](https://help.solidworks.com/2016/English/SolidWorks/scanto3d/c_mesh_prep_wizard.htm).

**Function cần:** ROI/lasso/brush/box, exclude fixture/background, cloud normals/outlier filtering, transform history, scan quality/coverage display.

### Bước 3 — Tạo reference geometry từ dữ liệu

Chọn một patch để fit plane, vành lỗ để fit circle/axis, hoặc vùng trụ để fit cylinder. Người dùng xem inliers/outliers, residual, coverage và xác nhận reference trước khi dùng vào CAD. Giữ cả fitted value và nominal design value do user nhập; không tự làm tròn scan thành kích thước chế tạo mà không lưu quyết định.

Trong SOLIDWORKS, reference geometry gồm plane, axis, coordinate system và point; có thể tham chiếu các thành phần của coordinate system để sketch, mirror hoặc revolve. Nguồn: [S09 — Reference Geometry, 2026](https://help.solidworks.com/2026/english/SolidWorks/sldworks/c_Reference_Geometry_Overview.htm?id=219f84bda04540ca9760910a00f4e9b2), [S10 — Referencing Coordinate Systems, 2025](https://help.solidworks.com/2025/English/SolidWorks/sldworks/c_referencing_coordinate_systems.htm?id=16e7ddb164724d69a370c378f1bcf9f0).

PCL cung cấp ví dụ plane và cylinder model segmentation; cylinder có noise nên kết quả cần đánh giá. App hiện đã có VTK+Eigen RANSAC riêng: tài liệu PCL là nguồn thuật toán, không có nghĩa phải thêm PCL vào build. Nguồn: [S28 — PCL plane segmentation](https://pointclouds.org/documentation/tutorials/planar_segmentation.html), [S29 — PCL cylinder segmentation](https://pointclouds.org/documentation/tutorials/cylinder_segmentation.html).

**Function cần:** fit plane/axis/circle/cylinder; reference point/plane/axis; offset/parallel/3-point planes; datum acceptance; reference ID/revision và dependency.

### Bước 4 — Section và curve cho sketch

Mesh section có thể tạo từ giao plane–triangles. Với point cloud rời rạc, chọn một slab có thickness rồi project/fit; không gọi đó là exact mesh intersection. Cần tách loop, không nối tắt qua vùng thiếu scan và không nối nhầm hai mặt gần nhau.

SOLIDWORKS **Slicing** tạo section sketch/plane từ BREP, mesh BREP và graphics body. Đáng chú ý, intersection sketch sinh từ mesh/graphics theo Slicing không editable theo cùng nghĩa với sketch user vẽ. **Curve Wizard** là công cụ khác, tạo boundary/section curves và có chức năng chỉnh curve fit. Mini CAD nên tách **section tham chiếu** và **sketch curve có thể chỉnh**, thay vì coi mọi slice là fully constrained sketch. Nguồn: [S05 — Slicing Tool, 2025](https://help.solidworks.com/2025/english/SolidWorks/sldworks/c_slicing_tool.htm), [S06 — Slicing PropertyManager, 2025](https://help.solidworks.com/2025/english/SolidWorks/sldworks/r_slicing_pm.htm), [S11 — Curve Wizard, 2023](https://help.solidworks.com/2023/english/SolidWorks/scanto3d/HIDD_CURVE_WIZARD.htm?format=P&value=).

**Function cần:** plane/parallel slicing, cloud slab section, polyline stitching, fit line/arc/circle, residual inspection, promote reference curves to constrained sketch.

### Bước 5 — Vẽ part bằng design intent

Tạo sketch trên fitted/offset plane, lấy tâm lỗ hoặc trục đã xác nhận, vẽ biên ngoài, đặt dimensions và relations. Convert Entities phục vụ project geometry sang sketch; Intersection Curve phục vụ đường giao hình học. Với scan, cần adapter từ reference/section đã xác nhận; không lấy một facet nhỏ bất kỳ làm toàn bộ mặt lắp.

SOLIDWORKS có các nhóm sketch/3D sketch, Convert Entities, Intersection Curve, Offset và Slicing. Nguồn: [S12 — Sketch Toolbar, 2025](https://help.solidworks.com/2025/english/SolidWorks/sldworks/r_sketch_toolbar.htm?id=3.13.4.1.28), [S13 — Imported/reference design tools, 2025](https://help.solidworks.com/2025/English/SolidWorks/sldworks/c_tool_and_die_design_tools_overview.htm?id=dab33f1d4a00411ba04811e1444639cf).

**Function cần:** local sketch frame đúng, pick/filter/selection, constraints, Smart Dimension, trim/extend/offset/slot, contour selection, stable references và undo transactions.

### Bước 6 — Tạo bracket hoặc tube/frame

**Bracket:** Extrude/Cut Extrude, hole/slot, fillet/chamfer; sau đó mirror/pattern và rib/gusset nếu cần. Dùng `new body` hoặc `merge result` rõ ràng. Up To Plane/Surface phải dùng CAD reference hợp lệ; không mặc nhiên dùng noisy/open cloud như analytic termination surface. Extrude có end conditions/body merging; Hole Wizard có hole/counterbore/countersink/tap/slot. Mini CAD ban đầu chỉ cần subset hole/slot cơ khí cần thiết. Nguồn: [S14 — Extrude PropertyManager, 2026](https://help.solidworks.com/2026/english/SolidWorks/sldworks/r_extrude_propertymanager.htm?format=P), [S15 — Hole Wizard, 2026](https://help.solidworks.com/2026/english/SolidWorks/sldworks/c_Hole_Wizard_Overview.htm?id=23.6.25.4.0).

**Frame:** dùng 3D line/arc layout và profile/member. Phải phân biệt:

- **Bent tube:** một ống liên tục có CLR, tangent và dữ liệu uốn; không biến mỗi bend thành miter joint.
- **Cut-and-weld members:** các member riêng có end cut/miter/butt/weld gap, cut list; không sinh bảng uốn giả cho một member thẳng.

SOLIDWORKS Weldments dùng sketch framework và structural members; Trim/Extend xử lý đầu member với member/body khác. Structure System có primary/secondary members và corner management. Đây là tương ứng chức năng, không khẳng định mini CAD sẽ implement đầy đủ toàn bộ Structure System. Nguồn: [S16 — Weldments, 2026](https://help.solidworks.com/2026/English/SolidWorks/Sldworks/c_Weldments_Overview.htm), [S17 — Trim and Extend, 2025](https://help.solidworks.com/2025/English/SolidWorks/Sldworks/c_Weldments_Trim_and_Extend.htm), [S18 — Structure System, 2025](https://help.solidworks.com/2025/english/SolidWorks/sldworks/c_structure_systems.htm).

### Bước 7 — Nhiều part trong cùng scan context

Chọn active Part để vẽ bracket thứ hai hoặc gusset; các part khác và scan vẫn hiện nhưng được lock làm reference. Mỗi part/body có identity riêng; tham chiếu phải chỉ rõ source, revision, transform và trạng thái valid/stale/broken. Đổi scan hoặc datum không được âm thầm làm part nhảy sang điểm khác.

SOLIDWORKS hỗ trợ tạo part trong assembly và in-context external references giữa component. Với mini CAD có thể bắt đầu bằng workspace nhiều part cố định theo transform, rồi mở rộng mates sau; **đề xuất này không yêu cầu xây full assembly solver trước MVP**. Nguồn: [S19 — Creating a Part in an Assembly, 2025](https://help.solidworks.com/2025/english/Solidworks/sldworks/t_Creating_Part_within_Assembly.htm), [S20 — External References, 2025](https://help.solidworks.com/2025/english/SolidWorks/sldworks/c_External_References.htm?id=7.5.5).

### Bước 8 — Kiểm tra và bàn giao

Kiểm tra part↔scan theo vùng quan tâm, tube OD↔scan envelope, tube↔tube và bracket↔tube. Kiểm tra clearance khác với fit deviation: part mới có khe hở có chủ đích không cần trùng scan. Có thể hiển thị khoảng cách nhỏ nhất, vị trí vi phạm, residual và vùng chưa có coverage. SolidWorks có Interference Detection/Clearance Verification cho assembly và Deviation Analysis cho hình dựng theo mesh. Nguồn: [S21 — Assembly Toolbar, 2026](https://help.solidworks.com/2026/english/SolidWorks/sldworks/r_Assembly_Toolbar.htm?id=2.12.4.1.3), [S22 — Measuring Mesh Deviation, 2025](https://help.solidworks.com/2025/English/SolidWorks/scanto3d/t_measuring_mesh_deviation.htm).

Lưu project có thể chỉnh lại trước, rồi export các CAD part/frame được chọn. Frame cần cut list/BOM có units, material, profile, member length và trạng thái trim đúng; bent tube có thể thêm LRA/YBC theo pipeline đã kiểm chứng riêng. SOLIDWORKS cut list phản ánh structural members và cần cập nhật phù hợp; source không chứng minh công thức cut length của app này đã đúng. Nguồn: [S23 — Weldment Cut List Tables, 2025](https://help.solidworks.com/2025/english/SolidWorks/sldworks/c_Weldment_Cut_Lists.htm?id=13.8.7).

## 5. Hai workflow nghiệm thu ưu tiên

Các số dưới đây là **fixture synthetic đề xuất**, không phải kích thước/dung sai của scan user.

### W1 — Bracket lắp lên vùng scan có hai lỗ

1. Import mesh hoặc cloud có một mặt lắp nghiêng và hai vùng lỗ; xác nhận units mm.
2. Chọn patch mặt lắp → fit plane, xem residual/outliers, chọn chiều normal.
3. Chọn vành từng lỗ → fit tâm/axis; kiểm tra coverage, không suy đường kính từ vài điểm mơ hồ.
4. Tạo offset plane cho khe hở do user đặt; tạo part `Bracket_01` trong cùng context.
5. Project hai datum tâm lỗ vào sketch local; khóa spacing theo reference hoặc chọn nominal spacing với lịch sử rõ ràng.
6. Vẽ outer profile; Extrude thickness; Cut/Hole hai vị trí và slot điều chỉnh nếu cần; thêm fillet/chamfer.
7. Check khoảng cách tới raw scan trên vùng lắp, xác nhận normal/direction và không có unintended body merge.
8. Sửa thickness/spacing, undo/redo, save/reopen/rebuild; export riêng bracket STEP và re-import kiểm dimensions/volume.

Outcome: một CAD part mới editable, giữ references có provenance; không đòi scan gốc thành solid hoặc khớp mọi noise point.

### W2 — Khung ống trong scan không gian lắp đặt

1. Import cùng reference workspace, xác định frame xe/fixture bằng datum floor + longitudinal axis + symmetry plane.
2. Chọn các hardpoint/support region, fit/confirm vị trí; đánh dấu scan occlusion và vùng không được đi ống.
3. Dựng 3D path/centerline với symmetry, endpoints, line/arc tangency và CLR do user/tooling cung cấp.
4. Chọn BentTube hoặc CutWeldMember; đặt OD/wall/profile, tạo nhiều member bằng công cụ legacy đang có.
5. Check clearance của **mặt ngoài tube**, không chỉ khoảng cách từ centerline đến scan; xem section tại vùng hẹp.
6. Detect nodes, chọn header/branch/corner treatment, trim/cope; thêm bracket/gusset bằng workflow W1 và reference tube axis/face.
7. Sửa một hardpoint/datum; các member/phụ kiện phụ thuộc rebuild hoặc báo stale/broken rõ ràng. Kiểm tra mirror/duplicate giữ geometry và identity đúng.
8. Save/reopen/rebuild; export frame/member STEP và cut list. BentTube export bend data riêng với convention đã xác nhận.

Outcome: frame và bracket cùng dùng một reference scan/frame có thể kiểm chứng; không có phép kiểm tự động nào trong phạm vi này suy ra khả năng chịu lực của kết cấu.

## 6. Nhánh vỏ cong tương lai

Khi user cần vỏ ôm scan: section/boundary curves → spline có kiểm soát → Loft/Boundary/Fill surface → Trim/Extend/Knit → Offset/Thicken hoặc Shell → check deviation/thickness. Loft cần profile/guide relationships được xác định; sweep cần profile/path. Chưa đưa toàn bộ nhóm này vào đường găng bracket/frame. Nguồn: [S24a — Lofts, 2025](https://help.solidworks.com/2025/english/SolidWorks/sldworks/c_Lofts_top.htm?id=23.6.28), [S24b — Sweeps, 2025](https://help.solidworks.com/2025/english/SolidWorks/sldworks/HIDD_DVE_FEAT_SWEEP.htm?id=23.6.37), [S24c — Surfaces Toolbar, 2025](https://help.solidworks.com/2025/english/SolidWorks/sldworks/r_Surfaces_Toolbar.htm?id=34aaf47e51c349da9831be316f2f75b2), [S24d — Shells, 2025](https://help.solidworks.com/2025/english/SolidWorks/sldworks/c_Shells_Folder.htm).

Bracket dạng tấm gấp có thể cần Sheet Metal sau này: thickness, bend allowance/table, relief và flat pattern là một subsystem riêng. Không gọi một solid chữ L là sheet-metal part đã có flat pattern. Nguồn: [S24e — Edge Flanges, 2025](https://help.solidworks.com/2025/English/SolidWorks/sldworks/c_edge_flanges.htm).

## 7. Hướng tích hợp kỹ thuật, chưa phải API implementation plan

| Module đề xuất | Trách nhiệm và tái sử dụng |
|---|---|
| ScanAsset/ScanQuery | Raw geometry immutable, unit/transform, LOD/query revision, source IDs; tái dùng VTK loader/viewer/locators |
| ScanSelection/DatumFit | ROI, robust fitting, quality reports; tái dùng PclBridge/SnapPicker/CenterlineExtractor có chọn lọc |
| SectionReference | Mesh section và cloud slab riêng, loop topology, source correspondence |
| SketchFrame/ReferenceBridge | Input/render/wire dùng cùng frame; references tới datum, section, tube và CAD geometry |
| Part/Body/FeatureHistory | Tái dùng existing model/features/solver; rõ body ownership, inputs, final result, failure state |
| Frame adapter | Legacy TubeMember ↔ stable part/body/reference IDs; không viết lại tube builder đang có trước khi có regression |
| Document/Command/Export | Save/reload đủ design intent, transaction undo/redo, export đúng part/body, validation metadata |

VTK 9.3.1 có `vtkPolyDataPlaneCutter` cho plane–polygon cutting; đây là primitive cho mesh section, chưa giải quyết loop stitching hoặc cloud section. OCCT cung cấp modeling algorithms; tài liệu OCAF mô tả data model, persistence, transactions/undo và naming. **Không bắt buộc migrate toàn bộ sang OCAF** để làm MVP: cần đánh giá riêng chi phí so với củng cố model hiện tại. Nguồn: [S30 — VTK 9.3.1 PlaneCutter](https://vtk.org/doc/nightly/release/9.3/html/classvtkPolyDataPlaneCutter.html), [S31 — OCCT OCAF](https://occt3d.com/dev/doc/overview/html/occt_user_guides__ocaf.html), [S32 — OCCT Modeling Algorithms](https://occt3d.com/dev/doc/overview/html/occt_user_guides__modeling_algos.html).

Lưu ý version: URL OCCT 7.9 cũ khi truy cập đã redirect sang tài liệu 8.0.1. Các nguồn S31/S32 chỉ dùng xác nhận khái niệm; API/ABI phải kiểm lại với headers/docs 7.9 trước implementation. Open3D/PCL là nguồn nghiên cứu, không phải dependency đã cài; `PclBridge` hiện thực tế dùng VTK + Eigen.

## 8. Contract độ chính xác phải có trong checklist

Những điểm sau là yêu cầu thiết kế đề xuất, suy ra từ loại dữ liệu và mục tiêu sử dụng; chưa được đo trên scan thật của user.

- Tách scanner uncertainty, alignment error, primitive-fit residual, section/curve approximation, CAD kernel/export error và design clearance. Không lấy tolerance 0.05 mm của nhánh tube STEP làm mặc định chung cho scan.
- Inlier ratio không phải xác suất đúng hoặc sai số đo; cần residual statistics, coverage/spatial extent, sample count và cảnh báo geometry suy biến.
- Point-cloud minimum distance là khoảng cách tới mẫu/fit đã chọn; không chứng minh toàn bộ bề mặt vật lý có clearance, nhất là vùng occluded.
- Dấu inside/outside không có nghĩa chắc chắn trên cloud/open mesh. Chỉ dùng signed clearance nếu representation/orientation/closedness đủ điều kiện; trường hợp khác báo unsigned/unknown.
- Không tự fill scan hole rồi dùng vùng synthetic để xác nhận mặt lắp/va chạm. Phải đánh dấu provenance và coverage.
- Display LOD không được đổi số đo, datum hoặc anchor của raw dataset; đổi source revision làm references stale, không tự ghép vào index mới.
- Chấp nhận/reject một feature phải có output shape validation và thông tin lỗi; preview/failed result không ghi đè model hợp lệ.

## 9. Độ chắc chắn, nguồn và giới hạn nghiên cứu

- Workflow mesh reference, Slicing, Direct Mesh Referencing, reference geometry, in-context parts và Weldments có nguồn chính thức trực tiếp như các link tại từng mục.
- Những module, thứ tự ưu tiên và acceptance trong mini CAD là **synthesis/đề xuất dự án**, không phải feature đã có trong code hoặc ràng buộc do SolidWorks công bố.
- Nghiên cứu dùng web search/open nhiều vòng, không có NotebookLM notebook hoặc Deep Research service riêng được cấu hình. Không lấy blog/SEO/forum làm nguồn kỹ thuật kết luận.
- Một số trang help open trả JS shell; đã dùng phần nội dung do search index trả về. S08 là tài liệu workflow lịch sử; S11/S07 dùng bản 2023/2024 đã ghi rõ. Không xác minh licensing/edition hoặc từng service pack nên không đưa cam kết về các phần đó.
- Không có scan thực của user, scanner spec, mục tiêu dung sai hoặc benchmark performance: chưa chốt thuật toán fitting cuối cùng, ngưỡng hoặc estimate thời gian phát triển.
- Checklist và roadmap đi kèm là bước tiếp theo sau research, cần chốt từng milestone rồi mới implementation.
