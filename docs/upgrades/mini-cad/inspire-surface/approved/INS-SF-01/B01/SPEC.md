# INS-SF-01 / B01 — Shell 17 Nút (Q1), Sidebar 5 Folder, Smart Scan ROI & Auto-Quad Wrap

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-ribbon-17btn-smart-roi-light, v2-auto-quad-wrap-convert-dark
- functions: F01, F02, F03, F04, F05, F06
- data: D01, D02, D03, D04
- navigation: N01, N02
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SF-01-B01: duyệt

## Functions

### F01 — Ribbon Tab #7 Surface / Sub-D (17 Nút 3 Tầng CommandManagerBarV2 · Q1)

- disposition: ADAPT_INTENTIONAL
- upgrade_source: Desktop UI Shell v2.1 CommandManagerBarV2 (Q1) + Plasticity Pareto 80/20 (PP-10)
- rule: Đặt Tab #7 "Surface / Sub-D" (ModernDomainTab::SurfaceSubD = 3, giữ cứng SheetMetal == 2) với đúng 17 nút trong 5 cụm tuyến tính (Start & Scan | Sub-D Model | Shape & Guide | Fit & Thicken | Solid & Panels): 6 Hero + 3 SplitHero + 8 CompactStack, tổng bề rộng 1,026 px <= 1,366 px (dư 340 px), 17 SVG vector duy nhất, 0 emoji, 0 lỗi double "▾ ▾" trên SplitHero, tách riêng Hero #17 Fairing Boss cho UC2.
- source: R100/R101 tr.6-16, 35-36, 83-90, 98 + SPEC_SURFACE_SUBD_INSPIRE §2.2 & §4.1 (Q1)
- trigger: Click Tab "Surface / Sub-D" trên dải đáy CommandManagerBarV2 hoặc tìm lệnh surf.* qua Command Finder [S].
- preconditions: Tài liệu Part đang mở.
- data_effect: Chuyển m_toolStack sang trang Surface / Sub-D, phát QAbstractButton::toggled chuẩn UIA, cập nhật ngữ cảnh Enable/Disable giữa Idle3D và SubDEditMode.
- cancel_or_failure: Esc đóng menu flyout SplitHero nếu đang mở mà không rời tab hay xóa selection.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-ribbon-17btn-smart-roi-light","v2-auto-quad-wrap-convert-dark"]
- step_by_step_workflow: ["1. Click Tab \"Surface / Sub-D\" ở dải đáy CommandManagerBarV2 (hoặc nhấn [S] gõ lệnh surf.*).","2. Ribbon hiển thị đủ 5 cụm 17 nút (17 SVG riêng biệt) mà không làm mất selection đang có trên Viewport/Sidebar.","3. Ngoài SubDEditMode (Idle3D): các lệnh tạo & B-Rep hậu kỳ sáng; trong SubDEditMode: nút #1 đổi thành teal Finish ▾ trên cả mainBtn và arrowBtn, nhóm 2-4 sáng.","4. Click nửa trên SplitHero chạy lệnh chính; click nửa dưới ▾ mở QMenu lệnh con (Convert Settings / Offset Wrap / Split Panels).","5. Nhấn Esc đóng flyout an toàn hoặc [S] gọi locateAndFlashCommand() định vị nút trong 1.4 s."]
- behavior_contract: {"affordances":"17 file SVG riêng biệt (0 emoji, 0 double \"▾ ▾\"), viền active #0696D7/#38BDF8, nút #1 chuyển teal #0D9488/#2DD4BF trên cả m_subDMainBtn và m_subDArrowBtn khi setSubDModeActive(true).","edge_cases":"Cấm chứa \"▾\" trong spec.label của SplitHero (CommandManagerBarV2.cpp:277 tự nối \"\\u25BE\"); giữ pass-through IME tiếng Việt trong [S]; không cắt chữ ở 1366x768.","lifecycle":"Desktop UI Shell (Web Lite tái dùng 100% kernel L1/L2 WASM); 0 QUndoCommand khi đổi tab; ghi nhớ m_prevNonSurfaceTab; hỗ trợ UIA toggled và [S] gồm 6 mục Wave 2.","math_protocol":"Layer 4 UI Shell thuần; kiểm toán pixel theo CommandManagerBarV2.cpp:50,61,169-184 (16+52+256+240+195+127+140 = 1,026 px <= 1,366 px); giữ MainWindow.cpp == 380 dòng.","parameters_defaults":"kDomainTabCount = 7 (SurfaceSubD = 3, giữ SheetMetal == 2); 17 nút = 6 Hero (56x64) + 3 SplitHero (main 56x40 + arrow 22) + 8 CompactStack (h=19, max 3/cột); tổng rộng 1,026 px <= 1,366 px.","selection_sync":"Chuyển Tab không xóa selection trong DualZoneSidebarPanel, 3D Viewport hay UniversalMeasure; đồng bộ setActionChecked 2 chiều với State Machine."}
- benchmark_ids: ["GB-SF-UI-01","GB-SF-UI-02"]

