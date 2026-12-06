# INS-SF-03 / B01 — Keep-Out & 4 Wheel Arch (Q4), Shrink Wrap, Inspection Strip & LIFO

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-keepout-wheelarch-pushout-light, v2-shrinkwrap-heatmap-zebra-draft-dark
- functions: F01, F02, F03, F04
- data: D01, D02, D03
- navigation: N01
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SF-03-B01: duyệt

## Functions

### F01 — Keep-Out Guard, 4 Wheel Arch Envelopes (Q4) & Auto Push-Out

- disposition: UPGRADE
- upgrade_source: UP-SF-09 (Automotive Packaging Clearance Envelope + TubeCAD Unified Keep-Out ScanBvh + Q4 Wave 1)
- rule: Gom STL Scan + TubeFrame + SolidBody đang bật Keep-Out Shield và bộ sinh tham số 4 Wheel Arch Envelopes (Q4, <15 ms: OD, W, Bump, Rebound, Steer ±35°) vào Unified Keep-Out BVH (<5 ms); phát sáng đỏ-cam [K] nơi c_eff = dist - t < minClearance (10 mm); cung cấp 1-click Auto Push-Out giải ngược stencil đẩy vỏ ra ngoài đạt min(dist-t) >= 9.95 mm mà không tự cắt.
- source: Đặc thù UC2/UC3 TubeCAD (UP-SF-09, Q4) + R103 tr.34 (SubD Checker) + SPEC_SURFACE_SUBD_INSPIRE §4.3 F01
- trigger: Bật Keep-Out Shield trên Sidebar, click nút #13 Keep-Out Guard, hoặc nhấn [K] bật/tắt Live Clearance Glow.
- preconditions: Đang trong SubDEditMode và có >=1 vật cản Keep-Out hoặc 4 Wheel Arch Envelopes.
- data_effect: Cập nhật KeepOutRefs/WheelArchSpecs; Auto Push-Out dịch đỉnh vi phạm + đệm 1-ring (1 Local Cage Undo); nối Oracle cho AI Co-Pilot VerifierLoop.
- cancel_or_failure: Thông số bánh phi vật lý -> ERR_INVALID_WHEEL_ARCH_PARAMS (0 mutation); kẹp 2 phía đối diện -> đẩy giới hạn an toàn + WARN_PUSHOUT_PINCHED.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-keepout-wheelarch-pushout-light"]
- step_by_step_workflow: ["1. Bật Keep-Out Shield trên Sidebar (Scan/Engine/TubeFrame) hoặc bấm nút #13 Keep-Out Guard chọn trực tiếp vật cản (khóa pick Sub-D đang mở).","2. Trong mục Wheel Arch Envelopes (Q4), nhập OD 680 / W 245 / Bump 90 / Rebound 70 / Front Steer ±35° -> Generate Envelopes (<15 ms, 4 wireframe cyan).","3. Nhấn [K] xem vùng c_eff = dist - t < 10 mm phát sáng đỏ/cam (<5 ms) kèm pill MinClr: −4.0 mm (18 verts).","4. Click Auto Push-Out (≥10.0 mm) đẩy mượt các đỉnh vi phạm đạt >=9.95 mm trong khi tôn trọng đỉnh Pin; ghi 1 Local Cage Undo."]
- behavior_contract: {"affordances":"Glow Đỏ #DC2626/#EF4444 (đâm xuyên <=0) -> Cam #EA580C/#FB923C (0..minClr); 4 Wheel Arch wireframe cyan; pill MinClr live.","edge_cases":"OD<=0 / W<=0 / |Steer|>55° / NaN -> ERR_INVALID_WHEEL_ARCH_PARAMS; kẹp 2 phía -> WARN_PUSHOUT_PINCHED không tự cắt; phát WARN_KEEPOUT_CLEARANCE khi còn vi phạm.","lifecycle":"Lưu KeepOutRefs + WheelArchSpecs trong .tcproj v3; Local Cage Undo; hỗ trợ TubeScript Desktop/WASM & VerifierLoop.","math_protocol":"L1 KeepOutClearanceEngine + WheelArchEnvelopeBuilder (<200 dòng .cpp, tích Descartes θ×z sai số <=0.5 mm, <15 ms); BVH <5 ms (cứng <10 ms); Auto Push-Out đạt c_eff >= c_min - 0.05 mm.","parameters_defaults":"minClearanceMm=10.0 [0.5..100], includeThickness=true (t=2.5), pushOutSmoothWeight=0.15, respectPinnedVerts=true; WheelArch: OD=680, W=245, Bump=90, Rebound=70, F.Steer=35°, R.Steer=0°.","selection_sync":"Đồng bộ 2 chiều Selection Chips trong Card với biểu tượng Keep-Out Shield trên DualZoneSidebarPanel; khóa 100% Sub-D đang mở khi pick vật cản."}
- benchmark_ids: ["GB-SF-06","GB-SF-08"]

