# INS-SF-04 / B01 — Thicken, Async Convert, P5 Trim/Split, Boss #17, STEP & Wave 2 [S]

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-diagnostic-thicken-fairing-boss-light, v2-overbuild-split-panels-step-dark
- functions: F01, F02, F03, F04, F05, F06, F07
- data: D01, D02, D03
- navigation: N01
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SF-04-B01: duyệt

## Functions

### F01 — Diagnostic Thicken (Red-Flag Clamped <70% t, Soft Bevel/Rounded Mặc Định Scan Dày P5, Mold Offset)

- disposition: UPGRADE
- upgrade_source: UP-SF-06, UP-SF-12 + Spike P5 Finding #4 (Soft Bevel / Rounded default 100% reliable on ~3k scan shells)
- rule: Chạy ~25 ms tạo vỏ kín từ open cage với 4 nâng cấp: (1) xuất clampedVertexIndices & tô đỏ đỉnh t_local < 0.7*t (WARN_THICKEN_CLAMPED + [Locate Worst]) TRƯỚC Convert; (2) giữ Soft Bevel (Crease 2.5) / Rounded làm bo mép mặc định tin cậy 100% cho vỏ scan mật độ dày (~3,000 faces theo thực nghiệm P5), dành OCCT Fillet cạnh cắt cho vỏ Master sạch; (3) Mold Clearance Offset (−0.3..−1.0 mm) bảo toàn chiều dày thành t; (4) bảo toàn composite faceBoundaryGroup (SubDFlatPad / SubDFlange).
- source: R104 tr.75 (Thicken) + Spike P5 Report §2.2 & §4(4) + SPEC_SURFACE_SUBD_INSPIRE §4.4 F01
- trigger: Click Hero #15 Thicken Shell trong SubDEditMode trên open cage.
- preconditions: SubDCage đang mở có isOpenManifold == true.
- data_effect: Gắn ThickenSpec phi phá hủy lên SubDSurfaceFeature, cập nhật badge chiều dày & số đỉnh clamped trên Tree và [T].
- cancel_or_failure: Cage đã kín báo không cần Thicken; t<=0/NaN từ chối; Esc/Remove Thicken hoàn trả mặt hở.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-diagnostic-thicken-fairing-boss-light"]
- step_by_step_workflow: ["1. Bấm Hero #15 Thicken Shell trên open cage -> preview phi phá hủy chạy trong ~25 ms.","2. Nhập Wall Thickness (2.50 mm), hướng Inward (A-Skin), chọn Rim Profile (mặc định Soft Bevel 2.5 tin cậy 100% cho scan dày theo P5), và Mold Offset (−0.30 mm nếu đắp carbon).","3. Kiểm tra banner WARN_THICKEN_CLAMPED & điểm đỏ trên Viewport; bấm [Locate Worst] để chỉnh góc hẹp trước khi Convert.","4. Enter / ✓ Apply Thicken (phi phá hủy, luôn sửa trên 1 lớp cage hở)."]
- behavior_contract: {"affordances":"Vỏ ngoài cyan, vỏ trong lam đậm, rim vàng cam, đỉnh clamped đỏ 9 px + callout t_local + nút [Locate Worst].","edge_cases":"R=1.2 mm với t=3.0 mm -> WARN_THICKEN_CLAMPED (0 tự cắt); theo P5: vỏ scan dày ~3,000f giữ Soft Bevel/Rounded làm bo mép mặc định, dành OCCT Fillet cho vỏ Master sạch (800x400 PASS 10/10 cạnh R=0.8 mm).","lifecycle":"Lưu ThickenSpec độc lập với open cage trong .tcproj v3; Local Cage Undo; đồng bộ Desktop <-> WASM.","math_protocol":"L1 SubDCageThickener: dịch mặt chuẩn A-skin theo Mold Offset (±0.01 mm) rồi offset mặt đối diện từ mặt chuẩn đã dịch (IRLS Tukey + k_even [1..2] + BVH guard) giữ chuẩn t; mã hóa composite packedGroup=(skinLayer<<16)|(userRegionId&0xFFFF); ~25 ms.","parameters_defaults":"thicknessMm=2.50 [0.4..25], inward=true, rimProfile=SoftBevel (SoftBevel[2.5] | Rounded[0.0] | Flat[10.0]), moldClearanceOffsetMm=0.00 [-5..+5], clampWarnRatio=0.70.","selection_sync":"Áp cho open cage đang mở; đồng bộ badge Feature Tree và mục Clamped: N trên SurfaceInspectionStrip [T]."}
- benchmark_ids: ["GB-SF-05","GB-SF-10","GB-SF-12","GB-SF-NEG-01"]