### F02 — DualZone Sidebar SurfaceBodies (Folder #5), Keep-Out Shield & Header Sub-D Pill

- disposition: ADAPT_INTENTIONAL
- upgrade_source: TubeCAD DualZoneSidebarPanel + ModernHeaderBar (SPEC_DESKTOP_UI_V2)
- rule: Mở rộng DualZoneSidebarPanel (kFolderCount: 4→5) thêm folder SurfaceBodies = 4 tách bạch mặt hở BodyKind::SurfaceShell khỏi SolidBodies; thêm cột #3 Keep-Out Shield (kColEntityKeepOut = 3, kKeepOutRole = Qt::UserRole + 6) 1-click trên Scans, SolidBodies, TubeCutList; hiển thị Header Context Pill "Editing SubD1 · N Quads" và hỗ trợ lọc :surf, :keepout, :clamped.
- source: R101 tr.32, 94-96 & R104 tr.59 (Selection Set Manager / Boundary) + SPEC_SURFACE_SUBD_INSPIRE §4.1 F02
- trigger: Tự động đồng bộ khi có SurfaceShell / SubDSurfaceFeature; click Keep-Out Shield cột #3 hoặc gõ :surf/:keepout/:clamped.
- preconditions: Tài liệu Part đang mở.
- data_effect: Cập nhật BodyRegistry view, bật/tắt KeepOutRefs nạp vào Unified Keep-Out BVH (< 5 ms), cập nhật ModernHeaderBar::setSubDContext live.
- cancel_or_failure: Khóa ẩn icon Keep-Out Shield trên chính SubD đang chỉnh sửa để cấm tự tham chiếu vòng.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-ribbon-17btn-smart-roi-light","v2-auto-quad-wrap-convert-dark"]
- step_by_step_workflow: ["1. Zone A (Feature History) hiển thị SubDSurfaceFeature, SurfaceTrimFeature, SplitPanelsFeature, FairingBoss kèm huy hiệu số học (506q, 4 Panels, Safe) và Sketch con lồng nhau.","2. Zone B (Entities & Cut-List) hiển thị đủ 5 accordion folder (Scans, Solid Bodies, Sheet-Metal Bodies, Tube Cut-List, Surface Bodies) với 3 cột icon Eye / Lock / Keep-Out Shield.","3. Click biểu tượng Keep-Out Shield ở cột #3 của Scan/Engine/Tube → đổi màu cam-đỏ và nạp ngay vào Unified Keep-Out BVH (< 5 ms).","4. Khi vào SubDEditMode, ModernHeaderBar bật pill màu teal \"Editing SubD1 · 506 Quads\" cập nhật live theo số quad.","5. Gõ :surf, :keepout, :clamped vào ô lọc hoặc Double-Click SubDSurfaceFeature để Rollback về k-1 và chỉnh sửa."]
- behavior_contract: {"affordances":"Keep-Out Shield xám (OFF) -> cam/đỏ #EA580C (ON); Header Sub-D Pill #CCFBF1/#0F766E (Photo Booth) và #134E4A/#5EEAD4 (Dark Sky); DFM Pill gọn 1 dòng.","edge_cases":"Cấm đánh dấu Keep-Out lên chính SubD đang mở; tên dài tự elide mượt ở 1366x768 không che 3 cột icon Eye/Lock/Shield.","lifecycle":"Lưu KeepOutRefs trong .tcproj v3 (Desktop + WASM); bật/tắt Shield ghi 1 QUndoCommand nhẹ; tương thích hoàn toàn Rollback Bar hổ phách.","math_protocol":"Layer 4 đọc O(1) từ BodyRegistry (BodyKind::SurfaceShell vs Solid), KeepOutClearanceEngine và SubDSurfaceFeature::cageStats(); 0 recompute B-Rep khi filter.","parameters_defaults":"kFolderCount = 5 (Scans=0, SolidBodies=1, SheetMetalBodies=2, TubeCutList=3, SurfaceBodies=4); 4 cột (Name, Eye, Lock, Keep-Out Shield); filter prefix :surf, :keepout, :clamped, :panel.","selection_sync":"Đồng bộ 3 chiều Tree Zone A/B <-> 3D Viewport <-> Selection Breadcrumb & bảng panelUid; bật/tắt Keep-Out Shield đồng bộ ngay vào Card Keep-Out Guard."}
- benchmark_ids: ["GB-SF-UI-01","GB-SF-11"]