### F02 — Shrink Wrap (L0 / L1, Smooth ↔ Fit, Tôn Trọng Pin / Free-Pull & Loại Trừ Lỗ Scan)

- disposition: UPGRADE
- upgrade_source: UP-SF-05, UP-SF-11 (Power Surfacing L0/L1 + QuickSurface Smooth↔Fit + Widebody Pin/Free-Pull Mask + Hole Excl 1.5 mm)
- rule: Hút mặt giới hạn Catmull-Clark về Scan ROI theo 2 cấp tốc độ L0 Interactive (~0.4 s, mặc định WASM) và L1 Detail Bake (~2.5 s, worker có Cancel); thanh Smooth ↔ Fit (0..1); tôn trọng tuyệt đối Pin (ω=2.0, RMS <= 0.15 mm) vs Free-Pull (ω=0.0, |Δ_apex| <= 1.0 mm) và tự loại trừ 1.5 mm quanh kept holes (RT-03).
- source: R103 tr.88-90, 99, 115-116 (Shrink Wrap, Bake into Offset, Clear Shrink Wrap) + SPEC_SURFACE_SUBD_INSPIRE §4.3 F02
- trigger: Click Hero #14 Shrink Wrap trong SubDEditMode.
- preconditions: Đang trong SubDEditMode và có Active Scan ROI / Reference Mesh.
- data_effect: Giải hệ thưa ConjugateGradient/SparseLU cập nhật SubDCage (và L1 offset nếu chọn L1), lưu snapshot L0 cho Clear Shrink Wrap.
- cancel_or_failure: Bấm Clear Shrink Wrap khôi phục sạch về L0 trước bake; Cancel hủy worker không sửa cage; 0 điểm trong bán kính tìm kiếm giữ nguyên cage và cảnh báo rõ.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-shrinkwrap-heatmap-zebra-draft-dark"]
- step_by_step_workflow: ["1. Bấm Hero #14 Shrink Wrap (tự gợi ý bật kèm Heatmap [H] trên SurfaceInspectionStrip).","2. Chọn L0 Interactive (~0.4 s) hoặc L1 Detail Bake (~2.5 s), kéo Smooth ↔ Fit (0.50), kiểm tra Respect Pin/Free-Pull, Exclude Kept Holes (1.5 mm), Respect Symmetry G¹.","3. Bấm Run Shrink Wrap -> worker chạy hiển thị Iter progress + Cancel -> HUD cập nhật Interior RMS 0.126 mm · P95 0.052 mm.","4. Bấm ✓ Apply (Local Cage Undo) hoặc Clear to L0 nếu cần chèn thêm edge loop."]
- behavior_contract: {"affordances":"Thanh tiến trình Iter + Cancel, preview Heatmap 5 dải kèm đường viền tím Pin và vòng cyan nét đứt Free-Pull, vòng halo lỗ 1.5 mm.","edge_cases":"validSamples == 0 không làm nổ ma trận; bảo vệ Kept Holes (INFO_HOLES_PRESERVED); Cancel hủy sạch worker.","lifecycle":"Lưu ShrinkWrapSpec + pre-bake L0 snapshot (hỗ trợ Clear Shrink Wrap); Local Cage Undo; đồng bộ Desktop <-> WASM.","math_protocol":"L1 ShrinkWrapSolver (EIGEN_MPL2_ONLY CG/SparseLU): trust-region + backtracking chống lật mặt; PG1 Interior RMS <= 0.15 mm; UC3 Pin RMS <= 0.15 mm, Free-Pull |Δ_apex| <= 1.0 mm.","parameters_defaults":"level=L0 (L0|L1, WASM=L0), smoothFitRatio=0.50 [0..1], maxIterations=5/3, maxNormalAngleDeg=60°, maxSearchDistMm=15.0, holeRimExcludeRadiusMm=1.5, solver=ConjugateGradient.","selection_sync":"Đọc tự động pinnedVertices, freePullVertices từ cage và interiorHoleRimPoints từ Active Scan ROI; cập nhật live Heatmap HUD."}
- benchmark_ids: ["GB-SF-01","GB-SF-08","GB-SF-12"]

