# INS-SW-09 / B01 — Sheet Metal Ribbon, Shop Rules (UP-02) & Base Flange + STL (UP-06)

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-sm-ribbon-base-flange-light, v2-shop-rules-kfactor-dark
- functions: F01, F02, F03, F04
- data: D01, D02, D03
- navigation: N01, N02
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SW-09-B01: duyệt

## Functions

### F01 — Sheet Metal CommandManager Domain Tab #3 (3-Tier Vector Ribbon)

- disposition: ADAPT_INTENTIONAL
- upgrade_source: TubeCAD Desktop UI v2.0 CommandManagerBarV2 (SPEC_DESKTOP_UI_V2)
- rule: Thêm Domain Tab "Sheet Metal" sát đáy Ribbon giữa "Sketch" và "Tube & Weldments", phân tầng 3 cấp bằng 21 vector SVG riêng biệt (0 trùng lặp, 0 emoji, 0 cắt chữ ở 1366x768 trên cả Photo Booth & Dark Sky): BASE & RULES | FLANGES & BENDS | CORNERS & CUTS | FLAT, DFM & EXPORT; mọi lệnh đều tìm thấy qua Command Finder [S].
- source: R60 PDF1 (R64 r_sheet_metal_toolbar.htm) + SPEC_DESKTOP_UI_V2
- trigger: Click Tab "Sheet Metal" hoặc tìm lệnh qua Command Finder [S].
- preconditions: Tài liệu Part đang mở.
- data_effect: Chuyển dải Ribbon sang cụm công cụ Sheet Metal và phát tín hiệu QAbstractButton::toggled chuẩn UIA.
- cancel_or_failure: Esc trả về trạng thái rảnh; giữ nguyên Tab hiện hành.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-sm-ribbon-base-flange-light","v2-shop-rules-kfactor-dark"]
- behavior_contract: {"affordances":"100% Vector SVG sắc nét (FusionSvgRenderer), hover pill, active blue border #0696D7/#38BDF8, tooltip mô tả đầy đủ phím tắt và nhóm lệnh.","edge_cases":"Không tràn ngang ở 1366x768; hỗ trợ bộ gõ tiếng Việt IME và phím tắt [S] Command Finder.","lifecycle":"Đồng bộ trạng thái enable/disable theo ngữ cảnh (vd lệnh Edge Flange/Flatten sáng khi có >= 1 Sheet-Metal Body; Bend Notch sáng khi đang xem Flat/Tri-View).","math_protocol":"N/A (UI Shell Layer 4; tuân thủ MainWindow.cpp <= 380 dòng qua ModernRibbonSpecs.cpp).","parameters_defaults":"6 Domain Tabs (Features | Sketch | Sheet Metal | Tube & Weldments | 3D Scan | Evaluate & Export); 4 nhóm lệnh: BASE & RULES, FLANGES & BENDS, CORNERS & CUTS, FLAT/DFM/EXPORT.","selection_sync":"Chuyển Tab không làm mất đối tượng đang chọn trong Feature History / 3D Viewport / Instant Measure; bật sáng trạng thái active pill khi lệnh modal đang mở."}
- benchmark_ids: ["GB-SM-UI-01"]

### F02 — Unified Shop Sheet-Metal Rules (UP-02) & Root Sheet-Metal Bend Parameters

