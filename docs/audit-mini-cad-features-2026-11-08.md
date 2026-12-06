# Audit feature Mini CAD và khả năng thiết kế theo scan

Ngày: 2026-11-08. Phạm vi user đã xác nhận: **bracket/gá đỡ + khung ống/roll cage**; vỏ cong là tương lai.

Đây là static audit source trong working tree. Không sửa source, không chạy GUI, không fresh build/test. Kết quả mô tả implementation và đường nối UI; chưa phải chứng nhận chức năng hoạt động đúng trên máy hiện tại. Xem [research workflow](research-scan-reference-solidworks-2026-11-08.md) và [checklist triển khai](checklist-mini-cad-scan-design-2026-11-08.md).

## 1. Cách đọc trạng thái

- **Có**: đã quan sát implementation thực trong phạm vi này.
- **Phần**: có một phần, hoặc có giới hạn/nhánh chưa hoàn chỉnh.
- **Stub**: có tên/hàm/nút nhưng không thực hiện chức năng cần thiết.
- **Chưa**: chưa tìm thấy implementation tương ứng sau khi tìm trong `src`, `libs/TubeCAD.Model`, `libs/TubeCAD.Parametric`, UI và test liên quan. Không khẳng định tuyệt đối rằng không tồn tại một thuật toán tương tự ở nơi khác.
- **UI Có**: có đường gọi trong app chính theo source; không có nghĩa đã manual-test.
- **Test Có**: có assertion được gọi trong test source liên quan; không đồng nghĩa fresh test đã pass.

App thực tế: `src/main.cpp` include `app/MainWindow.h`, chạy MainWindow trong `src/app`. MainWindow thứ hai trong `libs/TubeCAD.App` là thư viện, không phải entry point hiện tại. Cấu hình cache được mang từ máy cũ có `TUBECAD_USE_NEW_MODEL=ON`, `TUBECAD_BUILD_NEW_LIBS=ON`, `TUBECAD_USE_SOLVESPACE=ON`; default CMake option vẫn OFF. Không coi các path `E:/DEV_CONTEXT_PROJECTs` hoặc `C:/Users/brand` trong cache là path dùng được trên máy hiện tại.

## 2. Evidence registry

Số dòng dùng để tra tại thời điểm audit; liên kết trỏ đến file trong repo.