### F03 — SurfaceInspectionStrip 5 Nút Đáy-Giữa (Tab / H+HUD / Z / T / Draft) + Mutual Exclusion FoldSimBar

- disposition: UPGRADE
- upgrade_source: UP-SF-05, UP-SF-12 (QuickSurface Accuracy HUD + Rhino Zebra/Draft Angle Map + Hard Mutual Exclusion)
- rule: Thanh nổi 5 nút gọn (~325×30 px) neo Đáy-Giữa Viewport (0 px² chồng lấn HUD/Card/Triad/StatusBar): Box/Smooth [Tab] (<4 ms, nhả cho AI Ghost khi Ghost mở), Heatmap [H] (LUT 5 dải + HUD RMS/P95/Max), Zebra [Z] (Class-A ≥60 FPS), Topo/Thicken [T] (EV/Self-Int/Clamped đỏ), và Draft Angle Map (+Z Đỏ <0° / Vàng 0-2° / Xanh ≥2°). Khóa Mutual Exclusion cứng với SheetMetalFoldSimBar.
- source: R103 tr.11, 23, 34, 79, 82, 116-118 + SPEC_SURFACE_SUBD_INSPIRE §4.3 F03 (UP-SF-05, UP-SF-12)
- trigger: Tự xuất hiện khi vào SubDEditMode; nhấn phím Tab / H / Z / T hoặc click 1 trong 5 nút trên thanh đáy-giữa.
- preconditions: Đang trong SubDEditMode (tự ẩn SheetMetalFoldSimBar ngay khi mở).
- data_effect: Đổi chế độ shader/overlay chỉ đọc trên Viewport (0 ghi Undo Stack, 0 đánh dấu tài liệu dirty).
- cancel_or_failure: Bật Heatmap [H] khi chưa có Scan hiện thông báo nhẹ; Draft phát hiện mặt <0° bật WARN_DRAFT_UNDERCUT; Tab nhả pass-through khi AI Ghost đang mở.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-keepout-wheelarch-pushout-light","v2-shrinkwrap-heatmap-zebra-draft-dark"]
- step_by_step_workflow: ["1. Khi vào SubDEditMode, SurfaceInspectionStrip xuất hiện Đáy-Giữa và lập tức ẩn SheetMetalFoldSimBar (Mutual Exclusion 100%).","2. Nhấn Tab chuyển Box Cage <-> Smooth Limit (<4 ms); nhấn H bật Heatmap 5 dải + thang màu dọc + HUD RMS/P95/Max.","3. Nhấn Z soi sọc Zebra Class-A (RMB đổi mật độ/hướng sọc); nhấn T bật Topo/Thicken kiểm mặt gập đỏ & đỉnh clamped đỏ.","4. Click Draft soi góc thoát khuôn theo +Z (Đỏ Undercut <0° / Vàng 0-2° / Xanh ≥2°) kèm % diện tích undercut."]
- behavior_contract: {"affordances":"Thanh kính mờ Đáy-Giữa (~325-476x32 px gồm HUD pill), 0 px² chồng lấn HeadsUpPill/Triad/Card/StatusBar/GhostBar trên cả 2 theme.","edge_cases":"Tab nhả cho Co-Pilot Accept Ghost khi hasActiveGhostPreview(); mở/đóng 10 lần giữa FoldSim và SubD không rò widget.","lifecycle":"Chỉ đọc (0 Undo, 0 dirty); Mutual Exclusion cứng với SheetMetalFoldSimBar; L1 toán tử tái dùng trực tiếp trên WASM.","math_protocol":"Zebra & Draft tính trực tiếp từ pháp tuyến SubDFastTessellator (<4 ms, α=arcsin(n·d)·180/π sai số <=0.05°); SignedDeviationMap song song oneTBB debounced 60 ms.","parameters_defaults":"viewMode=SmoothWithCage, heatmapRange=±0.50 mm (Green ±0.15), zebraDensity=Medium (16), draftPullDir=+Z, draftMinAngleDeg=2.0°.","selection_sync":"Heatmap [H], Zebra [Z], Draft hoạt động radio-toggle lẫn nhau (không loạn LUT); Box/Smooth [Tab] và Topo [T] kết hợp tự do với mọi chế độ màu."}
- benchmark_ids: ["GB-SF-02","GB-SF-10","GB-SF-UI-01","GB-SF-UI-02","GB-SF-NEG-01","GB-SF-NEG-03"]

