# INS-SW-12 / B01 — Tri-View (UP-01), Brake DFM & Fold Sim (UP-05), DXF 5-Layer & Co-Pilot

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-triview-flat-bendtable-dfm-light, v2-fold-sim-dxf-copilot-dark
- functions: F01, F02, F03, F04, F05, F06-DEFER-PHASE2
- data: D01, D02, D03
- navigation: N01, N02
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SW-12-B01: duyệt

## Functions

### F01 — Simultaneous Tri-View (3D ↔ 2D Live Flat Pattern ↔ Interactive Bend Table UP-01) + Flatten / Reorder Bends

- disposition: UPGRADE
- upgrade_source: UP-01 (Onshape Simultaneous Sheet Metal)
- rule: Mở ngăn chia phải "Tri-View Flat 2D" (472 px) ngay trong Viewport 3D: nửa trên hiển thị bản trải phẳng 2D 1:1 theo đúng 5 màu layer DXF (CUT_OUTER, CUT_INNER, BEND_UP, BEND_DOWN, ETCH, khung Bounding Box L×W & mũi tên Grain Direction); nửa dưới là "Interactive Bend Table" (ID, Seq #, Dir UP/DN, Angle°, R, K-Factor, BA, Bend↔Rip, DFM). Click bất kỳ dòng nào hoặc đường chấn 2D/3D lập tức highlight đồng bộ 2 chiều; sửa trực tiếp R, K-Factor, thứ tự chấn (Reorder Bends R91) hoặc đổi Bend↔Rip ngay trong bảng sẽ recompute sống (< 40 ms) và khoanh đỏ tức thì nếu phôi phẳng tự giao (ERR_FLAT_SELF_INTERSECTION)! Vẫn giữ nút Flatten truyền thống.
- source: R63 PDF1-3,7 (R88 r_flat_pattern_propertymanager.htm, R91 HIDD_BEND_REORDER.htm) + Benchmark UP-01
- trigger: Click nút Hero "Tri-View Flat 2D" trên Ribbon hoặc Double-Click "Flat-Pattern1" trên cây lịch sử.
- preconditions: Có >= 1 Sheet-Metal Body hợp lệ.
- data_effect: Tạo/cập nhật FlatPatternProjection2D song song; sửa ô inline trong Bend Table ghi 1 bước QUndoCommand cục bộ trên BendNode tương ứng.
- cancel_or_failure: Click lại "Tri-View Flat 2D" hoặc bấm Esc thu gọn ngăn; nếu có lỗi tự giao phôi phẳng vẫn hiển thị bản 2D kèm tô đỏ vùng chồng lấn để kỹ sư sửa ngay.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-triview-flat-bendtable-dfm-light"]
- behavior_contract: {"affordances":"Thanh phân tách kéo giãn độ rộng drawer, zoom/pan độc lập khung 2D, bảng chú giải 5 màu layer DXF, ô chỉnh inline viền xanh dương.","edge_cases":"Đa thân Sheet-Metal cho phép chọn body đang xem ở đầu drawer; tự gắn nhãn \"Read-Only\" nếu đang Rollback phía trên feature.","lifecycle":"Mọi sửa đổi R/K/Order#/Bend↔Rip trong bảng lưu trực tiếp vào .tcproj v3, hỗ trợ Undo/Redo và đồng bộ sang Bend_Tables.csv + WASM.","math_protocol":"OCCT 7.9.0 + BendGraphUnfolder: Quét DFS từ Fixed Face xoay tuần tự các mặt con về mặt phẳng chuẩn với dịch chuyển neutral arc BA = pi*(R+K*T)*A/180; kiểm tra đa giác tự giao 2D O(E log E) (Sweep-line/BOPAlgo) báo chính xác diện tích & vùng chồng lấn.","parameters_defaults":"MergeFaces=ON, ShowBendNotes=ON (UP/DN Angle° R), ShowBoundingBox=ON, ShowGrainDirection=ON, InlineEdit=[Order#, R, K-Factor, Bend↔Rip].","selection_sync":"Đồng bộ chọn 4 chiều thời gian thực: 3D Bend Cylinder <-> 2D Flat Bend Line <-> Interactive Bend Table Row <-> Feature Tree Feature."}
- benchmark_ids: ["GB-SM-01","GB-SM-14","GB-SM-NEG-01"]

### F02 — Live Press-Brake DFM (4 Luật Xưởng: Tự Giao, V-Die, Lỗ/Rãnh, Relief UP-05)

- disposition: UPGRADE
- upgrade_source: UP-05 (SendCutSend / Protocase Designer Instant Press-Brake DFM)
- rule: Tự động kiểm tra 4 luật Press-Brake DFM sống sau mỗi thay đổi, gắn kết quả lên "DFM Pill" ở Sidebar, khoanh đỏ/vàng trên cả 3D & 2D và đẩy thẳng vào AI Co-Pilot VerifierLoop: (1) ERR_FLAT_SELF_INTERSECTION (chồng phôi phẳng > 0.01 mm²), (2) WARN_MIN_FLANGE_VDIE (L_min < max(4T+R, 0.7*V)), (3) WARN_HOLE_TO_BEND (lỗ tròn d < 2.5T+R; rãnh song song d < 4T+R), (4) WARN_MISSING_RELIEF (chiều sâu rãnh thoát < T+R).
- source: Benchmark UP-05 (SendCutSend / Protocase Instant DFM)
- trigger: Chạy ngầm liên tục sau mỗi rebuild; click DFM Pill hoặc "Press-Brake DFM" để mở thẻ chi tiết & bấm [Locate] phóng thẳng vào lỗi.
- preconditions: Có >= 1 Sheet-Metal Body gắn Shop Rule (có V-Die).
- data_effect: Sinh PressBrakeDfmReport (chỉ đọc, không phá hủy hình học) đồng bộ lên 3D/2D overlays và VerifierLoop.
- cancel_or_failure: Esc ẩn hộp chi tiết DFM; không bao giờ crash hoặc khóa thao tác chỉnh sửa của kỹ sư.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-triview-flat-bendtable-dfm-light"]
- behavior_contract: {"affordances":"Thẻ \"Press-Brake Live DFM (4 Rules)\" tóm tắt xanh/đỏ góc trên 3D, vòng tròn đỏ nháy quanh lỗ/cánh vi phạm trên cả 3D & 2D, và Sidebar DFM Pill.","edge_cases":"Phân biệt chính xác rãnh dài (slot) song song đường chấn (4T+R) vs lỗ tròn (2.5T+R); không báo false-positive khi d >= ngưỡng.","lifecycle":"Không làm bẩn undo stack hay file .tcproj; báo cáo DFM được nhúng vào JSON của AI Co-Pilot VerifierLoop và cảnh báo trước khi xuất Shop Pack.","math_protocol":"Khoảng cách 2D chính xác trên mặt phẳng triển khai giữa biên lỗ/rãnh với đường tiếp tuyến vùng chấn (tangent bend zone); kiểm tra tự giao 2D O(E log E) với diện tích giao > 0.01 mm².","parameters_defaults":"DFM Thresholds: L_min = max(4T+R, 0.7*V_die), HoleToBend = 2.5T+R, SlotToBend = 4.0T+R, ReliefDepth = T+R (kế thừa T, R, V-Die từ Shop Rule).","selection_sync":"Click nút [Locate] cạnh bất kỳ lỗi DFM nào tự phóng tới (zoom-to) và nháy đỏ đúng lỗ/cánh/góc trên cả 3D và 2D Flat Pattern + đánh dấu đỏ dòng feature trên Tree."}
- benchmark_ids: ["GB-SM-NEG-01","GB-SM-NEG-02","GB-SM-NEG-03","GB-SM-NEG-04"]

### F03 — Thanh Trượt Mô Phỏng Gấp 0%..100% & Kiểm Sơ Bộ Va Chạm Dao Chấn (Advisory UP-05)

- disposition: UPGRADE
- upgrade_source: UP-05 (TruTops Boost / BySoft / Radbend Press-Brake Fold Simulation)
- rule: Chế độ "Fold Sim 0%..100%" trượt mô phỏng gập tuần tự theo đúng thứ tự chấn Seq #1..#N từ Bend Table (hỗ trợ Reorder Bends R91), đồng thời kiểm tra sơ bộ khe hở va chạm giữa các cánh đang chấn với bao hình dao trên (Gooseneck / Straight Punch) & cối V-Die; hiển thị rõ nhãn "Advisory Pre-Check" (không sinh G-code máy chấn CNC vật lý).
- source: Benchmark UP-05 (Radbend / TruTops Boost) + R63 PDF7 (R91 HIDD_BEND_REORDER.htm)
- trigger: Click nút Hero "Fold Sim 0..100%" trên Ribbon Sheet Metal.
- preconditions: Có >= 1 Sheet-Metal Body có >= 1 đường chấn và V-Die từ Shop Rule.
- data_effect: Biến đổi ma trận góc gập tạm thời t in [0..1] trên nhánh BendTree theo thứ tự Seq #1..#N để dựng preview 3D (chỉ đọc).
- cancel_or_failure: Esc / đóng thanh Fold Sim lập tức trả chi tiết về trạng thái 100% Folded 3D ban đầu.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-fold-sim-dxf-copilot-dark"]
- behavior_contract: {"affordances":"Thanh trượt xanh lam-ngọc mượt mà, bao hình dao Gooseneck/Straight màu hổ phách nét đứt, cối V-Die và chỉ số Min Clearance (+mm xanh SAFE / -mm đỏ COLLISION).","edge_cases":"Hộp sâu chữ C có gờ gấp trong (return flange) phải báo WARN_PUNCH_COLLISION với Straight Punch và xác nhận khoảng hở dương an toàn khi đổi sang Gooseneck Punch.","lifecycle":"Hoàn toàn không làm bẩn QUndoStack hay hình học lưu trong .tcproj; tuân thủ biên giới an toàn Decision Gate Q5 (Advisory only, không xuất NC/G-code).","math_protocol":"Kiểm va chạm dao dùng BVH/BRepExtrema giữa nhánh tôn quay theo góc A*t và biên dạng Punch 2D đùn dọc trục chấn; tại t=0% chi tiết phẳng z=T, tại t=100% khớp 3D gốc <= 0.01 mm.","parameters_defaults":"Punch Profile = Gooseneck (default) | Straight; V-Die = kế thừa Shop Rule (vd V16 88°); Slider = 0%..100% + Step #1..#N; ModeBadge = Advisory Pre-Check.","selection_sync":"Click bước Step #k trên thanh trượt hoặc đổi thứ tự Seq # trong Bend Table tự cập nhật chuỗi hoạt ảnh & góc mở tương ứng."}
- benchmark_ids: ["GB-SM-14","GB-SM-NEG-07"]

### F04 — 1-Click DXF 5-Layer Chuẩn Máy Laser + Bend_Tables.csv trong Unified Shop Pack (UP-06)

- disposition: UPGRADE
- upgrade_source: UP-06 (TubeCAD Unified Shop Pack + Solid Edge/TRUMPF 5-Layer DXF)
- rule: Xuất 1-click file DXF 1:1 (R12 AC1009, $INSUNITS=4 mm, 0 nét trùng, vòng ngoài CCW, lỗ trong CW) tự động tách sạch 5 layer chuẩn máy cắt Laser CNC: CUT_OUTER (trắng/cyan), CUT_INNER (xanh lam), BEND_UP (xanh lá nét đứt), BEND_DOWN (hổ phách gạch chấm), ETCH (tím magenta), kèm bảng Bend_Tables.csv (Bend ID, Seq, Dir, Angle°, Inside R, K-Factor, BA, BD, V-Die, Blank L×W) tự động đóng gói vào Unified Shop Pack (.zip / TCEX_ZIP) cùng với Tube STEP, YBC CSV & CutList_BOM.csv!
- source: R63 PDF4-6 (R89 HIDD_DVE_PART_EXPORT_OPTIONS.htm, R90 t_Saving_Sheet_Metal_Flat_Patterns_DXF_Files.htm) + Benchmark UP-06
- trigger: Click "DXF 5-Layer Pack" trên Ribbon Sheet Metal, RMB "Export Flat DXF 1:1" trên Flat-Pattern1, hoặc gọi "Fabrication Pack" / MCP tool cad.export_shop_pack.
- preconditions: Có >= 1 Sheet-Metal Body trải phẳng hợp lệ (cảnh báo chặn mềm nếu còn ERR_FLAT_SELF_INTERSECTION).
- data_effect: Ghi nguyên tử qua QSaveFile (Desktop) hoặc in-memory TCEX_ZIP (WASM/MCP) các file SheetMetal_FlatPatterns_1to1/<Body>.dxf và Bend_Tables.csv.
- cancel_or_failure: Esc / Cancel không ghi file; nếu ERR_FLAT_SELF_INTERSECTION chặn xuất mặc định (chỉ cho Force Export khi người dùng xác nhận).
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-fold-sim-dxf-copilot-dark"]
- behavior_contract: {"affordances":"Checkbox chọn từng layer trên Card + xem trước trực tiếp 5 màu layer ngay trong Tri-View 2D.","edge_cases":"Từ chối ghi file nếu lỗi self-intersection chưa được xác nhận; tránh trùng tên body khi xuất hàng loạt bằng hậu tố _01, _02.","lifecycle":"Đồng bộ 100% giữa Desktop C++ exporter, WASM in-memory TCEX_ZIP và MCP tool cad.export_shop_pack.","math_protocol":"Kiểm chứng hình học DXF đầu ra: 100% thực thể LINE/ARC/CIRCLE nằm trên Z=0, 0 đoạn trùng đè (dedupe <= 0.005mm), vòng CUT_OUTER khép kín <= 0.001mm, $INSUNITS=4, tọa độ dịch về góc (0,0) dương.","parameters_defaults":"Format=DXF R12 (AC1009) 1:1 mm, Layers=[CUT_OUTER, CUT_INNER, BEND_UP, BEND_DOWN, ETCH] tất cả ON, IncludeBendTablesCsv=ON, MergeCollinearSegments=ON, DeduplicateTol=0.005mm.","selection_sync":"Cho phép xuất riêng 1 Sheet-Metal Body đang chọn hoặc xuất lô toàn bộ Sheet-Metal Bodies trong dự án."}
- benchmark_ids: ["GB-SM-15","GB-SM-NEG-01"]

### F05 — Multi-Domain STL/Wrench/TIG DFM + TubeScript v3 (Python ↔ WASM) & AI Co-Pilot Ctrl+K Parity (UP-06)

- disposition: UPGRADE
- upgrade_source: UP-06 (TubeCAD Multi-Domain Scan/Tube + AI Co-Pilot v2 Dual-Edition Sync)
- rule: Mọi Sheet-Metal Body tham gia nguyên bản vào bộ kiểm định đa miền của TubeCAD (StlCollisionClearanceMap chống đâm lưới Scan, VirtualWrenchClearanceChecker DIN 3124 cho lỗ trên cánh tôn, TigTorchClearanceChecker 24 điểm tại mối hàn Sheet↔Tube). Mở rộng ngôn ngữ TubeScript v3 đồng bộ lockstep 1:1 giữa Python Desktop và TypeScript Web Lite (tubecad_kernel.wasm), nối thẳng vào AI Co-Pilot Ctrl+K Ghost Preview + VerifierLoop (kiểm tra tự động cả 4 luật Press-Brake DFM trước khi trả lời)!
- source: Benchmark UP-06 + UPGRADE_STATUS.md (AI Co-Pilot v2 Dual-Edition)
- trigger: Nhấn Ctrl+K gõ mô tả pát tôn chấn bằng tiếng Việt/Anh, chạy TubeScript trên Desktop/Web, hoặc chạy DFM / TIG Check.
- preconditions: Co-Pilot mode L2/L3 hoặc phiên làm việc Desktop/WASM đang mở.
- data_effect: Sinh Non-Destructive Ghost Preview được C++ Sandbox Worker + VerifierLoop kiểm chứng Press-Brake DFM -> nhấn Tab để Commit vào Feature History.
- cancel_or_failure: Esc / Reject xóa sạch Ghost; nếu kịch bản AI vi phạm Press-Brake DFM (vd lỗ sát đường chấn) -> VerifierLoop trả về mã lỗi cụ thể để AI tự sửa trước khi hiện cho người dùng.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-fold-sim-dxf-copilot-dark"]
- behavior_contract: {"affordances":"Thanh Co-Pilot Ghost dưới đáy Viewport hiển thị huy hiệu xanh \"✓ VerifierLoop: DFM OK\" / [✓ Accept (Tab)] / [✎ Tune] / [✕ Reject].","edge_cases":"Khi L0 Off, không bật Co-Pilot hoặc Ghost; kịch bản AI vượt giới hạn số bend (> 64) hoặc tạo tự giao bị VerifierLoop chặn sạch.","lifecycle":"Đảm bảo SandboxRpcHostFsGuard không ghi file trái phép; chạy bộ Eval Suite v3 Sheet Metal (Pass@1) + Vitest WASM.","math_protocol":"Độ lệch diện tích, thể tích và kích thước phôi phẳng giữa Desktop C++ OCCT 7.9.0 và Web Lite tubecad_kernel.wasm phải <= 0.01 mm trên cùng 1 kịch bản TubeScript.","parameters_defaults":"TubeScript v3 API: sheet_rule(), base_flange(), edge_flange(), miter_flange(), hem(), jog(), sketched_bend(), closed_corner(), break_corner(), corner_relief(), normal_cut(), bend_notch(), laser_etch(), tab_and_slot(), unfold_step(), export_sheet_dxf().","selection_sync":"Tận dụng Active Selection + UniversalMeasure gửi ngữ cảnh STL FitPlane / Tube RHS đang chọn vào Ctrl+K; hỗ trợ \"✎ Tune in Card\" mở lại đúng FloatingCommandCard của cánh tôn vừa tạo."}
- benchmark_ids: ["GB-SM-16","GB-SM-NEG-02","GB-SM-NEG-03"]

### F06-DEFER-PHASE2 — Danh mục 7 Lệnh Chuyên Biệt SOLIDWORKS Đề Xuất Chia Phase 2 (DEFER — Chờ User Chốt Tại Review Gate)

- disposition: DEFER
- upgrade_source: Zero-Omission Disposition Gate (R63 PDF10..26)
- rule: DEFER (Đề xuất tách sang Phase 2 để giữ gọn kiến trúc Phase 1, KHÔNG bỏ im lặng — trình rõ tại Cổng duyệt thiết kế để user quyết định): (1) Lofted-Bend (R93 — chuyển tiếp tròn-vuông đa đoạn chấn / Formed + Bend Deviation), (2) Swept Flange (R94 — cánh quét 3D/hình nón phức tạp), (3) Forming Tool (R95 — thư viện chày cối dập .SLDFTP louver/lance), (4) Stamp (R96 — dập nổi tự do SW 2024/2025), (5) Sheet Metal Gusset (R97 — gân dập lồi xuyên góc chấn), (6) Cross-Break (R98 — gân chéo HVAC), (7) Vent (R99 — lưới tản nhiệt đa vành, thuộc Fastening Features trong SW).
- source: R63 PDF10-26 (R93/R94/R95/R96/R97/R98/R99)
- gate: DEFER_USER_DECISION_REQUIRED
- behavior_contract: {"affordances":"Nếu gõ tên các lệnh này trong Command Finder [S], hiển thị rõ trạng thái \"(Phase 2 Roadmap)\" thay vì không phản hồi.","edge_cases":"File STEP nhập ngoài có louver/dập nổi (Forming/Stamp) được BendGraphUnfolder gắn cờ \"Faces To Exclude\" (như R88) để vẫn trải phẳng được phần tôn xung quanh!","lifecycle":"Giữ nguyên Schema .tcproj v3 có trường mở rộng cho Phase 2 mà không phá vỡ tương thích ngược.","math_protocol":"Lofted-Bend yêu cầu chia mặt khai triển trụ/nón (triangulation/facet bend lines); Forming Tool & Stamp yêu cầu biến dạng cục bộ không khai triển phẳng tuyến tính (non-developable stamping).","parameters_defaults":"Đã trích xuất đầy đủ tham số PropertyManager trong R63 PDF10..26 sẵn sàng mở ở Phase 2.","selection_sync":"Không đưa nút chết/stub lên Ribbon Phase 1 (tuân thủ Zero-Stub Rule của SPEC_DESKTOP_UI_V2)."}
- benchmark_ids: ["GB-SM-12"]


## Data

### D01 — SimultaneousTriViewState

- meaning: Trạng thái đồng bộ 2 chiều giữa 3D Folded, 2D Flat Pattern (5 layers, bounding box, grain dir) và Interactive Bend Table
- source: TubeCAD.SheetMetalCore + SheetMetalTriViewDrawer
- units: mm / deg
- direction: read/write
- validity: latency < 40 ms typical

### D02 — PressBrakeDfmReport

- meaning: Báo cáo sống 4 luật Press-Brake DFM (selfIntersections[], minFlangeViolations[], holeToBendViolations[], reliefViolations[], punchClearanceMm)
- source: TubeCAD.SheetMetalCore::PressBrakeDfmEngine
- units: mm
- direction: read
- validity: 0 false negatives on golden negative vectors

### D03 — SheetDxf5LayerExportPack

- meaning: Gói dữ liệu xuất DXF R12 5 layer + Bend_Tables.csv tích hợp Unified Shop Pack (.zip) & WASM TCEX_ZIP
- source: TubeCAD.SheetMetalCore::SheetMetalDxfExporter
- units: mm ($INSUNITS=4)
- direction: write
- validity: 0 duplicate entities, closed CCW outer wire


## Navigation

### N01 — Ribbon Tri-View Flat 2D <-> Split Viewport Drawer

- rule: Bật/tắt mượt ngăn phải 472px không làm mất góc camera 3D; kéo vách ngăn thay đổi tỷ lệ 3D/2D.
- destination: SheetMetalTriViewDrawer
- return_context: Full 3D Viewport
- cancel: Toggle button / Esc

### N02 — DFM Pill / Alert -> [Locate] -> Sync 3D + 2D

- rule: Bấm vào lỗi DFM tự phóng to đúng vùng lỗi trên cả 3D lẫn 2D Flat Pattern.
- destination: 3D + 2D Focus Target
- return_context: Sheet Metal Tab
- cancel: Esc


## Acceptance

### AC01 — 

- rule: Simultaneous Tri-View đồng bộ 2 chiều 3D ↔ 2D ↔ Bend Table; sửa trực tiếp R/K/Order#/Bend↔Rip cập nhật sống < 40 ms và bắt tức thì ERR_FLAT_SELF_INTERSECTION.
- expected: Chiều dài triển khai 2D khớp lý thuyết <= 0.01 mm.

### AC02 — 

- rule: Live Press-Brake DFM bắt chuẩn 100% 4 lỗi âm tính (tự giao phẳng, cánh < 4T+R/0.7V, lỗ < 2.5T+R / rãnh < 4T+R, thiếu Relief < T+R) và thanh trượt Fold Sim 0%..100% phát hiện va chạm dao trên.
- expected: 0 false negative trên toàn bộ Golden Negative Benchmarks.

### AC03 — 

- rule: Xuất DXF 5 layer (CUT_OUTER, CUT_INNER, BEND_UP, BEND_DOWN, ETCH) + Bend_Tables.csv trong Unified Shop Pack và chạy khớp 1:1 cùng kịch bản TubeScript trên cả Desktop CTest & Web WASM Vitest.
- expected: 0 nét trùng, $INSUNITS=4, sai số Desktop vs WASM <= 0.01 mm.


## Open dependencies

- DECISION GATE Q4: Chốt 7 lệnh chuyên biệt SOLIDWORKS (Lofted-Bend, Swept Flange, Forming Tool, Stamp, Sheet Metal Gusset, Cross-Break, Vent) tách sang Phase 2 — hay muốn kéo riêng lệnh nào (vd Lofted-Bend hoặc Sheet Metal Gusset) lên ngay Phase 1?
- DECISION GATE Q5: Xác nhận phạm vi Press-Brake Fold Sim 0%..100% ở Phase 1 dừng ở mức kiểm tra sơ bộ thứ tự chấn + bao hình dao Straight/Gooseneck & V-Die (có nhãn advisory, không tự sinh G-code máy chấn CNC thật).

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