### F03 — Sub-D / Finish / Cancel Session Lifecycle & Convert Settings Popover

- disposition: UPGRADE
- upgrade_source: UP-SF-08 (Direct C² Packing −70% + Bfr G¹ + 4-pole Bézier + Local vs Atomic Undo)
- rule: Nút SplitHero #1 chuyển đồng bộ icon + text trên cả mainBtn và arrowBtn giữa Sub-D ▾ và Finish ▾; tách Local Cage Undo Stack (100 bước trong SubDEditMode) khỏi 1 Atomic QUndoCommand khi Finish; popover Convert Settings cấu hình Packing (Normal Direct C² / 1-to-1), iso (2/3), Bfr G¹ Refine, Keep Open Shell (BodyKind::SurfaceShell) và Cancel Sub-D có xác nhận.
- source: R101 tr.14-16, 90, 99 (Accept/Cancel/Convert Modes/Show Ref Mesh) + SPEC_SURFACE_SUBD_INSPIRE §4.1 F03
- trigger: Click nút SplitHero #1 (Sub-D / Finish) hoặc Double-Click SubDSurfaceFeature trên Feature History.
- preconditions: Tài liệu Part đang mở; Finish yêu cầu cage không rỗng và qua SubDCage::validate().
- data_effect: Vào SubDEditMode (tắt Instant3D & FoldSimBar, bật LIFO filter + SurfaceInspectionStrip); Finish đẩy Copy-on-Write vào AsyncBRepConvert -> 1 Atomic QUndoCommand.
- cancel_or_failure: Cancel Sub-D hỏi xác nhận nếu có thay đổi chưa lưu; Esc nhiều lần tuyệt đối không thoát ngầm SubDEditMode.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-auto-quad-wrap-convert-dark"]
- step_by_step_workflow: ["1. Ở Idle3D, click Sub-D (hoặc Double-Click SubDSurfaceFeature thứ k để Rollback trực quan về k-1).","2. Tự động tắt Instant3D & SheetMetalFoldSimBar, bật SurfaceSubDEventFilter LIFO, hiện SurfaceInspectionStrip, bật Header Pill và đổi nút #1 thành teal Finish ▾.","3. Click mũi tên ▾ mở Convert Settings: Normal Direct C² (mặc định), iso=2, Bfr G¹ ON, 4-Pole RemoveKnot ON, Keep Open Shell, Show Ref. Scan.","4. Click ✓ Finish chạy kiểm nhanh <20 ms -> AsyncBRepConvert -> commit 1 Atomic QUndoCommand + tái tính k+1..N; hoặc ✕ Cancel Sub-D có xác nhận.","5. Nhấn Esc nhiều lần trong SubDEditMode không bao giờ thoát ngầm làm mất công chỉnh sửa."]
- behavior_contract: {"affordances":"Nút SplitHero #1 chuyển màu teal trên cả mainBtn (sf_subd_finish) và arrowBtn (Finish ▾); popover Convert Settings sắc nét Dual-Theme.","edge_cases":"Cage rỗng bấm Finish không tạo feature mồ côi; tự cắt chặn bằng ERR_SUBD_SELF_INTERSECT; Cancel giữa convert nền hủy qua generationId++ (INFO_CONVERT_CANCELLED).","lifecycle":"2 tầng Undo: Local Cage Undo (<5 ms, 100 bước) và 1 Atomic Doc QUndoCommand khi Finish; lưu ConvertSettings trong .tcproj v3 + TubeScript subd_convert.","math_protocol":"Direct C² Boehm Packing giảm 62-72% faces (đã đo PG1: 3,080f −70.15%, maxDev 0.0106 mm, meanEvG1 0.139°, 0 6-pole STEP); WASM khóa iso=2 & cảnh báo >500q.","parameters_defaults":"packingMode = Normal (Normal|OneToOne), maxIsolationLevel = 2 (2|3), enableBfrG1Refinement = true, targetEvG1Deg = 0.5°, sewingTol = 1e-3 mm, keepOpenShell = false, showRefScanAfterConvert = true.","selection_sync":"Double-Click feature tự mở đúng ngữ cảnh; tạo mới khi chưa có cage sáng gợi ý Create / ROI / Auto-Quad; Finish xong tự chọn lại feature mới."}
- benchmark_ids: ["GB-SF-03","GB-SF-11","GB-SF-12","GB-SF-NEG-06"]