### F04 — Quy tắc Phím tắt 0% Xung đột, LIFO SurfaceSubDEventFilter & SubDCagePicker (17-bit)

- disposition: ADAPT_INTENTIONAL
- upgrade_source: TubeCAD Outermost LIFO Event Isolation (SolidWorksInspireWiring.cpp:540+) + SelectionArbitrator 0x1FFFFu
- rule: Đăng ký SurfaceSubDEventFilter ở dòng cuối tuyệt đối SolidWorksInspireWiring.cpp:540+ (MainWindow.cpp == 380 bất biến) để diệt 4 bộ chặn sống (RepeatLastCommandTracker, Instant3D, hover cam nền, 8-Way RMB Gesture) và QShortcut(Esc); Pass-Through 100% cho MMB/1/2/3/0/R/Space/Ctrl+K/S/O/IME/Popup; mở rộng SelectionArbitrator 17-bit (SubDVertex/Edge/Face) và ép Esc 4 nấc không bao giờ thoát ngầm SubDEditMode.
- source: R102 tr.12, 17-22, 24-27 (Hot Keys) + SPEC_SURFACE_SUBD_INSPIRE §4.3 F04 (RT-06, RT-08)
- trigger: Tự kích hoạt khi isInSubDEditMode() == true và tự gỡ + khôi phục Instant3D khi thoát.
- preconditions: Phiên SubDEditMode đang mở.
- data_effect: Chặn cả ShortcutOverride lẫn KeyPress/MouseMove/RMB-Drag rò rỉ; ép mask pick 4 ngữ cảnh trên SubDCagePicker.
- cancel_or_failure: Nhấn Esc nấc 1->4 (Hủy kéo -> Thoát sub-tool -> Bỏ chọn -> Giữ nguyên SubDEditMode kèm gợi ý Status Bar); nhả pass-through 100% cho QLineEdit/SpinBox/IME/Overlay.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-shrinkwrap-heatmap-zebra-draft-dark"]
- step_by_step_workflow: ["1. Vào SubDEditMode -> bật m_subDEditActive=true, tự tắt Instant3D & FoldSimBar, nạp picker mask.","2. Điều hướng camera MMB, góc nhìn 1/2/3/0/R/Space/Ctrl+1..8, Command Finder [S], Co-Pilot [Ctrl+K], Save/Open pass-through 100%.","3. Phím Sub-D (4..7, W, A, G, C, B, M, K, H, Z, T, Enter, RMB) hoạt động sạch không rò sang Instant3D/RepeatLast/Hover nền/8-Way Gesture.","4. Gõ số/tiếng Việt IME trong Card tự động pass-through 100%; Esc 4 nấc bảo vệ phiên không thoát ngầm."]
- behavior_contract: {"affordances":"Status Bar hiển thị dải phím tắt động theo sub-tool tối ưu tương phản Photo Booth & Dark Sky + gợi ý Esc nấc 4.","edge_cases":"Chặn cả ShortcutOverride & KeyPress trước QShortcut(Esc) MainWindowWorkbenchWiring.cpp:415; nhả pass-through khi activePopup/Modal, [S]/[Space]/[D], focus QLineEdit/IME hoặc Co-Pilot Ghost.","lifecycle":"Desktop Qt eventFilter (Web Lite DOM scoping tương đương); thoát SubD khôi phục Instant3D đúng trạng thái trước đó; 0 Undo, 0 rò bộ lọc.","math_protocol":"L3-L4 SurfaceSubDEventFilter LIFO outermost cài cuối SolidWorksInspireWiring.cpp:540+; MainWindow.cpp == 380 bất biến.","parameters_defaults":"Phím Sub-D chỉ sống khi isInSubDEditMode()==true; cấm tuyệt đối ghi đè 1/2/3/0/R/Space/F/Alt+LMB.","selection_sync":"SelectionArbitrator mở rộng 3 bit (SubDVertex=1<<14, SubDEdge=1<<15, SubDFace=1<<16 -> 0x1FFFFu); SubDCagePicker ép đúng 4 ngữ cảnh pick."}
- benchmark_ids: ["GB-SF-NEG-04","GB-SF-UI-01","GB-SF-UI-02"]