- disposition: UPGRADE
- upgrade_source: UP-02 (Autodesk Fusion 360 / Inventor Sheet Metal Rules)
- rule: Hợp nhất Material, Thickness T, Inside Bend Radius R, V-Die, Bend Allowance (K-Factor / BA / BD / Bend Calculation Table), Auto-Relief (Rectangular / Obround / Tear, Ratio) và Default Corner Gap vào 1 preset "Shop Sheet-Metal Rule" (sẵn bộ xưởng VN: SS400 / Inox 304 / Al 5052 x 1.0..6.0 mm x V8..V50). Đổi 1 Rule tự động cập nhật đồng bộ toàn bộ chi tiết trừ các đường chấn có Local Override; vẫn cho nhập/xuất SW Gauge Table CSV.
- source: R60 PDF2,5,7,8,10 (R65/R67/R68/R69/R70) + Benchmark UP-02
- trigger: Click "Shop Rules" trên Ribbon, Double-Click node "Sheet-Metal" trên Feature Tree, hoặc chọn Rule ngay trong thẻ Base Flange.
- preconditions: Luôn khả dụng; áp dụng cho Sheet-Metal Body hiện hành hoặc làm mặc định cho body mới.
- data_effect: Cập nhật SheetMetalRuleSpec trên PartDocument, tính lại toàn bộ Bend Tree 3D + Flat Pattern 2D + ngưỡng V-Die DFM trong 1 bước QUndoCommand.
- cancel_or_failure: Esc / Cancel khôi phục nguyên Rule cũ không làm bẩn cây lịch sử; từ chối T <= 0, R <= 0, K ngoài (0, 1).
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-shop-rules-kfactor-dark"]
- behavior_contract: {"affordances":"Segmented material switcher (SS400 | Inox 304 | Al 5052 | Custom), live equation verification panel (BA, OSSB, BD, L_flat), checkbox \"Sync All Bends (Keep Local Overrides)\".","edge_cases":"Từ chối K <= 0 hoặc K >= 1, T <= 0.1 mm hoặc R < 0.05 mm; cảnh báo ngay nếu R < 0.8*T trên Inox/Nhôm cứng hoặc V-Die < 6*T.","lifecycle":"Edit in-place trên node Sheet-Metal, QUndoCommand nguyên tử, lưu/nạp JSON .tcproj schema v3 (tương thích ngược v2), đồng bộ TubeScript sheet_rule(...) trên Desktop & WASM.","math_protocol":"BA = pi*(R + K*T)*(A/180); OSSB = tan(A/2)*(R + T); BD = 2*OSSB - BA; L_flat(OVS) = L1 + L2 - BD; sai số chiều dài triển khai <= 0.01 mm; hỗ trợ bảng góc ISO/DIN Bend Calculation.","parameters_defaults":"Default: SS400-2.0-V16 (T=2.0 mm, R=2.0 mm, V-Die=V16, K=0.42, Auto-Relief=Obround 0.5*T, Corner Gap=0.50 mm). Modes allowance: K-Factor | Bend Allowance | Bend Deduction | Bend Table CSV.","selection_sync":"Đổi Rule trong Card lập tức cập nhật huy hiệu cạnh node \"Sheet-Metal\" ở Feature History, bảng Bend Table và chỉ số BA/BD trên EngineeringStatusBarV2."}
- benchmark_ids: ["GB-SM-01","GB-SM-02","GB-SM-NEG-05"]

### F03 — Base Flange / Tab + Open-Sketch Contour Flange + STL Fit Plane Start (UP-06)