### F04 — Create Primitives (Plane / Box / Cyl / Sub-D Loft / Offset Wrap +12 mm)

- disposition: UPGRADE
- upgrade_source: UP-SF-09 (TubeCAD Offset Wrap +12 mm quanh Keep-Out cho UC2/UC3)
- rule: SplitHero #2 Create ▾: Main mở Plane Sheet; Flyout chứa Box, Cylinder, Sub-D Loft (>=2 Sketch 2D/3D có chỉnh seam chống xoắn) và nâng cấp độc quyền Offset Wrap +12 mm tự động bọc vỏ Sub-D cách đều +12 mm quanh toàn bộ nhóm Keep-Out (Khung ống + Máy + Phuộc/Thân xe) trong < 300 ms.
- source: R101 tr.6-10 (Create Primitives & Create From Sketch) + SPEC_SURFACE_SUBD_INSPIRE §4.1 F04 (UP-SF-09)
- trigger: Click Create (Plane Sheet) hoặc mở flyout Create ▾ chọn Box / Cylinder / Sub-D Loft / Offset Wrap +12 mm.
- preconditions: Sub-D Loft yêu cầu >= 2 Sketch cùng loại (đều kín hoặc đều hở); Offset Wrap yêu cầu >= 1 Keep-Out ref.
- data_effect: Tạo SubDCage khởi tạo (100% quad, validate()==true) và tự chuyển thẳng vào SubDEditIdle.
- cancel_or_failure: Esc / Cancel hủy preview sạch; Loft sai loại chặn ERR_LOFT_OPEN_OR_MISMATCH; từ chối kích thước <=0/NaN.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-ribbon-17btn-smart-roi-light"]
- step_by_step_workflow: ["1. Click Create (Plane Sheet) hoặc mũi tên ▾ chọn Box, Cylinder, Sub-D Loft, hay Offset Wrap +12 mm.","2. Chọn tham chiếu: mặt đặt (Plane/Box/Cyl), >=2 Sketch theo thứ tự có mũi tên đảo seam (Loft), hoặc tự nạp nhóm Keep-Out Shield (Offset Wrap +12 mm).","3. Xem trước sống <16 ms cả Control Cage cyan lẫn Smooth Limit bán trong suốt (Offset Wrap hiện MinClr = +12.0 mm).","4. Nhấn Enter / ✓ Apply chốt cage và nhảy thẳng vào SubDEditIdle (Edit Cage sẵn sàng); Esc hủy sạch."]
- behavior_contract: {"affordances":"Cage cyan + mũi tên kéo kích thước màu hổ phách + seam line xanh lá (Loft) + nhãn MinClr (Offset Wrap).","edge_cases":"Trộn Sketch kín + hở hoặc <2 Sketch -> ERR_LOFT_OPEN_OR_MISMATCH chỉ rõ tên Sketch; Offset Wrap chưa có Keep-Out -> nhắc bật Shield, 0 cage rỗng.","lifecycle":"Lưu recipe trong SubDSurfaceFeature (.tcproj v3), 1 QUndoCommand, đồng bộ TubeScript (subd_plane/box/cyl/loft/offset_wrap) trên Desktop & WASM.","math_protocol":"Layer 1 SubDCage primitives + SubDPrimitivesExt::buildLoft/buildOffsetWrap (BVH normal push); validate()==true, 100% quad, nonManifold==0, dựng <300 ms.","parameters_defaults":"Plane 200x120 (6x4); Box 100³ (2x2x2); Cyl R50x120 (8x4); Loft uSpans=12, vSpans=2; Offset Wrap offsetMm=12.0 [2..80], targetQuads=120, coverage=HalfSymmetry|FullWrap|TopHood.","selection_sync":"Pre-select >=2 Sketch tự điền Loft chips (có ↑/↓ đảo thứ tự); Pre-select Keep-Out refs tự nạp Offset Wrap."}
- benchmark_ids: ["GB-SF-06","GB-SF-09","GB-SF-12"]