### F02 — AsyncBRepConvert (Copy-on-Write Cage + generationId + Direct C² + Diagnostic Fallback)

- disposition: UPGRADE
- upgrade_source: UP-SF-08 (Non-Blocking Async Worker + CoW generationId + Direct C² −70% + Exact Face Fallback)
- rule: Chạy chuyển đổi Sub-D -> OCCT B-Rep trên luồng nền SubDAsyncConvertWorker (0 treo UI, xoay camera mượt) dùng Copy-on-Write SubDCage + generationId tăng đơn điệu chống race (RT-10), Direct C² Boehm Packing (−70% faces, 0 gọi CompBezierSurfacesToBSplineSurface 3 tham số) + Bfr G¹ + 4-pole RemoveKnot + FaceProvenanceMap xuyên Sewing/ShapeFix; nếu lỗi nhảy DiagnosticFallback tô đỏ chính xác mặt hỏng.
- source: R104 tr.15-16, 59 + R103 tr.34, 90 + SPEC_SURFACE_SUBD_INSPIRE §4.4 F02 (UP-SF-08, RT-10)
- trigger: Click ✓ Finish (Hero #1) trong SubDEditMode.
- preconditions: SubDCage qua bước kiểm nhanh <20 ms (validate + self-intersection BVH).
- data_effect: Commit TopoDS_Shape vào BodyRegistry + FaceProvenanceMap + cachedBrepZ trong 1 Atomic QUndoCommand và tái tính k+1..N.
- cancel_or_failure: Bấm Cancel hoặc sửa tiếp tăng generationId++ hủy job cũ an toàn (INFO_CONVERT_CANCELLED); lỗi BRepCheck giữ SubDEditMode + highlight mặt hỏng (ERR_BREP_CONVERT_INVALID).
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-diagnostic-thicken-fairing-boss-light"]
- step_by_step_workflow: ["1. Click ✓ Finish -> chạy kiểm nhanh <20 ms (validate + BVH self-intersection + nhắc WARN_THICKEN_CLAMPED).","2. Nhân bản Copy-on-Write cage, tăng generationId++, chạy SubDAsyncConvertWorker; Header Pill hiện tiến trình 4 bước (1/4 Subdiv -> 2/4 Direct C² -> 3/4 Sewing -> 4/4 BRepCheck) + Cancel.","3. Thành công -> lưu BodyRegistry + FaceProvenanceMap + cachedBrepZ -> 1 Atomic QUndoCommand -> thoát về Idle3D -> recompute k+1..N.","4. Thất bại -> DiagnosticFallback tô đỏ chính xác face/edge lỗi + [Locate Error], giữ nguyên SubDEditMode; Cancel -> hủy sạch job cũ."]
- behavior_contract: {"affordances":"Progress bar 4 giai đoạn ngay trên ModernHeaderBar + nút ✕ Cancel đỏ; DiagnosticFallback highlight mặt đỏ chớp + toast [Locate Error].","edge_cases":"20 vòng stress Cancel/Edit liên tiếp -> 0 data race, 0 ghi đè stale generationId (INFO_CONVERT_CANCELLED); tự cắt chặn ERR_SUBD_SELF_INTERSECT.","lifecycle":"1 Atomic QUndoCommand; Ctrl+S đợi đồng bộ gọn trước khi ghi đĩa; biên dịch đồng nhất Desktop <-> WASM (|ΔV|/V < 0.01%).","math_protocol":"L2 OcctPatchBridge + OcctPatchPacking (cùng packedGroup) + OcctEvG1Refiner ({0,0.25,0.75,1}) + RemoveKnot 4-pole + truy vết sewer.Modified & fixer.Context()->Apply -> SemanticFaceKey; maxDev<=0.02 mm, meanEvG1<=0.5°, 0 6-pole.","parameters_defaults":"Kế thừa ConvertSettings: Normal Direct C², iso=2, enableBfrG1Refinement=true (target <=0.5°), sewingTol=1e-3 mm, removeKnotsTol=1e-7.","selection_sync":"Cập nhật Zone A & chuyển thân vào SolidBodies/SurfaceBodies; feature con mất tham chiếu cô lập bằng WARN_MISSING_TOPOREF không sập cây."}
- benchmark_ids: ["GB-SF-03","GB-SF-04","GB-SF-05","GB-SF-11","GB-SF-12","GB-SF-NEG-03","GB-SF-NEG-06"]

### F03 — Overbuild & Trim (Cắt SurfaceShell & Solid Bằng Sketch 2D) [P5-SPIKE-GATE: PASSED]

- disposition: UPGRADE
- upgrade_source: UP-SF-08, UP-SF-10 + Spike P5 Verified (Worker L4 Solid>50f/Shell>200f + Analytic 2.1× Fast + Master Fillet 10/10 PASS)
- rule: Đưa Overbuild & Trim lên tầng B-Rep tham số (SurfaceTrimFeature) cho cả SurfaceShell & Solid. Tích hợp đủ 4 phát hiện Spike P5: (1) đẩy Worker nền L4 (progress + Cancel) cho MỌI Solid (>50 faces) hoặc Shell >200 faces (Master 62f = 1.0 s, PG1 3,082f = 51.7 s), kéo Sketch chỉ preview 2D/mesh <50 ms; (2) ưu tiên đường cong giải tích Line/Arc/Circle/Ellipse sang OcctCutStripBuilder (nhanh 2.1×, STEP nhẹ 2.8×); (3) OCCT Fillet cạnh cắt dành cho vỏ Master sạch (10/10 cạnh R=0.8 mm PASS), còn vỏ scan dày (~3k faces) giữ Soft Bevel/Rounded mặc định.
- source: R104 tr.77 (Slice) + Spike P5 Report (2026-12-05, SolidWorks Verified) + SPEC_SURFACE_SUBD_INSPIRE §4.4 F03
- trigger: Click nửa trên SplitHero #16 Trim / Split ở Idle3D.
- preconditions: Có >=1 SurfaceShell hoặc Solid B-Rep và >=1 Sketch 2D cắt viền.
- data_effect: Tạo SurfaceTrimFeature (Path A) cắt sạch viền thân, giữ TopoRole::SubDOuterSkin/InnerSkin và gắn cạnh cắt mới role SubDRim.
- cancel_or_failure: Đường cắt cụt hoặc kẹt lỗ kín -> ERR_SPLIT_CURVE_INCOMPLETE (chấm cam tọa độ 3D <=0.5 mm); vòng không cắt biên -> ERR_NO_INTERSECTION; Cancel hủy gọn Worker L4.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-overbuild-split-panels-step-dark"]
- step_by_step_workflow: ["1. Vẽ Sketch 2D ưu tiên đường giải tích (Line/Arc/Circle/Ellipse) mô tả viền cắt mượt (vòng kín hoặc đường hở vượt 2 biên) -> click Trim / Split.","2. Chọn Target Body (Shell/Solid), Trim Sketch 2D, hướng chiếu (Forward/Bidirectional/CustomDir) và click mảng Keep/Remove (lúc kéo Sketch chỉ preview 2D/mesh <50 ms).","3. Bấm ✓ Apply -> đẩy Worker nền L4 (progress + Cancel) cho mọi Solid >50f hoặc Shell >200f (Master ~1.0 s, PG1 3k ~29–52 s) -> tạo SurfaceTrimFeature sạch; Esc/Cancel hủy gọn."]
- behavior_contract: {"affordances":"Preview 2D/mesh <50 ms (cam đường cắt, xanh giữ, đỏ bỏ); Worker L4 progress + Cancel khi Apply; chấm cam tọa độ 3D đầu cụt; gợi ý Soft Bevel cho scan >1,000f.","edge_cases":"Đường cụt / đầu mút kẹt lỗ kín -> ERR_SPLIT_CURVE_INCOMPLETE (<=0.5 mm); vòng bao trùm không cắt -> ERR_NO_INTERSECTION; scan dày ~3k faces giữ Soft Bevel/Rounded mặc định.","lifecycle":"Native Path A trong PartDocument: sửa SubD/Sketch tự tái tính qua Worker L4 (generationId + Cancel); 1 QUndoCommand; .tcproj v3 + WASM.","math_protocol":"L2 OcctSurfaceTrimSplitOps::trimByProjectedSketch (P5 PASSED): ưu tiên Geom_Line/Circle/Ellipse (2.1× nhanh, −2.8× STEP, 0 Runge), OcctFootprintValidator phân biệt lỗ kín vs vịnh lõm, BRepAlgoAPI_Splitter/Cut (SetRunParallel, fuzzy 1e-3), BRepCheck Valid; Master Fillet R=0.8 mm PASS 10/10 cạnh.","parameters_defaults":"projectionMode=Bidirectional (Forward|Bidirectional|CustomDir), trimAction=KeepSelected, fuzzyTolMm=1e-3, preferAnalyticSketchCurves=true, asyncWorkerThreshold=SolidGt50OrShellGt200.","selection_sync":"Pre-select Body + Sketch tự điền 2 slot; chọn riêng lẻ 1 trong nhiều vòng kín qua selectionPoints3D; lồng Sketch con dưới SurfaceTrimFeature."}
- benchmark_ids: ["GB-SF-09","GB-SF-NEG-05"]

### F04 — Split Panels + Gap (3–5 mm) + Bảng panelUid Động [P5-SPIKE-GATE: PASSED]

- disposition: UPGRADE
- upgrade_source: UP-SF-10 + Spike P5 Verified (Worker L4 Solid>50f/Shell>200f + Analytic 2.1× + Dynamic SplitPanelsResult::panels 4 Solids)
- rule: Chia 1 Master A-Surface (Solid/Shell) thành nhiều tấm độc lập có khe lắp ghép đều 3–5 mm (mặc định 4.00 mm) không phá vỡ Master Shell. Tích hợp đủ thực nghiệm P5: (1) đẩy Worker nền L4 (progress + Cancel) cho MỌI Solid (>50f) hoặc Shell >200f (Master 2.3 s, PG1 77–84 s), kéo Sketch chỉ preview 2D/mesh <50 ms; (2) ưu tiên đường giải tích sang OcctCutStripBuilder (kể cả stripPlane ⊥ projDir cho CustomDir & nối L/T/X); (3) bảng panelUid trên Card đọc ĐỘNG 100% theo SplitPanelsResult::panels (không giả định N_panels == N_curves + 1 vì vỏ lõm PG1 ROI B tách 4 tấm hợp lệ) + khớp Hungary an toàn NaN giữ 100% UID khi sửa phồng +10 mm.
- source: R104 tr.77 (Slice) + Spike P5 Report (2026-12-05, SolidWorks Verified) + SPEC_SURFACE_SUBD_INSPIRE §4.4 F04
- trigger: Mở mũi tên ▾ nút #16 Trim / Split -> chọn Split Panels + Gap.
- preconditions: Có Master Solid/SurfaceShell và Sketch 2D chứa >=1 đường chia vắt xuyên biên hoặc nối L/T/X.
- data_effect: Tạo SplitPanelsFeature đăng ký N thân độc lập vào BodyRegistry (vách khe gắn SubDPanelSeamWall), nạp động N dòng vào bảng panelUid.
- cancel_or_failure: Đường cụt/kẹt lỗ kín -> ERR_SPLIT_CURVE_INCOMPLETE; gap <=0/NaN -> ERR_INVALID_GAP; gap làm mất tấm (convex hull calipers) -> ERR_GAP_TOO_LARGE; Cancel hủy gọn Worker L4.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-overbuild-split-panels-step-dark"]
- step_by_step_workflow: ["1. Vẽ Sketch 2D đường chia tấm (ưu tiên Line/Arc/Circle/Ellipse, vắt xuyên biên hoặc nối L/T/X) -> Trim / Split ▾ -> Split Panels + Gap.","2. Chọn Master Body, Split Sketch 2D, Panel Gap (4.00 mm), Corner Join (Round/Miter) — lúc kéo Sketch/Gap chỉ chạy preview 2D/mesh <50 ms.","3. Bấm ✓ Apply Split -> đẩy Worker nền L4 (progress + Cancel) cho mọi Solid >50f / Shell >200f -> đọc ĐỘNG toàn bộ bảng panelUid từ SplitPanelsResult::panels (3 tấm trên Master/PG1 ROI A, hoặc 4 tấm trên vỏ lõm PG1 ROI B) với tên sửa được.","4. Sửa phồng Master +10 mm -> rebuild tự giữ 100% panelUid tấm cũ (Hungary NaN-safe) & khe chuẩn 4.0000 mm."]
- behavior_contract: {"affordances":"Preview dải khe kép <50 ms; Worker L4 progress + Cancel; tô màu pastel từng tấm + bảng panelUid động (3 hoặc 4+ dòng); chấm cam đầu cụt.","edge_cases":"Đường cụt/lỗ kín -> ERR_SPLIT_CURVE_INCOMPLETE; gap phi vật lý -> ERR_INVALID_GAP; mất tấm/dải chéo 45° -> ERR_GAP_TOO_LARGE; vỏ lõm PG1 ROI B tách 4 tấm hợp lệ hiển thị đủ 4/4 dòng.","lifecycle":"Lưu SplitPanelsFeature + bảng động (panelUid, signature, customName) trong .tcproj v3; 1 Atomic QUndoCommand; xuất STEP từng tấm theo panelUid; Desktop + WASM.","math_protocol":"L2 OcctSurfaceTrimSplitOps::splitPanelsWithGap (P5 PASSED + 23/23 đối kháng): stripPlane ⊥ projDir, chainEndToEndSplitCurves, rút nhánh T theo arc-length, 2D Fuse + UnifySameDomain, BRepAlgoAPI_Cut fuzzy 1e-3, lọc sliver <0.01 mm², đo khe triangulation+BRepExtrema đạt 4.0000 mm, Hungary M×N an toàn NaN + thứ tự không gian xác định.","parameters_defaults":"panelGapMm=4.00 [0.5..20], projectionDir=SketchNormal|CustomDir, cornerJoinStyle=Round|Miter, preferAnalyticSketchCurves=true, asyncWorkerThreshold=SolidGt50OrShellGt200, minSliverArea=0.01 mm².","selection_sync":"Bảng panelUid đọc ĐỘNG từ SplitPanelsResult::panels (0 giả định cứng N == N_curves + 1); chọn dòng bảng <-> highlight 3D <-> Sidebar SolidBodies/SurfaceBodies."}
- benchmark_ids: ["GB-SF-09","GB-SF-NEG-05"]

### F05 — Up-to-Fairing Boss — Hero #17 Riêng (Q1, embed +0.4 mm, Khóa Cứng OuterSkinUntouched)

- disposition: UPGRADE
- upgrade_source: UP-SF-12, Q1 (Hero #17 1-Click cho UC2 + ExtrudeFeature upToBodyEmbedMm + OuterSkinUntouched Invariant)
- rule: Nút Hero #17 riêng trên nhóm Solid & Panels: mọc chân bắt ốc từ tai pát khung đâm ăn sâu vào mặt trong TopoRole::SubDInnerSkin theo upToBodyEmbedMm (mặc định +0.40 mm, khóa cứng 0 < embed <= min(0.40, 0.40 * t_local)) để BRepAlgoAPI_Fuse kín nước thành 1 Solid (activeBodies == 1), kèm kiểm bất biến cứng OuterSkinUntouched xác nhận 0% mặt SubDOuterSkin bị chạm/biến dạng (<=1e-6 mm).
- source: Đặc thù UC2 TubeCAD (UP-SF-12, Q1, RT-09) + SPEC_SURFACE_SUBD_INSPIRE §4.4 F05
- trigger: Click 1-click nút Hero #17 Fairing Boss ở Idle3D.
- preconditions: Có Fairing Solid (mang role SubDInnerSkin / SubDOuterSkin) và Sketch 2D biên dạng chân ốc.
- data_effect: Tạo ExtrudeFeature với upToBodyEmbedMm -> Fuse thành 1 Solid Body duy nhất, gắn badge "✓ OuterSkin Safe".
- cancel_or_failure: Embed > min(0.4, 0.4*t) hoặc Fuse chạm SubDOuterSkin -> hủy Boolean, 0 mutation, chặn cứng ERR_BOSS_BREACHED_OUTER_SKIN.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-diagnostic-thicken-fairing-boss-light"]
- step_by_step_workflow: ["1. Click 1-click Hero #17 Fairing Boss.","2. Chọn Boss Profile (Sketch_Boss_Ø16) và Target Fairing Solid (tự nhận SubDInnerSkin và đọc t_local).","3. Nhập Inner Skin Embed (+0.40 mm <= 0.4*t), Draft Angle (1.5°), Base Fillet (R1.0) -> xem preview 3D + mặt cắt kiểm chứng cùng badge xanh \"✓ OuterSkin Safe (0% Touched)\".","4. Enter / ✓ Apply -> Fuse thành 1 Solid Body duy nhất, kiểm bất biến OuterSkinUntouched -> 1 QUndoCommand."]
- behavior_contract: {"affordances":"Trụ boss xanh dương, vòng giao SubDInnerSkin xanh lá, mặt ngoài nguyên vẹn, badge xanh ✓ OuterSkin Safe (đỏ chói nếu vi phạm) + sơ đồ mặt cắt minh họa.","edge_cases":"Vỏ mỏng t=0.5 mm nhập embed=0.4 mm hoặc hốc lõm chạm SubDOuterSkin -> ERR_BOSS_BREACHED_OUTER_SKIN (0 mutation); hướng đùn trượt ngoài fairing báo rõ.","lifecycle":"Lưu upToBodyEmbedMm trong .tcproj v3; sửa phồng fairing phía trước chân boss tự dài theo mà không thủng mặt ngoài; hỗ trợ Desktop, WASM & VerifierLoop.","math_protocol":"L2 ExtrudeFeature (dịch stopper +unitDir*(+embed)) -> BRepAlgoAPI_Fuse (fuzzy 1e-4) -> so khớp 100% tập mặt SubDOuterSkin trước/sau (0 thay đổi số mặt, Δarea<=1e-6 mm², Δsample<=1e-6 mm, BRepCheck Valid).","parameters_defaults":"upToBodyEmbedMm=0.40 (cứng 0 < embed <= min(0.40, 0.40*t)), mergeWithFairing=true, draftAngleDeg=1.5°, filletBaseRadiusMm=0.0 [0..5], enforceOuterSkinUntouched=true (locked).","selection_sync":"Pre-select Sketch + Fairing Solid tự điền 2 slot; tự đọc t_local; sau Apply gộp thành 1 SolidBodyRecord (activeBodies == 1)."}
- benchmark_ids: ["GB-SF-07","GB-SF-NEG-02"]

### F06 — .tcproj v3 (cachedBrepZ Mặc Định Q2 + Rollback + Re-attach) & Export STEP (Solid / SurfaceShell Q3)

- disposition: UPGRADE
- upgrade_source: UP-SF-08, Q2 (cachedBrepZ <0.5s + SHA-256 + Zip-Bomb Guard) + Q3 (Unified Export STEP Solid/Shell + WARN)
- rule: Lưu .tcproj v3 gọn (~40-150 KB JSON) kèm cachedBrepZ bật mặc định (Q2: zlib+Base64 + cageSha256 + zip-bomb guard <=64 MiB / <=100×) mở lại vỏ 3k faces trong <0.5 s (có checkbox tắt); cung cấp RMB Re-attach Reference cứu hộ WARN_MISSING_TOPOREF; hộp thoại thống nhất Export STEP (AP214/MM, 0 6-pole) hỗ trợ cả Solid & SurfaceShell (Q3) kèm banner WARN_STEP_CONTAINS_SURFACE_SHELL, checkbox Solid-only và tách file theo panelUid + Import/Export .obj quad.
- source: R104 tr.15-16, 80, 82 (Conversion, Export .obj) + SPEC_SURFACE_SUBD_INSPIRE §4.4 F06 (Q2, Q3, RT-05)
- trigger: Ctrl+S (Save .tcproj v3), Ctrl+Shift+O (Open .tcproj v3), RMB Re-attach Reference, hoặc Trim/Split ▾ -> Export STEP (export.part_step).
- preconditions: Có >=1 Body trong PartDocument; ghi đĩa nguyên tử qua QSaveFile.
- data_effect: Ghi/đọc .tcproj v3 tương thích ngược v2/.tubeproj; xuất file .step AP214/MM (đơn lẻ hoặc tách theo panelUid) hoặc .obj thuần quad.
- cancel_or_failure: Cache sai SHA-256 hoặc zip-bomb >64 MiB/100× -> ERR_CACHE_CORRUPT_OR_ZIPBOMB & tự rebuild sạch từ SubDCage; Solid-only khi chỉ có Shell -> ERR_STEP_SHELL_BLOCKED_SOLID_ONLY.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-overbuild-split-panels-step-dark"]
- step_by_step_workflow: ["1. Lưu Ctrl+S (.tcproj v3, QSaveFile nguyên tử): checkbox Embed cachedBrepZ mặc định ON (Q2); đợi đồng bộ gọn nếu AsyncBRepConvert đang chạy.","2. Mở lại Ctrl+Shift+O (Ctrl+O giữ cho Import STL): kiểm cageSha256 & zip-bomb guard -> nạp B-Rep <0.5 s.","3. Nếu sửa dáng làm mất mặt tham chiếu -> feature con báo vàng WARN_MISSING_TOPOREF -> RMB Re-attach Reference chọn mặt mới hồi xanh ngay.","4. Xuất STEP qua Trim / Split ▾ -> Export STEP (Q3): hiện banner WARN_STEP_CONTAINS_SURFACE_SHELL nếu có SurfaceShell, bộ lọc Solid-only và xuất tách theo panelUid."]
- behavior_contract: {"affordances":"Banner cảnh báo hổ phách WARN_STEP_CONTAINS_SURFACE_SHELL (0 emoji, icon vector SVG) nổi bật đầu dialog Export STEP; feature mất ref tô vàng + bóng wireframe cũ.","edge_cases":"Payload zip-bomb/hỏng -> ERR_CACHE_CORRUPT_OR_ZIPBOMB + fallback rebuild sạch; Solid-only trên Shell-only -> ERR_STEP_SHELL_BLOCKED_SOLID_ONLY; chỉ giữ .obj quad (loại .lxo/.ztl/UV).","lifecycle":"QSaveFile nguyên tử; tương thích ngược .tcproj v2/.tubeproj; mã L2 dùng chung Desktop <-> WASM; giữ cứng FeatureRegistry == 17 & MainWindow == 380.","math_protocol":"L2 StepPartExporter: Solid bắt buộc TopAbs_SOLID + BRepCheck + Vol>1e-9; SurfaceShell (allowSurfaceShells=true) bắt buộc TopAbs_SHELL + BRepCheck; round-trip relVolErr<1e-6, 0 6-pole; reload <0.5 s.","parameters_defaults":".tcproj v3: embedCachedBrepZ=true (Q2), maxDecompressed=64 MiB, maxRatio=100×, SHA-256; STEP: AP214, MM, validateBRep=true, allowSurfaceShells=!solidOnly (Q3), splitByPanelUid.","selection_sync":"Hộp thoại thống nhất export.part_step tự nạp toàn bộ SolidBodies + SurfaceBodies (chọn lẻ từng panelUid); RMB Body hỗ trợ Export Selected STEP."}
- benchmark_ids: ["GB-SF-05","GB-SF-09","GB-SF-11","GB-SF-NEG-06"]

### F07 — Nhóm DEFER Wave 2 (6/6 Lệnh Trong Command Finder [S]) & Kiểm Kê EXCLUDE (0 Silent Omissions)

- disposition: DEFER
- upgrade_source: Zero-Omission Disposition Law + Zero-Stub Ribbon Rule (theo mẫu INS-SW-12/F06-DEFER-PHASE2)
- rule: Giữ 0 nút stub/chết trên Ribbon 17 nút Wave 1, đồng thời đăng ký đầy đủ 6/6 lệnh DEFER Wave 2 (SF-02 Torus/Cone, SF-10 Align Collinear/Perp, SF-22 Curve Deform/Quadize, SF-24 Bake Local-Frame LOD, SF-28 G2 Curvature Match & 3D Sketch, SF-31 Power Shell 5.0 / Dim-SubD) vào Command Finder [S] với tag "(Wave 2 Roadmap)" + gợi ý công cụ thay thế Wave 1; ghi sổ kiểm kê 5 mục EXCLUDE (SF-14, 24b, 29, 33, 34b).
- source: R100 tr.7-9, 15, 31, 33, 38, 53-56, 60-74, 80-82, 103-115 + SPEC_SURFACE_SUBD_INSPIRE §2.1 & §4.4 F07
- trigger: Nhấn [S] hoặc Ctrl+Shift+P gõ tên 1 trong 6 lệnh Wave 2 (Torus, Align, Deform, LOD, G2, Power Shell).
- preconditions: Luôn khả dụng qua Command Finder [S].
- data_effect: Chỉ hiển thị thông báo lộ trình Wave 2 & gợi ý công cụ thay thế sẵn có ở Wave 1; 0 ghi Undo, 0 đánh dấu tài liệu dirty.
- cancel_or_failure: Esc đóng Command Finder sạch; file .tcproj tương lai chứa khóa wave2Ext{} được bỏ qua an toàn không báo nhầm ERR_CACHE_CORRUPT_OR_ZIPBOMB.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-overbuild-split-panels-step-dark"]
- step_by_step_workflow: ["1. Nhấn [S] mở Command Finder và gõ từ khóa lệnh Power Surfacing nâng cao (vd \"Torus\", \"G2\", \"Deform\", \"LOD\").","2. Danh sách hiển thị đầy đủ 6/6 mục thuộc nhóm Surface / Sub-D kèm tag \"(Wave 2 Roadmap)\".","3. Click mục bất kỳ hiện gợi ý công cụ thay thế ngay trong Wave 1 (vd G2 -> CAD Match G0/G1; Power Shell -> Diagnostic Thicken; Bake LOD -> Shrink Wrap L1).","4. Nhấn Esc đóng Command Finder (0 tác động tài liệu)."]
- behavior_contract: {"affordances":"Tag \"(Wave 2 Roadmap)\" trung tính rõ nét trên cả Photo Booth & Dark Sky, 0 cắt chữ, 0 emoji.","edge_cases":"Đảm bảo 0 silent omissions trên toàn bộ SF-01..38 (+24b, 34b) của PowerSurfacingHelp4.pdf.","lifecycle":"0 QUndoCommand, 0 dirty; bỏ qua an toàn wave2Ext{} chưa hỗ trợ trên Desktop & WASM.","math_protocol":"Thiết kế khe mở rộng JSON wave2Ext{} trên SubDCage / .tcproj v3 đảm bảo tương thích xuôi.","parameters_defaults":"6 DEFER IDs: surf.wave2.torus_cone (SF-02), align_geom (SF-10), deform_quadize (SF-22), bake_lod (SF-24), g2_3dsketch (SF-28), power_shell_dim (SF-31); 5 EXCLUDE: SF-14, 24b, 29, 33, 34b.","selection_sync":"0 nút stub trên Ribbon 17 nút; 6/6 lệnh tìm thấy ngay trong Command Finder [S] (cả từ khóa EN/VN)."}
- benchmark_ids: ["GB-SF-UI-01"]


## Data

### D01 — DiagnosticThickenSpec

- meaning: Tham số tạo độ dày phi phá hủy (thicknessMm, inward, rimProfile=SoftBevel mặc định scan dày P5, moldClearanceOffsetMm, clampedVertexIndices)
- source: TubeCAD.SubDCore::SubDCageThickener
- units: mm / index
- direction: read/write
- validity: t > 0, 0 self-intersect, clamped < 0.7*t flagged

### D02 — TrimSplitP5Result

- meaning: Kết quả cắt/chia tấm tầng L2 (panels[] động — 3 hoặc 4+ Solids/Shells, seamGapMm=4.0000, panelUid Hungary NaN-safe, analyticCurves 2.1×, Worker L4 Solid>50f/Shell>200f)
- source: TubeCAD.SurfaceBRep::OcctSurfaceTrimSplitOps
- units: mm / uid / faces
- direction: read/write
- validity: BRepCheck Valid, slivers==0, gap 4.00±0.05 mm

### D03 — FairingBossAndPersistenceSpec

- meaning: upToBodyEmbedMm (+0.4<=0.4*t) + OuterSkinUntouched; .tcproj v3 cachedBrepZ (Q2 SHA-256 <=64 MiB); StepExportOptions allowSurfaceShells (Q3)
- source: TubeCAD.Model::ExtrudeFeature & StepPartExporter
- units: mm / bytes / sha256
- direction: read/write
- validity: 0% SubDOuterSkin touched, relVolErr < 1e-6, 0 6-pole


## Navigation

### N01 — SubDEditMode (Diagnostic Thicken) -> Finish (AsyncBRepConvert) -> Idle3D (Trim/Split / Fairing Boss / Export STEP)

- rule: Hoàn tất Sub-D bằng nút #1 Finish (chạy nền AsyncBRepConvert có progress + Cancel) rồi mở khóa các toán tử B-Rep hậu kỳ (Trim/Split Worker L4, Hero #17 Fairing Boss, Export STEP).
- destination: Idle3D B-Rep Post-Ops
- return_context: Idle3D / Double-Click to Edit SubD
- cancel: Header Cancel / Card Cancel aborts worker cleanly


## Acceptance

### AC01 — 

- rule: Diagnostic Thicken hiển thị đỉnh clamped đỏ (<70% t) + Mold Offset −0.30 mm + Soft Bevel (2.5) mặc định vỏ scan dày; Hero #17 Fairing Boss chứng minh 0% SubDOuterSkin touched; Header hiện AsyncBRepConvert progress + Cancel.
- expected: Đạt GB-SF-07, GB-SF-10, GB-SF-NEG-01, GB-SF-NEG-02, GB-SF-NEG-06.

### AC02 — 

- rule: Trim/Split tích hợp đủ 4 phát hiện Spike P5: Worker nền L4 (Solid>50f/Shell>200f, preview <50 ms), đường giải tích (2.1× fast), bảng panelUid đọc ĐỘNG theo SplitPanelsResult::panels (3 hoặc 4+ tấm), và phân tách Soft Bevel vs Master Fillet.
- expected: Đạt GB-SF-09 và GB-SF-NEG-05 (đã PASS trên SurfaceTrimSplitP5Test CTest #137).

### AC03 — 

- rule: Export STEP hiển thị banner WARN_STEP_CONTAINS_SURFACE_SHELL + Solid-only; .tcproj v3 reload cachedBrepZ <0.5 s; Command Finder [S] hiện đủ 6/6 lệnh Wave 2 (0 stub trên Ribbon).
- expected: Đạt GB-SF-11 và GB-SF-UI-01.


## Open dependencies

- P5-SPIKE-GATE CLOSED (PASSED 2026-12-05, SolidWorks Verified): 4 phát hiện thực nghiệm Spike P5 đã cập nhật đầy đủ vào INS-SF-04/F01, F03, F04.
- PENDING USER REVIEW (chưa freeze B01): Mời kiểm duyệt trọn gói INS-SF-04 trên cả Photo Booth & Dark Sky trước khi ra lệnh freeze B01.

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