| Mã | File và vị trí | Điều đã đọc trực tiếp |
|---|---|---|
| E01 | [main.cpp](../src/main.cpp), 14–33; [CMakeLists.txt](../CMakeLists.txt), 552–600 | Entry point và feature flags |
| E02 | [StlLoader.cpp](../src/core/stl/StlLoader.cpp), 103–186; [StlLoader.h](../src/core/stl/StlLoader.h), 25–40 | STL reader, xử lý mesh, decimation, originalData |
| E03 | [VTKViewerWidget.cpp](../src/viewer/VTKViewerWidget.cpp); [CustomInteractorStyle.cpp](../src/viewer/CustomInteractorStyle.cpp) | Viewer/camera/picking và face selection |
| E04 | [PclBridge.h](../src/core/pcl/PclBridge.h), 3–15; [SnapPicker.cpp](../src/core/pcl/SnapPicker.cpp), 35–150 | Thực chất VTK + Eigen; local region/KD-tree/cylinder RANSAC |
| E05 | [MainWindow.cpp](../src/app/MainWindow.cpp), 2916–3041 | Plane/planar-face selection và tạo sketch |
| E06 | [SketchInteractorStyle.cpp](../src/viewer/SketchInteractorStyle.cpp), 276–359 | Screen → sketch và snap còn Z=0 |
| E07 | [SketchVisualizer.cpp](../src/viewer/SketchVisualizer.cpp), 308, 380–390, 756–788 | Sketch rendering, selection, constraint symbols |
| E08 | [Sketch.cpp](../libs/TubeCAD.Model/src/Sketch/Sketch.cpp), toWire/toFace, khoảng 399–530 | Wire được tạo tại `(x,y,0)` dù có sketch plane |
| E09 | [SketchInteractorStyle.cpp](../src/viewer/SketchInteractorStyle.cpp), 579–643 | Trim xóa nguyên line; Offset TODO |
| E10 | [Sketch.cpp](../libs/TubeCAD.Model/src/Sketch/Sketch.cpp), addSmartDimension/updateDimensionValue; [MainWindow.cpp](../src/app/MainWindow.cpp), 3393–3845 | Constraints, dimensions, SolveSpace wiring |
| E11 | [MainWindow.cpp](../src/app/MainWindow.cpp), 3044–3211 | Extrude UI, các handler stub, close/recompute |
| E12 | [ExtrudeFeature.cpp](../libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp), 76–123 | Normal/custom/symmetric, symmetric chỉ trả prism1 |
| E13 | [Features](../libs/TubeCAD.Model/src/Features); [test_hybrid_cad.cpp](../tests/Integration/test_hybrid_cad.cpp), 245–577 | Core Cut/Revolve/Fillet/Chamfer/Boolean và test |
| E14 | [FeatureTreeWidget.cpp](../src/ui/FeatureTreeWidget.cpp); [FeaturePropertyPanel.cpp](../src/ui/FeaturePropertyPanel.cpp); [MainWindow.cpp](../src/app/MainWindow.cpp), 930–975 | Tree/property panel và signals |
| E15 | [PartDocument.cpp](../libs/TubeCAD.Model/src/Documents/PartDocument.cpp), 75–202, 337–437 | Incomplete persistence/export; recompute; gom shape |
| E16 | [DependencyGraph.cpp](../libs/TubeCAD.Parametric/src/DependencyGraph.cpp); [SketchBasedFeature.cpp](../libs/TubeCAD.Model/src/Features/SketchBasedFeature.cpp) | Dependencies/dirty/recompute order |
| E17 | [ProjectManager.cpp](../src/core/ProjectManager.cpp), 25–175; [MainWindow.cpp](../src/app/MainWindow.cpp), 1037–1090, 1254–1270 | Save tube project và export tube, không lưu CAD Part đầy đủ |
| E18 | [TubeCommands.h](../src/commands/TubeCommands.h); [MainWindow.cpp](../src/app/MainWindow.cpp), 2456–2705 | Undo/redo chủ yếu cho tube/segment |
| E19 | [TubeCenterline.cpp](../src/core/tube/TubeCenterline.cpp); [CenterlinePoint.h](../src/core/tube/CenterlinePoint.h); [PointDragInteractorStyle.cpp](../src/viewer/PointDragInteractorStyle.cpp), 252–269, 399–466 | Anchor triangle/barycentric và edit đường tâm |
| E20 | [RollCageDock.cpp](../src/ui/RollCageDock.cpp), 257–280, 475, 603–639, 941; [RollCageProject.cpp](../src/core/occt/RollCageProject.cpp) | Multi-tube, mirror/duplicate, build/trim/export |
| E21 | [TubeBuilder.cpp](../src/core/occt/TubeBuilder.cpp), 166–489, 511–641; [TubeIntersection.cpp](../src/core/occt/TubeIntersection.cpp) | Build pipe, LRA, STEP, tube boolean |
| E22 | [TubeFeature.cpp](../libs/TubeCAD.Model/src/Features/TubeFeature.cpp), 102–122 | Modular TubeFeature chưa gọi sweep/builder thật |
| E23 | [AssemblyDocument.cpp](../libs/TubeCAD.Model/src/Documents/AssemblyDocument.cpp), 288–328; [AssemblyConstraint.cpp](../libs/TubeCAD.Model/src/Assembly/AssemblyConstraint.cpp) | Component compound có; solver/satisfaction placeholder |
| E24 | [DrawingView.cpp](../libs/TubeCAD.Model/src/Drawing/DrawingView.cpp), 41–44; [DrawingDocument.cpp](../libs/TubeCAD.Model/src/Documents/DrawingDocument.cpp), 156–171; [BOM.cpp](../libs/TubeCAD.Model/src/Drawing/BOM.cpp) | Projection/PDF/DXF/SVG TODO; BOM CSV/HTML có |
| E25 | [test_mainwindow_integration.cpp](../tests/Integration/test_mainwindow_integration.cpp); [test_hybrid_cad.cpp](../tests/Integration/test_hybrid_cad.cpp) | Model tests, không phải test thao tác MainWindow thật |