### F05 — Smart Scan ROI (Box / Lasso / Plane / Curved Wand + Fill Pinholes vs Keep Holes)

- disposition: UPGRADE
- upgrade_source: UP-SF-01 (Geomagic Design X Poly-Lasso/Curved Flood + TubeCAD Zero-Copy ImmutableRawMesh)
- rule: Vận hành zero-copy trên ImmutableRawMesh + ScanBvh (7.33M tris, 0.005 ms/ray); hỗ trợ 4 mode (Box | Lasso | Plane Cut | Curved Wand với planarityTol = ∞ khắc phục giới hạn 1.5 mm cũ); tự vá lỗ kim <= 30 cạnh (Fill Pinholes) tách rạch ròi khỏi Keep Selected Holes (khóa viền cam lỗ bắt ốc chống tụt khi Shrink Wrap).
- source: R101 tr.87, 91-102 (RE Prepare Mesh) + SPEC_SURFACE_SUBD_INSPIRE §4.1 F05 (UP-SF-01, RT-03, RT-07)
- trigger: Click Smart Scan ROI trên nhóm Start & Scan (hoặc từ Auto-Quad khi chưa có ROI).
- preconditions: Tài liệu có >= 1 lưới STL/OBJ Scan.
- data_effect: Tạo CleanTriMesh ROI + interiorHoleRimPoints lưu gọn thành RoiSpec không sao chép toàn lưới 7M tris.
- cancel_or_failure: Esc nấc 1 xóa nét Lasso đang vẽ, nấc 2 thoát Card không chạm ImmutableRawMesh; ROI 0 tam giác -> ERR_ROI_EMPTY_OR_DEGENERATE.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-ribbon-17btn-smart-roi-light"]
- step_by_step_workflow: ["1. Click Smart Scan ROI và chọn lưới Scan đích (vd PG1_aligned.stl 7.33M tris — hiện INFO_SCAN_LOD_ACTIVE).","2. Chọn 1 trong 4 chế độ trên Card: Box, Lasso (Anti-Bleed Front-Only ON), Plane Cut, hoặc Curved Wand (stepAngle 18°, planarityTol = ∞).","3. Hệ thống dọn mảnh rời/pinch (<0.7 s), tự vá lỗ kim <=30 cạnh (chấm xanh) và khoanh viền cam quanh các lỗ bắt ốc lớn hơn.","4. Click trực tiếp lên vòng cam trên Viewport để đổi Keep Hole (khóa chống tụt Shrink Wrap) <-> Bridge/Fill.","5. Nhấn ✓ Apply ROI hoặc nút 1-click \"Apply & Auto-Quad Wrap →\" nhảy thẳng sang F06."]
- behavior_contract: {"affordances":"Vùng chọn xanh ngọc #0D9488/#2DD4BF, ngoài ROI mờ xám, vòng Kept Holes viền cam đậm + nhãn Ø mm, lỗ kim vá chấm xanh, badge INFO_SCAN_LOD_ACTIVE.","edge_cases":"ROI 0 tam giác -> ERR_ROI_EMPTY_OR_DEGENERATE; không bao giờ copy toàn lưới 10M tris (RT-07); phát INFO_HOLES_PRESERVED bảo vệ lỗ thật (RT-03).","lifecycle":"Lưu RoiSpec (không nhúng lại 7M tris) trong .tcproj v3, sửa lại phi phá hủy, 1 QUndoCommand, biên dịch sạch Desktop + WASM (4.6 ms).","math_protocol":"Layer 1 ScanSmartRoiOps + ScanRoiMeshCleaner trên ImmutableRawMesh+ScanBvh (đo PG1: 64,162 tris sạch trong 689 ms, nonManifold==0, pinch==0); CurvedSurfaceFlood BFS arccos(na·nb)<=θ, planarityTol=∞.","parameters_defaults":"mode=Lasso (Box|Lasso|PlaneCut|CurvedWand), curvedWandStepAngleDeg=18.0°, antiBleedFrontOnly=true, weldTol=1e-4 mm, fillPinholes=true, maxPinholeBoundaryEdges=30, sharpCreaseAngleDeg=35.0°.","selection_sync":"Chỉ mở ScanMeshTriangle (T5), khóa B-Rep/Datum; cập nhật node ROI_1 (64,162 tris · 3 Kept Holes) dưới Scans trên Sidebar."}
- benchmark_ids: ["GB-SF-01"]