- disposition: UPGRADE
- upgrade_source: UP-02 (Shop Rules) + UP-03 (Solid Edge Contour Flange) + UP-06 (TubeCAD STL Fit Plane / Live Section)
- rule: Sketch kín trên Base Plane / FitPlane STL / Live Section -> đùn tấm phẳng độ dày T theo Shop Rule (nếu đồng phẳng & chạm Sheet-Metal Body sẵn có -> tự hành xử như "Tab" nối gộp Merge Result). Sketch hở đa đoạn (chữ L/U/Z) -> tự nhận diện Contour Flange đa đoạn chấn, tự bo góc bằng Inside Radius R tại mọi đỉnh nối, hỗ trợ Direction 1 & 2 (Blind / Mid-Plane / Up to Vertex / Up to Surface / Up to STL).
- source: R60 PDF3-4 (R66 r_base_flange_propertymanager.htm) + Benchmark UP-02, UP-06
- trigger: Click "Base Flange / Tab" trên Ribbon (hỗ trợ cả Pre-select Sketch/FitPlane lẫn Tool-First tự mở Sketch).
- preconditions: Có Sketch 2D hợp lệ (kín hoặc hở liên tục không tự cắt) hoặc chọn Plane/FitPlane STL để vẽ ngay.
- data_effect: Tạo node Root "Sheet-Metal" (nếu chưa có) + BaseFlangeFeature (gồm Bend Tree các cung trụ tự sinh nếu là Sketch hở) vào BodyRegistry.
- cancel_or_failure: Esc / Cancel hủy sạch Ghost Preview 3D, không tạo node Sheet-Metal mồ côi.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-sm-ribbon-base-flange-light"]
- behavior_contract: {"affordances":"Live 3D B-Rep preview (thân xanh cyan, vùng trụ uốn tô vàng hổ phách), mũi tên kéo chiều sâu D1, nút nổi \"⇄ Flip Thickness\" trên canvas, 1 banner tổng hợp số bend & Min Flange DFM.","edge_cases":"Từ chối sketch hở tự giao hoặc đoạn ngắn hơn R+T gây mất cạnh bo; báo ERR_SKETCH_SELF_INTERSECT không phá hỏng document.","lifecycle":"Double-Click / RMB Edit Feature in-place (chuyển giữa Open/Closed Sketch an toàn), Rollback, Suppress, Undo/Redo, .tcproj roundtrip, TubeScript base_flange(...) trên Desktop & WASM.","math_protocol":"OCCT 7.9.0: Closed wire -> Planar plate + BRepPrimAPI_MakePrism(T); Open polyline -> Offset 2D chính xác giữ tiếp tuyến G1 tại cung tròn R_in / R_out = R_in + T, sinh BendNode với góc A chính xác <= 0.001 deg & thể tích dương BRepCheck valid.","parameters_defaults":"Shop Rule (default active preset), From (Sketch Plane / Offset / Surface), Direction 1/2 (Blind / Mid-Plane / Up to Vertex / Up to Surface / Up to STL, default Mid-Plane 80mm cho open contour), Thickness T (kế thừa Rule), Reverse Direction, Symmetric, Override K/Auto-Relief (collapsed).","selection_sync":"Pre-select Sketch hoặc FitPlane1 từ Tree/3D điền ngay Selection Chip; hỗ trợ Tool-First (chưa có Sketch -> nhắc chọn mặt/FitPlane STL -> tự vào Sketch 2D -> Exit Sketch nhảy thẳng vào Base Flange)."}
- benchmark_ids: ["GB-SM-01","GB-SM-03","GB-SM-13","GB-SM-NEG-01"]

### F04 — Sheet-Metal Feature History Tree, Bend Tree & Entities DFM Pill

- disposition: ADAPT_INTENTIONAL
- upgrade_source: TubeCAD DualZoneSidebarPanel (SPEC_DESKTOP_UI_V2)
- rule: Hiển thị cây Feature History chuẩn SOLIDWORKS trên DualZoneSidebarPanel: node gốc "Sheet-Metal" gắn huy hiệu Rule, feature lồng Sketch con, node "Flat-Pattern1" ở đáy cây trên Rollback Bar hổ phách; ngăn dưới "ENTITIES & BOM" hiển thị Sheet-Metal Bodies (kèm kích thước phôi Blank LxW & số đường chấn) cùng nút "DFM: Brake OK / Alert".
- source: R60 PDF2 (R65 HIDD_SHEET_METAL_FEATURE.htm) + SPEC_DESKTOP_UI_V2
- trigger: Tự động cập nhật khi có Sheet-Metal Body; click/RMB trên từng node để Edit / Suppress / Rollback / Export DXF.
- preconditions: Có >= 1 Sheet-Metal Body trong PartDocument.
- data_effect: Đồng bộ 3 chiều Feature Tree <-> 3D Viewport <-> Tri-View 2D & Bend Table.
- cancel_or_failure: Filter box (:sheet, :bend, :dfm) lọc tức thì không làm mất dữ liệu.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-sm-ribbon-base-flange-light","v2-shop-rules-kfactor-dark"]
- behavior_contract: {"affordances":"Huy hiệu màu (SS400 2mm xanh ngọc, ETCH tím magenta, DFM đỏ), thanh kéo Rollback Bar hổ phách, pill \"DFM: Brake OK / N Alert\" 1 dòng không gãy.","edge_cases":"Đa thân Sheet-Metal (Multi-body Sheet Metal) hiển thị mỗi body với Rule/Blank/Bend Count độc lập không đè nhau.","lifecycle":"Hỗ trợ đầy đủ RMB Edit Feature, Edit Sketch, Suppress/Unsuppress, Rollback to Here, Export Flat DXF 1:1 trực tiếp từ Body hoặc Flat-Pattern1.","math_protocol":"Tính lại Bounding Box phôi phẳng (Blank L x W x T) và tổng số bend O(N_bends) sau mỗi recompute.","parameters_defaults":"Mặc định thu gọn \"Origin & Base Planes (4)\", mở sẵn \"Sheet-Metal\" và ngăn \"Sheet-Metal Bodies (N)\"; Rollback Bar ở cuối cây.","selection_sync":"Click bất kỳ node Sheet-Metal Feature hoặc Body nào sẽ đồng bộ highlight 3D face/bend, Tri-View 2D bend line, Selection Breadcrumb và Instant Measure."}
- benchmark_ids: ["GB-SM-UI-01"]