## 3. Checklist hiện trạng

### A. Scan/reference workspace

| ID | Function tương ứng cần cho workflow | Core | UI | Đã có / chưa đủ | Evidence |
|---|---|---|---|---|---|
| A01 | Import STL mesh | Có | Có | `vtkSTLReader`, async loader, thông báo progress/error | E02, E03 |
| A02 | Import OBJ/PLY mesh | Chưa | Chưa | Chưa tìm thấy loader trong app chính | E02, tìm readers trong src |
| A03 | Import point cloud XYZ/ASC/PCD/PLY points | Chưa | Chưa | Lấy vertex từ STL không thay thế point-cloud import | E02, E04 |
| A04 | X-ray/transparency, camera views, fit | Có | Có | Dùng làm nền tảng xem scan | E03 |
| A05 | Large mesh LOD/decimation | Phần | Có | Có thresholds/decimation; chưa có performance acceptance | E02 |
| A06 | Raw scan độc lập display LOD | Phần | Phần | `originalData` được gán bằng processed result trên đường doLoad | E02 |
| A07 | Units của scan và scale được xác nhận | Chưa | Chưa | STEP unit normalization ở nhánh tube không phải scan STL/XYZ units | E02, E17 |
| A08 | Multi-scan assets, per-asset visibility/lock/transform | Chưa | Chưa | UI STL hiện tại không phải ScanReference workspace nhiều asset | E03, E17 |
| A09 | Scan alignment: datum/3-point/manual transform | Chưa | Chưa | Actor preview offset ở bent STEP không thay thế scan alignment | E03, E17 |
| A10 | ROI/crop/mask chọn vùng đo hoặc fit | Phần | Chưa | PclBridge có radius extraction cho tube; chưa có generic ROI authoring | E04 |
| A11 | Cleanup cloud/outlier/normals có provenance | Phần | Phần | Mesh clean/normals có; cloud cleanup + giữ nguồn chưa có | E02, E04 |
| A12 | Fit cylinder/axis local | Phần | Có, tube | SnapPicker RANSAC có; confidence là inlier ratio, chưa là uncertainty | E04 |
| A13 | Fit plane/circle/hole thành datum tái sử dụng | Phần | Chưa | Có circle fitting trong centerline extraction, chưa phải generic datum feature | E04; CenterlineExtractor |
| A14 | Section scan → polyline/curve/2D sketch | Chưa | Chưa | Chưa thấy generic scan slicing feature | Tìm section/slicing/curve services |
| A15 | Measure/clearance/deviation theo raw scan | Chưa | Chưa | Tube-tube intersection không thay thế scan-to-part clearance | E03, E21 |

### B. Sketch và tham chiếu hình học