### F06 — Guided Auto-Quad Wrap (100% Pure Quad, Lọc Crease ±1.8 mm, Scale Calibration)

- disposition: UPGRADE
- upgrade_source: UP-SF-02 (Rhino 8 QuadRemesh + InstantMeshesAdapter Multi-Scale Filter ±1.8 mm & 1-Step Calibration)
- rule: Bọc tự động lưới 100% Pure Quad (Target 100..1,200 quads, mặc định 500, < 1.7 s) trên Scan ROI (cả open shell) bằng InstantMeshesAdapter nội tại; lọc góc nhị diện đa tỷ lệ ±1.8 mm trên scan gốc (giảm 88→7 crease giả trên PG1) + 1-step scale calibration + Reference Mesh Push Back tự động chống Z-fighting.
- source: R101 tr.108 (Quad Wrap) + SPEC_SURFACE_SUBD_INSPIRE §4.1 F06 (UP-SF-02)
- trigger: Click Auto-Quad Wrap trên nhóm Start & Scan hoặc nút "Apply & Auto-Quad Wrap →" từ Smart Scan ROI.
- preconditions: Có Active Scan ROI hợp lệ (hoặc scan nhỏ < 300k tris).
- data_effect: Sinh SubDCage 100% quad (nonManifold==0, pinch==0, doublets==0) và chuyển thẳng vào SubDEditIdle.
- cancel_or_failure: Esc quay lại ScanRoiPick; Cancel hủy gọn worker; ROI rỗng chặn bằng ERR_ROI_EMPTY_OR_DEGENERATE.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-auto-quad-wrap-convert-dark"]
- step_by_step_workflow: ["1. Click Auto-Quad Wrap (tự liên kết với Active Scan ROI PG1_ROI_A).","2. Chỉnh Target Quads (100..1,200, default 500; WASM cap cảnh báo >500), Crease Sensitivity (35°), bật Multi-Scale Scan Filter (±1.8 mm), Link ICP Symmetry, Auto-Run L0 Shrink Wrap.","3. Xem preview lưới quad trong 0.8–1.7 s với Reference Mesh Push Back ON, cạnh crease thật tô đỏ (88→7), vòng lỗ giữ lại viền cam, thống kê 506 Quads · 100% Pure Quad · 0 Non-Manifold.","4. Nhấn Enter / ✓ Apply nạp SubDCage vào SubDSurfaceFeature và tự mở Edit Cage trong SubDEditIdle."]
- behavior_contract: {"affordances":"Lưới quad cyan trên nền scan PushBack, đường crease thật tô đỏ đậm, lỗ giữ cam, spinner + nút Cancel, thanh chỉ số live.","edge_cases":"ROI rỗng -> ERR_ROI_EMPTY_OR_DEGENERATE; đóng vai trò Auto-First chống ngợp cho kỹ sư cơ khí mới (RT-06); khử crease giả trên mặt bo trơn R>=12 mm có gai nhiễu.","lifecycle":"Lưu QuadRecipe deterministic trong .tcproj v3, 1 QUndoCommand, chạy đồng nhất Desktop (oneTBB) & WASM (tbb_wasm_shim.h, 0 thread).","math_protocol":"Layer 1 InstantMeshesAdapter (targetFaces/4 -> 100% quad), lọc nhị diện ±1.4..1.8 mm tại t=0.25/0.50/0.75, tách pinch/doublet, 1-step scale calibration (scale*sqrt(F/target) khi F<0.7*target); <2.5 s (đo PG1 0.93–1.66 s).","parameters_defaults":"targetFaces=500 [100..1200] (WASM cap 500), creaseAngleDeg=35.0° [20..60], pureQuad=true, alignToBoundaries=true, deterministic=true, minCreaseChainEdges=3, pruneShortCreaseSpurs=true.","selection_sync":"Tự gắn chip ROI nguồn (PG1_ROI_A · 64,162 tris); Apply tạo/cập nhật SubDSurfaceFeature trên Feature History."}
- benchmark_ids: ["GB-SF-01","GB-SF-12"]