## Data

### D01 — ShopSheetMetalRule

- meaning: Bộ quy chuẩn chấn tôn xưởng hợp nhất (Material, T, R_in, V-Die, AllowanceMode, K-Factor/BA/BD, ReliefType, ReliefRatio, DefaultCornerGap)
- source: TubeCAD.SheetMetalCore::ShopRuleCatalog
- units: mm / ratio / deg
- direction: read/write
- validity: T > 0.1, R >= 0.05, 0 < K < 1, V > 0

### D02 — BaseFlangeSpec

- meaning: Tham số Base Flange / Tab / Open Contour Flange (sketchId, hostPlaneRef, isOpenContour, dir1/2, depthMm, upToStlGapMm, reverseThickness, localOverride)
- source: TubeCAD.Model::BaseFlangeFeature
- units: mm
- direction: read/write
- validity: valid non-self-intersecting sketch

### D03 — BendCalculationReadout

- meaning: Kết quả toán học triển khai live (neutralOffsetMm, bendAllowanceMm, ossbMm, bendDeductionMm, blankWidthMm, blankLengthMm)
- source: TubeCAD.SheetMetalCore::BendMath
- units: mm
- direction: read
- validity: finite, error <= 0.01 mm


## Navigation

### N01 — Ribbon Sheet Metal -> Base Flange / Shop Rules

- rule: Mở FloatingCommandCard neo cạnh phải Sidebar (256px) không che Feature Tree; giữ nguyên HUD & Viewport 3D.
- destination: FloatingCommandCard
- return_context: Sheet Metal Tab Idle
- cancel: Esc / ✕

### N02 — Tool-First Base Flange -> Auto Sketch on FitPlane1

- rule: Khi chưa có Sketch, chọn Base Flange nhắc chọn mặt/FitPlane STL -> mở Sketch 2D -> Exit Sketch quay thẳng vào Base Flange Card.
- destination: Sketch 2D -> BaseFlangeCard
- return_context: Sheet Metal Tab
- cancel: Esc discards unsaved sketch


## Acceptance

### AC01 — 

- rule: Tab "Sheet Metal" hiển thị đủ 4 nhóm công cụ với 21 icon SVG phân biệt (0 trùng, 0 emoji, 0 cắt chữ) ở 1366x768 trên cả Photo Booth & Dark Sky.
- expected: 0 lỗi bố cục hoặc tương phản; MainWindow.cpp giữ nguyên <= 380 dòng.

### AC02 — 

- rule: Đổi 1 Shop Rule (vd SS400 2.0mm V16 -> SS400 3.0mm V24) cập nhật đồng bộ T, R, K-Factor, L_min V-Die DFM, hình học 3D và chiều dài phẳng trong 1 thao tác Undo được.
- expected: BA/BD/L_flat khớp công thức SOLIDWORKS với sai số <= 0.01 mm.

### AC03 — 

- rule: Base Flange tạo được cả tấm kín (Closed Sketch) lẫn Contour Flange 2 đường chấn từ Sketch chữ U hở trên FitPlane1 STL.
- expected: Khối B-Rep hợp lệ BRepCheck, 0 tự giao, lưu/mở .tcproj nguyên vẹn.


## Open dependencies

- DECISION GATE Q1: Xác nhận bộ preset mặc định "Shop Sheet-Metal Rules" cho xưởng VN (SS400 / Inox 304 / Al 5052, độ dày 1.0..6.0 mm, V-Die 8*T) và vị trí Tab "Sheet Metal" là Domain Tab #3 ngay sau "Sketch".

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