| ID | Function | Core | UI | Đã có / chưa đủ | Evidence |
|---|---|---|---|---|---|
| A16 | Line/Circle/Rectangle/Arc | Có | Có | Có công cụ vẽ; cần sửa plane pipeline để dùng tùy ý | E05–E08 |
| A17 | Sketch trên XY/XZ/YZ/mặt phẳng tùy ý | Phần | Phần | Có plane selection; picking/render/wire còn Z=0 | E05–E08 |
| A18 | Sketch trên planar CAD face | Phần | Phần | Có pick face/plane; chưa có face associativity bền, chịu cùng lỗi plane | E05–E08 |
| A19 | Grid/ortho/point snap | Phần | Có | Có; path snap dùng `(x,y,z cố định)` | E06 |
| A20 | Select/multiselect/drag sketch entities | Phần | Phần | Normal selection ưu tiên point; circle/arc hit test chưa có | E07, SketchInteractorStyle |
| A21 | Coincident/H/V/Parallel/Perpendicular/Equal/Fix | Có | Phần | Có handler và solver API; selection hạn chế, symbols chưa đầy đủ | E07, E10 |
| A22 | Distance/Angle/Radius dimensions | Có | Phần | Core và dialog có; chọn circle/arc để dimension còn thiếu | E07, E10 |
| A23 | Smart Dimension + edit value | Phần | Phần | Có constraint-backed dimension/update/solve; cần end-to-end validation | E10 |
| A24 | Constraint status/DOF/diagnostic | Phần | Phần | Có solver/DOF; updateConstraints renderer còn placeholder | E07, E10 |
| A25 | Trim/Extend theo giao điểm | Phần | Phần | Trim hiện xóa nguyên line; chưa phải trim segment tại intersection | E09 |
| A26 | Offset Entities | Stub | Stub | Có tool nhưng handler chưa làm hình học | E09 |
| A27 | Slot/Sketch Fillet/Chamfer/Spline | Chưa | Chưa | Arc không thay thế spline/slot parametric | Tìm class/tools trong src và libs |
| A28 | Convert Entities / Intersection Curve | Chưa | Chưa | Thiếu cầu nối scan/CAD datum → sketch | E05–E10, tìm service tương ứng |
| A29 | Fitted scan section → editable constrained sketch | Chưa | Chưa | Không có pipeline section + fit + residual + reference IDs | A14, A28 |
| A30 | 3D Sketch tổng quát | Phần | Phần | Tube centerline editor có; chưa phải general 3D sketch solver | E19 |
| A31 | Chọn vùng contour/nested loops/open-profile validation | Phần | Phần | isClosed/toWire/toFace có; chưa có contour selection UI và nesting rõ ràng | E08, E11 |

### C. Part modeling

| ID | Function tương ứng SolidWorks | Core | UI | Đã có / chưa đủ | Evidence |
|---|---|---|---|---|---|
| A32 | Extruded Boss/Base, blind | Có | Có | Chọn sketch kín đầu tiên và nhập depth; chưa chọn profile/target chuẩn | E11–E13 |
| A33 | Mid-plane/symmetric extrusion | Phần | Phần | Tạo prism2 nhưng output chỉ prism1; chưa coi là symmetric đúng | E12 |
| A34 | Merge result/new body/feature scope/end conditions | Phần | Chưa | Có standalone shape; thiếu ownership và selected body/profile/end-condition workflow | E11, E15 |
| A35 | Cut Extrude | Có | Stub | BRepAlgoAPI_Cut + core test có; nút chính chỉ ghi status | E11, E13 |
| A36 | Revolved Boss/Base | Có | Stub | Core recompute + test có; UI tạo feature chưa có | E11, E13 |
| A37 | Revolved Cut | Có | Chưa | Core và property editor có; chưa có đường tạo trong app chính | E13, E14 |
| A38 | Fillet | Có | Stub | Core và test có; chưa UI chọn edge/preview/commit | E11, E13 |
| A39 | Chamfer | Có | Stub | Core và test có; chưa UI chọn edge/preview/commit | E11, E13 |
| A40 | Combine Add/Subtract/Common | Có | Chưa | BooleanFeature có; integration test quan sát kiểm Union, không chứng minh đủ mọi case | E13 |
| A41 | Swept Boss/Cut tổng quát | Chưa | Chưa | Legacy tube sweep có; không phải generic profile/path feature | E21, E22 |
| A42 | Loft/Boundary/Surface tools/Thicken | Chưa | Chưa | Để nhánh vỏ cong tương lai; chưa có general feature | Tìm model feature classes |
| A43 | Hole/Counterbore/Countersink/Slot | Chưa | Chưa | Có thể tái dùng CutExtrude/Revolve, chưa có function độc lập và positioning | E13 |
| A44 | Linear/Circular Pattern, Mirror feature/body | Chưa | Chưa | Tube mirror riêng có; chưa phải general feature pattern/mirror | E13, E20 |
| A45 | Rib/Shell/Draft/Sheet Metal | Chưa | Chưa | Không thấy feature tương ứng; sheet metal không bắt buộc cho bracket MVP đầu tiên | Model inventory |