## Data

### D01 — SurfaceRibbon17Spec

- meaning: Cấu hình 17 nút 3 cấp trên CommandManagerBarV2 Tab #7 (SurfaceSubD=3, giữ SheetMetal==2, rộng 1,026 px)
- source: TubeCAD.UI::SurfaceRibbonSpecs
- units: px / enum
- direction: read
- validity: 17 unique SVGs, 0 double arrow, width <= 1366

### D02 — SmartScanRoiSpec

- meaning: Vùng ROI zero-copy trên ImmutableRawMesh (mode, stepAngle, fillPinholes<=30, keepHoleLoopIds, interiorHoleRimPoints)
- source: TubeCAD.SubDCore::ScanSmartRoiOps
- units: mm / deg / tris
- direction: read/write
- validity: triangles > 0, nonManifold == 0

### D03 — AutoQuadWrapRecipe

- meaning: Tham số dựng quad tất định (targetFaces, creaseAngleDeg, multiScale±1.8mm, scaleCalib, icpSymmetry)
- source: TubeCAD.SubDCore::InstantMeshesAdapter
- units: quads / deg / mm
- direction: read/write
- validity: quadRatio == 100%, 100 <= target <= 1200

### D04 — ConvertSettingsSpec

- meaning: Tham số chuyển đổi Sub-D -> B-Rep (Normal Direct C² vs 1-to-1, iso=2/3, Bfr G¹, keepOpenShell)
- source: TubeCAD.SurfaceBRep::OcctPatchBridge
- units: mm / deg / enum
- direction: read/write
- validity: iso in {2,3}, sewingTol > 0


## Navigation

### N01 — Tab #7 Surface / Sub-D -> Smart Scan ROI -> Auto-Quad -> SubDEditMode

- rule: Chuyển chuỗi UC1 liên hoàn 1-click: Smart Scan ROI ("Apply & Auto-Quad ->") -> Auto-Quad Wrap (Enter) -> SubDEditIdle (Edit Cage).
- destination: SubDEditMode (Edit Cage)
- return_context: Idle3D / Surface Tab
- cancel: Esc backs up 1 step cleanly

### N02 — Sidebar Double-Click SubDSurfaceFeature -> Rollback k-1 -> SubDEditMode

- rule: Double-Click node SubDSurfaceFeature trên Zone A Rollback trực quan về k-1 và mở SubDEditMode với nút #1 teal Finish ▾.
- destination: SubDEditMode (Edit Existing)
- return_context: Idle3D + Recompute k+1..N
- cancel: Cancel Sub-D with Discard confirm


## Acceptance

### AC01 — 

- rule: Tab #7 hiển thị chính xác 17 nút (6 Hero + 3 SplitHero + 8 CompactStack), 17/17 SVG duy nhất, 0 emoji, 0 double "▾ ▾", rộng 1,026 px <= 1,366 px trên cả Photo Booth & Dark Sky.
- expected: Khớp 1:1 ảnh INS-SF-01, MainWindow.cpp == 380, SheetMetal == 2 bất biến.

### AC02 — 

- rule: DualZoneSidebarPanel hiển thị đủ 5 folder (gồm SurfaceBodies = 4) + cột Keep-Out Shield + Header Sub-D Pill.
- expected: 0 cắt chữ/elide đè icon ở 1366x768.

### AC03 — 

- rule: Smart Scan ROI (Curved Wand planarityTol=∞ + Keep Holes) -> Auto-Quad Wrap đạt 100% pure quad, 0 non-manifold, < 2.5 s, khử >=85% crease giả trên PG1.
- expected: Đạt GB-SF-01 và GB-SF-12.


## Open dependencies

- PENDING USER REVIEW (chưa freeze B01): Mời kiểm duyệt bố cục 17 nút Tab #7 (Q1), 5 folder Sidebar + Keep-Out Shield, Card Smart Scan ROI, Flyout Create ▾ (Offset Wrap +12 mm), Card Auto-Quad Wrap và Popover Convert Settings trên cả 2 theme Photo Booth & Dark Sky.

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