## Data

### D01 — KeepOutAndWheelArchSpec

- meaning: Danh sách KeepOutRefs (STL/Tube/Solid), minClearanceMm (10 mm), includeThickness và 4 WheelArchEnvelopeSpec (OD/W/Bump/Rebound/Steer)
- source: TubeCAD.SubDCore::KeepOutClearanceEngine
- units: mm / deg
- direction: read/write
- validity: OD>0, W>0, |Steer|<=55°, BVH <10 ms

### D02 — ShrinkWrapSpec

- meaning: Cấu hình giải ngược mặt giới hạn (L0/L1, smoothFitRatio 0..1, holeRimExclude 1.5 mm, Pin/Free-Pull weights, SignedDeviationMap)
- source: TubeCAD.SubDCore::ShrinkWrapSolver
- units: mm / ratio
- direction: read/write
- validity: PG1 RMS <= 0.15 mm, Free-Pull |Δ_apex| <= 1.0 mm

### D03 — InspectionAndEventFilterState

- meaning: Trạng thái 5 nút SurfaceInspectionStrip (radio H/Z/Draft + độc lập Tab/T), cờ Mutual Exclusion FoldSimBar và SelectionArbitrator 17-bit mask
- source: TubeCAD.UI::SurfaceInspectionStrip & SurfaceSubDEventFilter
- units: enum / bitmask
- direction: read/write
- validity: 0 px² overlap, 0 leaked Qt events


## Navigation

### N01 — SubDEditMode <-> Keep-Out Guard / Shrink Wrap + Persistent Bottom Inspection Strip

- rule: Card Keep-Out hoặc Shrink Wrap neo trái; SurfaceInspectionStrip luôn bám Đáy-Giữa và có thể bật/tắt [Tab/H/Z/T/Draft] song song mà không đóng Card.
- destination: FloatingCommandCard + SurfaceInspectionStrip
- return_context: SubDEditIdle
- cancel: Esc closes Card; never exits SubDEditMode


## Acceptance

### AC01 — 

- rule: Keep-Out Guard + 4 Wheel Arch Envelopes (<15 ms) + Glow [K] (<5 ms) + Auto Push-Out đạt min(dist - t) >= 9.95 mm và chặn tham số bánh sai bằng ERR_INVALID_WHEEL_ARCH_PARAMS.
- expected: Đạt GB-SF-06.

### AC02 — 

- rule: Shrink Wrap L1 đạt PG1 Interior RMS <= 0.15 mm, bảo toàn Pin (RMS <=0.15 mm) vs Free-Pull (|Δ_apex|<=1.0 mm) & lỗ 1.5 mm.
- expected: Đạt GB-SF-01 và GB-SF-08.

### AC03 — 

- rule: SurfaceInspectionStrip 5 nút Đáy-Giữa 0 px² chồng lấn, Mutual Exclusion 100% với FoldSimBar, LIFO 0% rò phím/hover/Esc×5.
- expected: Đạt GB-SF-10, GB-SF-UI-02, GB-SF-NEG-04.


## Open dependencies

- PENDING USER REVIEW (chưa freeze B01): Mời kiểm duyệt Keep-Out Guard + 4 Wheel Arch Envelopes + Glow [K] + SurfaceInspectionStrip (Photo Booth) và Shrink Wrap + Heatmap HUD + Zebra/Draft + LIFO 0% Conflict (Dark Sky).

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