### D. Tube/frame, có thể tái sử dụng nhiều

| ID | Function | Core | UI | Đã có / chưa đủ | Evidence |
|---|---|---|---|---|---|
| A46 | Multi-tube create/edit/list/properties | Có | Có | RollCageDock/TubeListPanel và project model | E19, E20 |
| A47 | Anchor scan, free/fixed points, line/arc centerline | Có | Có | Có cell+barycentric anchor ở memory; cần scan revision/transform persistence | E19 |
| A48 | Tube OD/wall/CLR, build solid pipe | Có | Có | Legacy TubeBuilder/RollCageProject đã gọi OCCT thật | E20, E21 |
| A49 | Duplicate/mirror tube | Có | Có | Đã có RollCageDock/project path; không ghi là chưa có toàn bộ mirror | E20 |
| A50 | Detect nodes/intersections | Có | Có | Core kiểm intersection/proximity; cần fixture expected riêng cho frame | E20, E21 |
| A51 | Tube-tube trim/notch | Có | Có | Có boolean branch/header; chưa general scan clearance/weldment corner feature history | E20, E21 |
| A52 | Tube fitting từ scan | Phần | Có | RANSAC/circle/centerline có; chưa có quality contract scan fitting tổng quát | E04, E19 |
| A53 | Tube nằm trong feature history CAD chung | Stub | Phần | `TubeFeature::executeFromSketch` TODO, FromCenterline chưa gọi builder thật | E22 |
| A54 | Structural member arbitrary profile, groups/corner policy | Phần | Phần | Round tube workflow có; square/custom profile/group rules chưa có | E20–E22 |
| A55 | Bracket/gusset ↔ tube associative | Chưa | Chưa | Chưa có reference bridge CAD Part ↔ legacy TubeMember | E15, E19, E20 |
| A56 | Tube STEP/STL/IGES, LRA, BOM | Phần | Có | Có export functions/UI; BOM cutLength/weight/material/trim states cần đối chiếu expected | E20, E21 |

### E. Lưu trữ, assembly, drawing, kiểm chứng

| ID | Function | Core | UI | Đã có / chưa đủ | Evidence |
|---|---|---|---|---|---|
| A57 | Feature Tree + property editing | Phần | Có | Có; deleteFeatureRequested chưa thấy connect ở MainWindow; chưa history rollback hoàn chỉnh | E14 |
| A58 | Dependency graph/dirty/recompute | Phần | Có | Có; chưa stable geometry IDs, reference repair, transactional failure recovery | E15, E16 |
| A59 | Body ownership và result history | Phần | Phần | updateCombinedShape gom mọi shape feature; chưa loại consumed intermediate results | E15 |
| A60 | Undo/redo CAD edit transaction | Phần | Phần | Tube commands có; sketch/feature mutations chưa đồng loạt đi qua command stack | E18 |
| A61 | Native save/load đầy đủ scan+CAD+frame | Phần | Phần | Tube project có; PartDocument chỉ lưu metadata sketch, restore chủ yếu TubeFeature | E15, E17 |
| A62 | Export CAD Part STEP/STL | Stub | Chưa | PartDocument exports trả false; menu STEP chính gọi TubeBuilder | E15, E17 |
| A63 | Assembly/in-context parts/mates | Phần | Chưa | Component transform/compound có; mate solver TODO, isSatisfied trả true | E23 |
| A64 | Drawing projection/dimensions/PDF/DXF/SVG | Stub | Chưa | View data có; projection và các exporter chưa làm | E24 |
| A65 | BOM general + acceptance tests | Phần | Phần | CSV/HTML có, Excel TODO; test hiện chưa chứng minh UI/scan-to-part workflow | E24, E25 |

## 4. Những phát hiện phải xử lý trước khi thêm nhiều feature

Đây là kết luận từ đọc source, cần test tái hiện trước khi fix. Không coi dự đoán runtime là bug đã được chạy chứng minh.

1. **Frame sketch chưa nhất quán, P0.** `screenToSketch` giao với Z=0; renderer dựng actor theo x/y và fixed z; `Sketch::toWire` tạo edge/circle/arc trên XY trong khi `toFace` gắn gp_Pln khác. Chọn đúng mặt phẳng ở dialog chưa bảo đảm geometry nằm trên mặt đó. Cần một plane frame có origin/u/v/n dùng chung cho input, render, snap, wire và export.
2. **Raw/display scan lẫn nhau, P0.** `result.originalData = result.data` sau decimation. Fit/đo/anchor không được mặc nhiên tin cờ full-resolution. Cần raw immutable + display LOD + mapping/source revision; test đo cùng asset ở các LOD cho cùng kết quả trong budget.
3. **Result ownership, P0.** `PartDocument::updateCombinedShape` gom cả base và result của feature phụ thuộc. Với base → cut, nguy cơ base cũ vẫn còn trong output. Cần final body result/consumed inputs rõ ràng, test thể tích + số solid + geometry sau save/reload/export.
4. **Symmetric Extrude chưa trả đủ hình, P0 cho option này.** Source tạo hai prism nhưng chỉ dùng prism1. Hoặc hoàn thiện, hoặc chưa bật option cho user cho tới khi có acceptance.
5. **Persistence chưa đáp ứng CAD edit, P0.** Không đủ sketch entities/constraints/plane frame/feature parameters/dependencies để reopen-edit-rebuild. Save thành công của tube project chưa chứng minh CAD Part được lưu.
6. **Feature menu có stub, P0/P1.** Nút Cut/Revolve/Fillet/Chamfer cần chọn inputs, preview, validation, commit/cancel; không tính hoàn thành từ việc có QAction hoặc property editor.
7. **Reference liên quan scan chưa bền, P0/P1.** Triangle index + barycentric là nền tảng tốt nhưng phải gắn asset ID/revision/transform. Decimate/reload không được âm thầm trỏ sang triangle khác; point cloud anchor cần point/fit provenance khác triangle anchor.
8. **Độ mạnh test chưa đủ, P0 QA.** `test_mainwindow_integration.cpp` không tạo MainWindow thật, chỉ test PartDocument/Sketch/Extrude. Nhiều kiểm tra dùng `assert`; file project MSVC đang lưu trong build có `NDEBUG` ở Release (`build/tests/test_mainwindow_integration.vcxproj`, 169–176), nên các assertion đó bị vô hiệu theo cấu hình này. Đây là bằng chứng cấu hình lưu trên disk, không phải fresh build. Cần check còn hiệu lực và workflow tests có outcome hình học độc lập.

## 5. Kiểm chứng đã và chưa thực hiện trong lượt audit

- Đã đọc entry point, build options/cache, source implementation, UI signal/slots, model, test source và các checkpoint.
- Đã tìm class/tool/service cho các feature nêu là chưa thấy; không dùng nhãn COMPLETED cũ làm bằng chứng runtime.
- Không fresh build/test: `cmake`, `ctest`, `git`, `python` không được tìm thấy trên PATH bằng Get-Command trong shell hiện tại; cache còn path máy cũ. Không thay môi trường hoặc cài dependency trong task research.
- Có binary test từ tháng 9 trong build; không chạy binary cũ rồi quy kết cho working tree hiện tại.
- Không khẳng định toàn bộ CAD hoặc 33/33 test hiện pass. Không thử workflow trên scan thực của user vì chưa có fixture đó.

## 6. Kết luận audit phục vụ ưu tiên

Tái sử dụng tốt nhất: viewer/STL, VTK+Eigen spatial search/local tube fitting, Sketch/SolveSpace, OCCT modeling classes và legacy RollCageProject. Cần hoàn thiện cầu nối scan reference → datum/section → sketch → CAD part/frame, cùng persistence, body ownership và QA. General assembly solver, full sheet metal và freeform surfacing có thể làm sau khi hai workflow ưu tiên đạt acceptance.
