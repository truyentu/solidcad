# Đặc tả Thiết kế `inspire` Toàn diện: Module `Sheet Metal` (`INS-SW-09..12` × `UP-01..UP-06`) cho `TubeCAD`

- **Mã tài liệu:** `SPEC-SM-INSPIRE-MASTER`
- **Phiên bản:** `1.0 DESIGN APPROVED (B01 FROZEN)` *(User phê duyệt `"duyệt"` ngày `2026-12-04`, ghi `DEC-SC-036` — đã đóng băng `INS-SW-09..12` `B01` trong `APPROVALS.md`; `implementation_verified: false`, đang trình Kế hoạch Thực thi chi tiết chờ lệnh triển khai code)*
- **Ngày lập / Phê duyệt thiết kế:** `2026-12-04`
- **Thẩm quyền thiết kế đóng băng (`B01`):**
  - Sổ duyệt chính thức (`12/12` baselines `INS-SW-01..12` `B01` VERIFIED): [APPROVALS.md](../inspire-solidworks/APPROVALS.md)
  - Trang duyệt đóng băng (read-only): [INS-SW-09-approved.html](../inspire-solidworks/views/INS-SW-09-approved.html) · [INS-SW-10-approved.html](../inspire-solidworks/views/INS-SW-10-approved.html) · [INS-SW-11-approved.html](../inspire-solidworks/views/INS-SW-11-approved.html) · [INS-SW-12-approved.html](../inspire-solidworks/views/INS-SW-12-approved.html)
  - Báo cáo đối sánh đa CAD (`UP-01..UP-06` đã chốt): [research-sheet-metal-cross-cad-benchmark-2026-12-04.md](../research-sheet-metal-cross-cad-benchmark-2026-12-04.md)
  - Đặc tả khung UI Desktop v2.0 (đã đóng 5/5 chặng): [SPEC_DESKTOP_UI_V2.md](SPEC_DESKTOP_UI_V2.md)
  - Kế hoạch Thực thi chi tiết C++ / WASM / AI Co-Pilot (`SM-S1..SM-S7` — `DRAFT` chờ phê duyệt triển khai): [2026-12-04-sheet-metal-wave3-implementation-plan.md](../plans/2026-12-04-sheet-metal-wave3-implementation-plan.md)
  - Trang xem duyệt offline tổng hợp (draft companion) & Chỉ mục (`0` pending): [REVIEW_SHEET_METAL.html](../inspire-solidworks/drafts/REVIEW_SHEET_METAL.html) · [INDEX.html](../inspire-solidworks/drafts/INDEX.html)
  - Bộ 2 Template kiểm định đồng hành:
    - Sổ cái 6 Trục hậu kiểm: [DISCREPANCY_LEDGER_SHEET_METAL.md](../DISCREPANCY_LEDGER_SHEET_METAL.md)
    - Bộ bài test định lượng vàng (CTest + Vitest): [GOLDEN_SHEET_METAL_BENCHMARKS.md](../GOLDEN_SHEET_METAL_BENCHMARKS.md)

---

## 1. Khóa Nguồn Chính Thức SOLIDWORKS 2026 (`sources/` — `R60..R99`)

> **Lưu ý đánh số nguồn (Tránh trùng ID với `B01`):** Trong sổ duyệt đã đóng băng `INS-SW-01..08` (`B01`), mã `R01..R34` đã dùng cho các PDF/HTML Wave 1–2 và `R35..R59` đã cấp cho các file HTML nguồn gốc của `INS-SW-05..08` trong `all-01-08-inspire-sw.json` & `BASELINE.json`. Để ghép an toàn trọn bộ `INS-SW-01..12` vào `all-01-12-inspire-sw.json` mà không va chạm `Duplicate IDs in sources`, gói Sheet Metal Wave 3 nối tiếp sạch từ **`R60..R63`** (4 PDF tổng hợp verbatim + ảnh gốc) và **`R64..R99`** (36 trang HTML chính thức Dassault Systèmes SOLIDWORKS 2026 English + `325` hình/icon gốc không chỉnh sửa trong `sources/raw/figures_sm/`).

| Source ID | Tập tin lưu cục bộ (`inspire-solidworks/`) | Revision | Trang vật lý | SHA-256 (lowercase) | Trang đã render & mở kiểm bằng `read_file` |
|---|---|---|---|---|---|
| **`R60`** | `sources/R60_SW2026_SheetMetal_Toolbar_Rules_BaseFlange.pdf` | SOLIDWORKS 2026 (EN) | 12 | `8e9e32f10d4c9f4468ad092fa3e19a62861e4f3db5039a4ad41fd7d5949cfb3e` | `render-r60-v2/pdf-001,002,003,005,007,012.png` (đã sửa tương phản banner & mở kiểm `p.1,3,5,7,12`) |
| **`R61`** | `sources/R61_SW2026_Edge_Miter_Hem_Jog_SketchedBend.pdf` | SOLIDWORKS 2026 (EN) | 12 | `14b835bd6219122fdc3f29b9b1dc19f7907e26e44ed89cc921f171647a807bb8` | `render-r61-v2/pdf-001,002,006,008,010,012.png` (đã sửa banner & mở kiểm `p.1,2,8,10`) |
| **`R62`** | `sources/R62_SW2026_Corners_Relief_Cuts_TabSlot_Convert_Rip.pdf` | SOLIDWORKS 2026 (EN) | 23 | `bad9251391d2959f1d8e8394bb6173163fff4fa3bf76969dd2ee12c0342fc3b3` | `render-r62-v2/pdf-001,002,007,009,013,014,015,018,020,023.png` (đã sửa banner & mở kiểm `p.1,2,14,15,18`) |
| **`R63`** | `sources/R63_SW2026_FlatPattern_DXF_Forming_Advanced_Audit.pdf` | SOLIDWORKS 2026 (EN) | 26 | `978323e9e075d9dd65f0e2026f3ea8abf238f2d4c5a837264ec42f5936338ddc` | `render-r63-v2/pdf-001,004,010,016,018,019.png` (đã sửa banner & mở kiểm `p.1,4`) |
| **`R64..R99`** | `sources/raw/sw_sm_*.html` (36 trang nguyên bản `help.solidworks.com/2026/english/SolidWorks/sldworks/*.htm`) | SOLIDWORKS 2026 (EN) | — | Khóa SHA-256 đầy đủ trong `drafts/sheet-metal-09-12.json` | Verbatim source cho `R60..R63` (`325` ảnh vendor trong `sources/raw/figures_sm/`) |

---

## 2. Ma trận Zero-Omission Disposition (100% SOLIDWORKS 2026 Sheet Metal + 6 Nâng cấp `UP-01..UP-06`)

Quét kín **100% toàn bộ 27 lệnh trên Sheet Metal Toolbar SOLIDWORKS 2026 (`R64 r_sheet_metal_toolbar.htm`) + 5 công cụ đi kèm trên CommandManager / FeatureManager Tree / Export = `32` hạng mục SOLIDWORKS + `6` nâng cấp đối sánh (`UP-01..UP-06`) = `38` hạng mục**. **Không bỏ sót im lặng bất kỳ lệnh nào (`0` silent omissions).**

### 2.1. Toàn bộ 27 Lệnh Chính Thức Trên SOLIDWORKS 2026 Sheet Metal Toolbar (`R64`)

| # | Lệnh SOLIDWORKS 2026 (`R64`) | Nguồn PM chính thức | Nhãn Disposition | Nguồn nâng cấp / Lý do | Ánh xạ `INS-SW` | Golden Benchmarks |
|---:|---|---|---|---|---|---|
| 1 | **Base-Flange / Tab** | `R66` (`r_base_flange_propertymanager.htm`) | **`UPGRADE`** | `UP-02` (Shop Rules) + `UP-03` (Contour Open Sketch) + `UP-06` (STL FitPlane/Live Section) | `INS-SW-09 / F03` | `GB-SM-01,03,13,NEG-01` |
| 2 | **Convert to Sheet Metal** | `R84` (`HIDD_DVE_CONVERT_TO_SM.htm`) | **`UPGRADE`** | `UP-04` (SpaceClaim `BendGraphUnfolder` nhận diện & trải phẳng `.step` nhập ngoài) | `INS-SW-11 / F09` | `GB-SM-12,NEG-06` |
| 3 | **Lofted-Bend** | `R93` (`r_lofted_bends_pm.htm`) | **`DEFER`** *(Phase 2)* | Chuyển tiếp tròn–vuông chia mặt facet/triangulation nặng; trình Quyết định `Q4` | `INS-SW-12 / F06-DEFER-PHASE2` | *(Phase 2)* |
| 4 | **Edge Flange** | `R72` (`HIDD_FEAT_SM_EDGE_FLANGE.htm`), `R71` | **`UPGRADE`** | `UP-03` (`Instant3D` kéo Length/Angle) + `UP-04` (`Pull Edge`) + `UP-06` (`Up-to-STL + Weld Gap`) | `INS-SW-10 / F01, F02` | `GB-SM-04,05,13,NEG-02` |
| 5 | **Miter Flange** | `R73` (`HIDD_SHEET_METAL_DVE_MITERED_FLANGE.htm`) | **`ADOPT`** | Giữ trọn chuẩn SW (Profile vuông góc cạnh, Propagate chuỗi, Auto-Miter Gap, Start/End Offset) | `INS-SW-10 / F03` | `GB-SM-06` |
| 6 | **Hem** | `R74` (`HIDD_SM_HEM.htm`) | **`ADOPT`** | Giữ trọn 4 kiểu SW (`Closed`, `Open`, `Tear Drop`, `Rolled`), `Mat Inside / Bend Out`, `Miter Gap` | `INS-SW-10 / F04` | `GB-SM-07` |
| 7 | **Jog** | `R75` (`c_Jogs.htm`) | **`ADOPT`** | Giữ trọn SW (`Fixed Face`, `Outside/Inside/Overall`, `Fix Projected Length`, 4 `Jog Positions`) | `INS-SW-10 / F05` | `GB-SM-08` |
| 8 | **Sketched Bend** | `R76` (`HIDD_SHEET_METAL_DVE_3D_BEND.htm`), `R71` | **`ADOPT`** | Giữ trọn SW (`Fixed Face`, 4 `Bend Positions`, đa đoạn đường chấn trên Sketch) | `INS-SW-10 / F06` | `GB-SM-08` |
| 9 | **Cross-Break** | `R98` (`HIDD_SHEET_METAL_CROSS_BREAK.htm`) | **`DEFER`** *(Phase 2)* | Chuyên biệt HVAC ống gió panel mỏng; trình Quyết định `Q4` | `INS-SW-12 / F06-DEFER-PHASE2` | *(Phase 2)* |
| 10 | **Closed Corner** | `R77` (`c_closed_corners.htm`) | **`UPGRADE`** | `UP-03` (Solid Edge: giải đóng góc `Butt/Overlap/Underlap` ổn định cả góc nghiêng `30°..150°`) | `INS-SW-11 / F01` | `GB-SM-09` |
| 11 | **Welded Corner** | `R78` (`HIDD_SHEET_METAL_WELD_BEAD.htm`) | **`ADOPT`** | Giữ mối hàn góc 3D (tự loại khỏi Flat DXF 2D, tham gia TIG Clearance) | `INS-SW-11 / F02` | `GB-SM-09` |
| 12 | **Break-Corner / Corner-Trim** | `R79` (`HIDD_SHEET_METAL_BREAK_CORNER.htm`) | **`ADOPT`** | Giữ trọn `Chamfer / Fillet` 3D (vách luôn Normal 90°) + `Corner-Trim` khi phẳng | `INS-SW-11 / F03` | `GB-SM-09` |
| 13 | **Corner Trim** *(Flattened)* | `R79` (`HIDD_SHEET_METAL_BREAK_CORNER.htm`) | **`ADOPT`** | Hợp nhất trong `Break-Corner / Corner-Trim` (`Circular / Square / Bend Waist`) | `INS-SW-11 / F03` | `GB-SM-09` |
| 14 | **Bend-Notch** *(SW 2025/2026)* | `R82` (`r_bend_notch_propertymanager.htm`) | **`ADOPT`** | Đủ 3 kiểu khía (`Triangular / Circular / Rectangular`) + `Collect All Bends`, chỉ hiển thị khi phẳng | `INS-SW-11 / F06` | `GB-SM-10` |
| 15 | **Forming Tool** | `R95` (`HIDD_DVE_FORM_FEATURE.htm`) | **`DEFER`** *(Phase 2)* | Cần hệ thư viện `.SLDFTP` chày/cối dập cục bộ non-developable; trình Quyết định `Q4` | `INS-SW-12 / F06-DEFER-PHASE2` | `GB-SM-12` *(exclude faces)* |
| 16 | **Unfold** | `R87` (`t_Flattening_Sheet_Metal_Bends.htm`) | **`ADOPT`** | Trải chọn lọc từng bend (`Collect All Bends`) trong cây lịch sử để cắt/khắc xuyên đường chấn | `INS-SW-11 / F10` | `GB-SM-10` |
| 17 | **Fold** | `R87` (`t_Flattening_Sheet_Metal_Bends.htm`) | **`ADOPT`** | Gập trả lại chính xác các bend đã `Unfold` giữ nguyên lỗ cắt/nét khắc | `INS-SW-11 / F10` | `GB-SM-10` |
| 18 | **Flatten** | `R88` (`r_flat_pattern_propertymanager.htm`) | **`UPGRADE`** | `UP-01` (Onshape **Simultaneous Tri-View** 3D ↔ 2D ↔ Bend Table sống; vẫn giữ nút Flatten cổ điển) | `INS-SW-12 / F01` | `GB-SM-01,14,NEG-01` |
| 19 | **No Bends** | `R92` (`c_No_Bends.htm`) | **`ADOPT`** | Lùi tạm trước các bend để sửa gốc rồi khôi phục nhanh | `INS-SW-11 / F10` | `GB-SM-10` |
| 20 | **Rip** | `R85` (`r_rip_pm.htm`) | **`ADOPT`** | Xẻ cạnh/góc độc lập 1 phía hoặc 2 phía với `Gap` trước `Insert Bends` / `Convert` | `INS-SW-11 / F09` | `GB-SM-12` |
| 21 | **Insert Bends** | `R86` (`c_Insert_Bends.htm`) | **`ADOPT`** | Chuyển thân vỏ mỏng có sẵn góc bo thành Sheet-Metal Body (gộp gọn trong cụm Convert/Rip) | `INS-SW-11 / F09` | `GB-SM-12` |
| 22 | **Swept Flange** | `R94` (`HIDD_SHEET_METAL_DVE_SWEPT_FLANGE.htm`) | **`DEFER`** *(Phase 2)* | Quét biên dạng trên cung trụ/nón 3D phức tạp; trình Quyết định `Q4` | `INS-SW-12 / F06-DEFER-PHASE2` | *(Phase 2)* |
| 23 | **Sheet Metal Gusset** | `R97` (`r_sheet_metal_gusset_pm.htm`) | **`DEFER`** *(Phase 2)* | Gân dập lồi qua góc chấn (khác `Corner Gusset` hàn đã có ở Tube Frame); trình Quyết định `Q4` | `INS-SW-12 / F06-DEFER-PHASE2` | *(Phase 2)* |
| 24 | **Corner Relief** | `R80` (`HIDD_SHEET_METAL_CORNER_RELIEF.htm`) | **`UPGRADE`** | `UP-03` (Bổ sung Solid Edge **`Bend Bulge Relief`** cùng 5 kiểu 2-Bend/3-Bend SW) | `INS-SW-11 / F04` | `GB-SM-09,NEG-04` |
| 25 | **Tab and Slot** | `R83` (`r_tab_slot_propertymanager.htm`) | **`UPGRADE`** | `UP-06` (Hợp nhất Sheet↔Sheet chuẩn SW + **`Tube-to-Sheet` Round/SHS/RHS** sẵn có từ Stage B-4) | `INS-SW-11 / F08` | `GB-SM-11,15` |
| 26 | **Normal Cut** | `R81` (`r_normal_cut_propertymanager.htm`) | **`ADOPT`** | Đảm bảo vách lỗ cắt luôn vuông góc 90° mặt tấm qua vùng uốn + `Optimize Geometry` | `INS-SW-11 / F05` | `GB-SM-10,NEG-03` |
| 27 | **Stamp** *(SW 2024/2025)* | `R96` (`r_stamp_propertymanager_oh.htm`) | **`DEFER`** *(Phase 2)* | Dập nổi biến dạng cục bộ không khai triển phẳng tuyến tính; trình Quyết định `Q4` | `INS-SW-12 / F06-DEFER-PHASE2` | *(Phase 2)* |

### 2.2. Toàn bộ 5 Công Cụ Đi Kèm CommandManager / Tree / Export SOLIDWORKS (`R65..R99`)

| # | Công cụ đi kèm SOLIDWORKS | Nguồn chính thức | Nhãn Disposition | Nguồn nâng cấp / Lý do | Ánh xạ `INS-SW` | Golden Benchmarks |
|---:|---|---|---|---|---|---|
| 28 | **Sheet-Metal Root Parameters & Gauge / Bend Tables** | `R65,R67,R68,R69,R70` | **`UPGRADE`** | `UP-02` (**Unified Shop Sheet-Metal Rules**: 1 preset khóa `T/R/K/V-Die/Relief`, vẫn đọc Gauge CSV) | `INS-SW-09 / F02` | `GB-SM-01,02,NEG-05` |
| 29 | **Flat-Pattern Feature & Export DXF/DWG** | `R88,R89,R90` | **`UPGRADE`** | `UP-06` (**DXF 5-Layer `CUT_OUTER/CUT_INNER/BEND_UP/BEND_DOWN/ETCH`** + `Bend_Tables.csv` trong Shop Pack) | `INS-SW-12 / F04` | `GB-SM-15,NEG-01` |
| 30 | **Extruded Cut (`Link to Thickness`) & `Hole Wizard`** | `R81` + `INS-SW-03/07` | **`ADOPT`** | Kế thừa nhân `CutExtrude`/`HoleWizard` hiện có + nối luật `Hole-to-Bend` Press-Brake DFM | `INS-SW-11 / F05` | `GB-SM-10,NEG-03` |
| 31 | **Reordering Bends & Cut-List Bounding Box** | `R91` (`HIDD_BEND_REORDER.htm`) | **`UPGRADE`** | `UP-01, UP-05` (Đổi thứ tự chấn trực tiếp trong **Interactive Bend Table** + mô phỏng `0%..100%`) | `INS-SW-12 / F01, F03` | `GB-SM-14,NEG-07` |
| 32 | **Vent** *(Fastening Features trên tab SM)* | `R99` (`HIDD_DVE_VENT.htm`) | **`DEFER`** *(Phase 2)* | Lưới tản nhiệt đa vành chuyên tủ điện (có thể vẽ bằng Sketch Pattern + Cut ở Phase 1); trình `Q4` | `INS-SW-12 / F06-DEFER-PHASE2` | *(Phase 2)* |

### 2.3. Tóm tắt Truy Xuất 6 Nâng Cấp Vượt Chuẩn SOLIDWORKS (`UP-01..UP-06`)

| Upgrade ID | Nguồn đối sánh | Tính năng cụ thể trong `TubeCAD` | Ánh xạ `INS-SW` | Golden Benchmarks |
|---|---|---|---|---|
| **`UP-01`** | Onshape Simultaneous Sheet Metal | **Simultaneous Tri-View** (`3D Folded ↔ 2D Live Flat Pattern ↔ Interactive Bend Table` đồng bộ 2 chiều, sửa inline `R/K/Seq/Bend↔Rip`, bắt tự giao tức thì `< 40 ms`) | `INS-SW-12 / F01` | `GB-SM-01, 14, NEG-01` |
| **`UP-02`** | Autodesk Fusion 360 / Inventor | **Unified Shop Sheet-Metal Rules** (`1` preset khóa đồng bộ `Material / T / R / V-Die / K-Factor / Relief / Corner Gap`, có sẵn bộ xưởng VN `SS400 / Inox 304 / Al 5052`) | `INS-SW-09 / F02` | `GB-SM-01, 02, NEG-05` |
| **`UP-03`** | Siemens Solid Edge | **Native Laser `Etch`** (`ETCH` layer DXF) + **Multi-Angle `Close Corner` (`30°..150°`)** + **`Bend Bulge Relief`** + **Direct `Instant3D` trên cánh chấn** (Length & Angle) | `INS-SW-10 / F02`, `INS-SW-11 / F01, F04, F07` | `GB-SM-04, 09, 10, 15` |
| **`UP-04`** | Ansys SpaceClaim | **Direct `Pull Edge → Flange` Mini-Bar** + Geometry-First **`BendGraphUnfolder` (`Recognize & Unfold STEP`)** mở phẳng file `.step` tôn chấn trung tính không có cây lịch sử | `INS-SW-10 / F02`, `INS-SW-11 / F09` | `GB-SM-04, 12, NEG-06` |
| **`UP-05`** | SendCutSend / Protocase / Radbend | **Live Press-Brake DFM (4 luật)** (`Flat Self-Intersection`, `Min Flange 4T+R / 0.7V`, `Hole-to-Bend 2.5T+R / Slot 4T+R`, `Relief T+R`) + **`Fold Sim 0%..100%` Advisory** & kiểm sơ bộ va chạm dao trên | `INS-SW-12 / F02, F03` | `GB-SM-14, NEG-01..04, NEG-07` |
| **`UP-06`** | Độc quyền `TubeCAD` | `Base Flange` trên `Fit Plane/Live Section` STL, `Edge Flange Up-to-STL`, `Tube-to-Sheet Tab & Slot` (`Round/SHS/RHS`), `STL/Wrench/TIG DFM`, **DXF 5-layer + `Bend_Tables.csv`** trong `Unified Shop Pack`, **`TubeScript v3` Desktop↔WASM & AI Co-Pilot `VerifierLoop`** | `INS-SW-09 / F03`, `INS-SW-10 / F01`, `INS-SW-11 / F08`, `INS-SW-12 / F04, F05` | `GB-SM-11, 13, 15, 16` |

> **Tổng kiểm kê Zero-Omission:** `32` lệnh SOLIDWORKS 2026 (`15 ADOPT` + `10 UPGRADE` + `7 DEFER Phase 2`) + `2` cấu phần khung giao diện (`ADAPT_INTENTIONAL` Ribbon & DualZone Tree) + `6` nâng cấp `UP-01..UP-06` tích hợp kín vào **`26` Function IDs** (`25` Phase 1 [`9 ADOPT` + `14 UPGRADE` + `2 ADAPT_INTENTIONAL`] + `1` nhóm `F06-DEFER-PHASE2` gồm `7` lệnh chờ chốt).

---

## 3. Phiếu Hành Vi 6 Mục (`6-Facet Function Behavior Sheets`) & Hợp Đồng Kỹ Thuật

Mọi chi tiết từng trường `behavior_contract` được lưu chuẩn hóa máy-đọc (`JSON`) trong `drafts/ins-sw-09..12/review.json` & `drafts/sheet-metal-09-12.json` (tương thích 100% `approval_tool.py` và `extract_inspire_spec.py`) **VÀ** trình bày nguyên văn 1:1 bằng Markdown cho đủ **25/25 Function IDs Phase 1** (cùng nhóm `DEFER Phase 2`) ở **Mục 3.3** bên dưới. Trước hết là hợp đồng toán học & kiến trúc xuyên suốt 6 trục:

### 3.1. Công thức Toán học Cốt lõi (`OCCT 7.9.0` — Sai số `<= 0.01 mm`)
- **Neutral Axis Offset:** $t = K \cdot T$ với $K \in (0, 1)$ (air-bend mặc định: `SS400 = 0.42`, `Inox 304 = 0.44`, `Al 5052 = 0.38`).
- **Bend Allowance (`R67/R68`):**
  $$\text{BA} = \pi \cdot (R + K \cdot T) \cdot \frac{A}{180^\circ}$$
  *(trong đó $R$ là bán kính cong trong, $A$ là góc uốn thực tế tính từ trạng thái phẳng $0^\circ \to 180^\circ$).*
- **Outside Setback & Bend Deduction (`R67`):**
  $$\text{OSSB} = \tan\!\left(\frac{A}{2}\right) \cdot (R + T), \qquad \text{BD} = 2 \cdot \text{OSSB} - \text{BA}$$
  $$L_{\text{flat}}(\text{Outer Virtual Sharp}) = L_1 + L_2 - \text{BD} = (L_1 - \text{OSSB}) + (L_2 - \text{OSSB}) + \text{BA}$$
- **Chuyển đổi Vị trí Cánh (`R71` — 5 `Flange Positions`):**
  - `Material Inside`: giữ nguyên kích thước phủ bì của tấm gốc; chiều dài phẳng đoạn gốc trừ đúng $\text{OSSB}$.
  - `Material Outside`: mặt trong cánh trùng mặt mép ngoài tấm gốc (phủ bì tăng $+T$).
  - `Bend Outside`: toàn bộ cung uốn nằm ngoài tấm gốc (phủ bì tăng $+R+T$).
  - `Bend from Virtual Sharp` & `Tangent to Bend` ($A > 90^\circ$): giải nghiệm hình học theo giao điểm tiếp tuyến thực tế của hai mặt ngoài.
- **Bậc Chấn Kép `Jog` (S-Bend 2 Góc Ngược Chiều — `R75`):**
  - Theo icon chuẩn SOLIDWORKS 2026 `R75`: **`Outside Offset`** đo từ mặt trên cánh cố định tới mặt trên cánh bậc ($H_{\text{step}} = H_{\text{overall}} - T$), **`Inside Offset`** $= H_{\text{overall}} - 2T$, **`Overall Dimension`** $= H_{\text{overall}}$.
  - Điều kiện hình học tối thiểu không tự giao 2 cung trụ ngược chiều: $H_{\text{overall}} \ge T + (2R + T)(1 - \cos A)$ (tại $A = 90^\circ$: $H_{\text{overall}} \ge 2(R+T)$, $H_{\text{inside}} \ge 2R$).
  - Khi `Fix Projected Length = ON` tại $A = 90^\circ$, 2 nhánh ngang lệch nhau đúng $T$ (không như U-bend), nên:
    $$L_{\text{flat}} = L_{\text{proj}} + H_{\text{overall}} - 4R - 3T + 2\cdot\text{BA} = L_{\text{proj}} + H_{\text{outside\_offset}} + 2T - 2\cdot\text{BD}$$
- **Gập Mép `Open Hem` (`R74`):** Theo icon chuẩn `R74`, `Length` $L$ đo từ đỉnh cung ngoài ($R_{\text{out}} = G/2 + T$) tới đầu mút tự do của gờ gập, nên $L_{\text{hem\_straight}} = L - R_{\text{out}}$, $\text{BA}_{\text{hem}} = \pi(G/2 + K\cdot T)$, $L_{\text{flat}}(\text{Mat Inside}) = (L_{\text{base}} - R_{\text{out}}) + \text{BA}_{\text{hem}} + (L - R_{\text{out}})$.
- **4 Luật Press-Brake DFM (`UP-05`):**
  1. `ERR_FLAT_SELF_INTERSECTION`: Quét giao cắt 2D (Sweep-Line / OCCT 2D Boolean) trên toàn bộ đa giác trải phẳng; phát hiện mọi chồng lấn diện tích $> 0.01\ \text{mm}^2$.
  2. `WARN_MIN_FLANGE_VDIE`: $L_{\text{flange}} < \max(4T + R,\ 0.7 \cdot V_{\text{die}})$ (cảnh báo tụt mép vào lòng cối chữ V).
  3. `WARN_HOLE_TO_BEND` / `WARN_SLOT_TO_BEND`: khoảng cách nhỏ nhất từ mép lỗ tròn tới đường tiếp tuyến vùng chấn $d < 2.5T + R$; với rãnh dài (slot) song song đường chấn $d < 4.0T + R$.
  4. `WARN_MISSING_RELIEF`: độ sâu cắt thoát ứng suất tại cánh thu hẹp hoặc giao điểm đường chấn $< T + R$.

### 3.2. Tuân thủ Kiến trúc 4 Tầng & Ràng buộc Dự án (`tubecad-architecture-guard`)
- **Tầng 1–2 thuần C++17 / OCCT 7.9.0 / Eigen3 (`0%` VTK, `0%` QtWidgets/QtGui):** Đề xuất tạo thư viện riêng **`libs/TubeCAD.SheetMetalCore/`** (tương tự `libs/TubeCAD.TubeCore/`) chứa: `ShopRuleCatalog`, `BendMath`, `BendTreeGraph`, `SheetFlangeBuilder`, `SheetCornerReliefOps`, `BendGraphUnfolder` (STEP), `PressBrakeDfmEngine`, `FoldSimulationEngine`, `SheetMetalDxfExporter` (5-layer + `Bend_Tables.csv`).
- **Hợp nhất đa nền tảng Desktop + WASM + AI Co-Pilot:** Vì `TubeCAD.SheetMetalCore` 100% thuần C++/OCCT/Eigen không phụ thuộc Qt/VTK, nó biên dịch trực tiếp vào **cả `TubeCAD.exe` (MSVC x64) lẫn `tubecad_kernel.wasm` (Emscripten)** và mở ra đúng 1 bộ hàm **`TubeScript v3`** (`Python ↔ TypeScript` lockstep 1:1) + **`VerifierLoop`** Press-Brake DFM!
- **Bảo vệ bất biến kiến trúc:**
  - `src/app/MainWindow.cpp` giữ cứng **`== 380` dòng** (`0` dòng tăng thêm; toàn bộ wiring Sheet Metal nằm trong `SheetMetalController.{h,cpp}` & `ModernRibbonSpecs.cpp`).
  - Mọi file `.cpp` mới `<= 550` dòng (`<= 500` mục tiêu), `.h` mới `<= 220` dòng; `0` vi phạm `ArchitectureGuardrailsTest`, `0` tăng `guardrails_baseline.json`.
  - `.tcproj` nâng schema lên `v3` tương thích ngược 100% với `.tcproj` `v2` & `.tubeproj` cũ.

### 3.3. Phiếu Hành Vi 6 Mục Đầy Đủ Cho Toàn Bộ 25/25 Function IDs Phase 1 (`INS-SW-09/F01 .. INS-SW-12/F05`)

> **Đồng bộ 1:1 với hồ sơ máy-đọc (`drafts/sheet-metal-09-12.json` & `drafts/ins-sw-09..12/review.json`):** Vì trang xem duyệt `review.html` của skill `inspire` chỉ hiển thị 4 trường v2 (`disposition`, `upgrade_source`, `behavior_contract`, `benchmark_ids`) dưới dạng JSON thô từng mục khi bấm chọn, toàn bộ **Phiếu Hành Vi 6 Mục** cho đủ **25/25 Function IDs `ADOPT` / `UPGRADE` / `ADAPT_INTENTIONAL`** (kèm ghi chú tường minh cho nhóm `INS-SW-12 / F06-DEFER-PHASE2`) được trích xuất nguyên văn 1:1 dạng văn bản có cấu trúc tại đây để user duyệt trực tiếp bằng Markdown trước khi freeze `B01`.

#### 3.3.1. Gói `INS-SW-09` — Sheet Metal Ribbon, Shop Rules (UP-02) & Base Flange + STL (UP-06) (`4` Function IDs Phase 1)

##### `INS-SW-09 / F01` — Sheet Metal CommandManager Domain Tab #3 (3-Tier Vector Ribbon)
- **Disposition:** `ADAPT_INTENTIONAL` | **Upgrade Source:** TubeCAD Desktop UI v2.0 CommandManagerBarV2 (SPEC_DESKTOP_UI_V2)
- **Nguồn chính thức:** R60 PDF1 (R64 r_sheet_metal_toolbar.htm) + SPEC_DESKTOP_UI_V2 | **Golden Benchmarks:** `GB-SM-UI-01`
- **Quy tắc hành vi (`rule`):** Thêm Domain Tab "Sheet Metal" sát đáy Ribbon giữa "Sketch" và "Tube & Weldments", phân tầng 3 cấp bằng 21 vector SVG riêng biệt (0 trùng lặp, 0 emoji, 0 cắt chữ ở 1366x768 trên cả Photo Booth & Dark Sky): BASE & RULES | FLANGES & BENDS | CORNERS & CUTS | FLAT, DFM & EXPORT; mọi lệnh đều tìm thấy qua Command Finder [S].
- **Trigger:** Click Tab "Sheet Metal" hoặc tìm lệnh qua Command Finder [S]. · **Preconditions:** Tài liệu Part đang mở. · **Data Effect:** Chuyển dải Ribbon sang cụm công cụ Sheet Metal và phát tín hiệu QAbstractButton::toggled chuẩn UIA. · **Cancel / Failure:** Esc trả về trạng thái rảnh; giữ nguyên Tab hiện hành.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Chuyển Tab không làm mất đối tượng đang chọn trong Feature History / 3D Viewport / Instant Measure; bật sáng trạng thái active pill khi lệnh modal đang mở.
2. **Parameters & Defaults (`parameters_defaults`):** 6 Domain Tabs (Features | Sketch | Sheet Metal | Tube & Weldments | 3D Scan | Evaluate & Export); 4 nhóm lệnh: BASE & RULES, FLANGES & BENDS, CORNERS & CUTS, FLAT/DFM/EXPORT.
3. **On-Canvas Affordances (`affordances`):** 100% Vector SVG sắc nét (FusionSvgRenderer), hover pill, active blue border #0696D7/#38BDF8, tooltip mô tả đầy đủ phím tắt và nhóm lệnh.
4. **Domain Math / Kernel / DFM (`math_protocol`):** N/A (UI Shell Layer 4; tuân thủ MainWindow.cpp <= 380 dòng qua ModernRibbonSpecs.cpp).
5. **Lifecycle & Persistence (`lifecycle`):** Đồng bộ trạng thái enable/disable theo ngữ cảnh (vd lệnh Edge Flange/Flatten sáng khi có >= 1 Sheet-Metal Body; Bend Notch sáng khi đang xem Flat/Tri-View).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Không tràn ngang ở 1366x768; hỗ trợ bộ gõ tiếng Việt IME và phím tắt [S] Command Finder.

##### `INS-SW-09 / F02` — Unified Shop Sheet-Metal Rules (UP-02) & Root Sheet-Metal Bend Parameters
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-02 (Autodesk Fusion 360 / Inventor Sheet Metal Rules)
- **Nguồn chính thức:** R60 PDF2,5,7,8,10 (R65/R67/R68/R69/R70) + Benchmark UP-02 | **Golden Benchmarks:** `GB-SM-01`, `GB-SM-02`, `GB-SM-NEG-05`
- **Quy tắc hành vi (`rule`):** Hợp nhất Material, Thickness T, Inside Bend Radius R, V-Die, Bend Allowance (K-Factor / BA / BD / Bend Calculation Table), Auto-Relief (Rectangular / Obround / Tear, Ratio) và Default Corner Gap vào 1 preset "Shop Sheet-Metal Rule" (sẵn bộ xưởng VN: SS400 / Inox 304 / Al 5052 x 1.0..6.0 mm x V8..V50). Đổi 1 Rule tự động cập nhật đồng bộ toàn bộ chi tiết trừ các đường chấn có Local Override; vẫn cho nhập/xuất SW Gauge Table CSV.
- **Trigger:** Click "Shop Rules" trên Ribbon, Double-Click node "Sheet-Metal" trên Feature Tree, hoặc chọn Rule ngay trong thẻ Base Flange. · **Preconditions:** Luôn khả dụng; áp dụng cho Sheet-Metal Body hiện hành hoặc làm mặc định cho body mới. · **Data Effect:** Cập nhật SheetMetalRuleSpec trên PartDocument, tính lại toàn bộ Bend Tree 3D + Flat Pattern 2D + ngưỡng V-Die DFM trong 1 bước QUndoCommand. · **Cancel / Failure:** Esc / Cancel khôi phục nguyên Rule cũ không làm bẩn cây lịch sử; từ chối T <= 0, R <= 0, K ngoài (0, 1).
1. **Pre/Post-Selection & Sync (`selection_sync`):** Đổi Rule trong Card lập tức cập nhật huy hiệu cạnh node "Sheet-Metal" ở Feature History, bảng Bend Table và chỉ số BA/BD trên EngineeringStatusBarV2.
2. **Parameters & Defaults (`parameters_defaults`):** Default: SS400-2.0-V16 (T=2.0 mm, R=2.0 mm, V-Die=V16, K=0.42, Auto-Relief=Obround 0.5*T, Corner Gap=0.50 mm). Modes allowance: K-Factor | Bend Allowance | Bend Deduction | Bend Table CSV.
3. **On-Canvas Affordances (`affordances`):** Segmented material switcher (SS400 | Inox 304 | Al 5052 | Custom), live equation verification panel (BA, OSSB, BD, L_flat), checkbox "Sync All Bends (Keep Local Overrides)".
4. **Domain Math / Kernel / DFM (`math_protocol`):** BA = pi*(R + K*T)*(A/180); OSSB = tan(A/2)*(R + T); BD = 2*OSSB - BA; L_flat(OVS) = L1 + L2 - BD; sai số chiều dài triển khai <= 0.01 mm; hỗ trợ bảng góc ISO/DIN Bend Calculation.
5. **Lifecycle & Persistence (`lifecycle`):** Edit in-place trên node Sheet-Metal, QUndoCommand nguyên tử, lưu/nạp JSON .tcproj schema v3 (tương thích ngược v2), đồng bộ TubeScript sheet_rule(...) trên Desktop & WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Từ chối K <= 0 hoặc K >= 1, T <= 0.1 mm hoặc R < 0.05 mm; cảnh báo ngay nếu R < 0.8*T trên Inox/Nhôm cứng hoặc V-Die < 6*T.

##### `INS-SW-09 / F03` — Base Flange / Tab + Open-Sketch Contour Flange + STL Fit Plane Start (UP-06)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-02 (Shop Rules) + UP-03 (Solid Edge Contour Flange) + UP-06 (TubeCAD STL Fit Plane / Live Section)
- **Nguồn chính thức:** R60 PDF3-4 (R66 r_base_flange_propertymanager.htm) + Benchmark UP-02, UP-06 | **Golden Benchmarks:** `GB-SM-01`, `GB-SM-03`, `GB-SM-13`, `GB-SM-NEG-01`
- **Quy tắc hành vi (`rule`):** Sketch kín trên Base Plane / FitPlane STL / Live Section -> đùn tấm phẳng độ dày T theo Shop Rule (nếu đồng phẳng & chạm Sheet-Metal Body sẵn có -> tự hành xử như "Tab" nối gộp Merge Result). Sketch hở đa đoạn (chữ L/U/Z) -> tự nhận diện Contour Flange đa đoạn chấn, tự bo góc bằng Inside Radius R tại mọi đỉnh nối, hỗ trợ Direction 1 & 2 (Blind / Mid-Plane / Up to Vertex / Up to Surface / Up to STL).
- **Trigger:** Click "Base Flange / Tab" trên Ribbon (hỗ trợ cả Pre-select Sketch/FitPlane lẫn Tool-First tự mở Sketch). · **Preconditions:** Có Sketch 2D hợp lệ (kín hoặc hở liên tục không tự cắt) hoặc chọn Plane/FitPlane STL để vẽ ngay. · **Data Effect:** Tạo node Root "Sheet-Metal" (nếu chưa có) + BaseFlangeFeature (gồm Bend Tree các cung trụ tự sinh nếu là Sketch hở) vào BodyRegistry. · **Cancel / Failure:** Esc / Cancel hủy sạch Ghost Preview 3D, không tạo node Sheet-Metal mồ côi.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Pre-select Sketch hoặc FitPlane1 từ Tree/3D điền ngay Selection Chip; hỗ trợ Tool-First (chưa có Sketch -> nhắc chọn mặt/FitPlane STL -> tự vào Sketch 2D -> Exit Sketch nhảy thẳng vào Base Flange).
2. **Parameters & Defaults (`parameters_defaults`):** Shop Rule (default active preset), From (Sketch Plane / Offset / Surface), Direction 1/2 (Blind / Mid-Plane / Up to Vertex / Up to Surface / Up to STL, default Mid-Plane 80mm cho open contour), Thickness T (kế thừa Rule), Reverse Direction, Symmetric, Override K/Auto-Relief (collapsed).
3. **On-Canvas Affordances (`affordances`):** Live 3D B-Rep preview (thân xanh cyan, vùng trụ uốn tô vàng hổ phách), mũi tên kéo chiều sâu D1, nút nổi "⇄ Flip Thickness" trên canvas, 1 banner tổng hợp số bend & Min Flange DFM.
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0: Closed wire -> Planar plate + BRepPrimAPI_MakePrism(T); Open polyline -> Offset 2D chính xác giữ tiếp tuyến G1 tại cung tròn R_in / R_out = R_in + T, sinh BendNode với góc A chính xác <= 0.001 deg & thể tích dương BRepCheck valid.
5. **Lifecycle & Persistence (`lifecycle`):** Double-Click / RMB Edit Feature in-place (chuyển giữa Open/Closed Sketch an toàn), Rollback, Suppress, Undo/Redo, .tcproj roundtrip, TubeScript base_flange(...) trên Desktop & WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Từ chối sketch hở tự giao hoặc đoạn ngắn hơn R+T gây mất cạnh bo; báo ERR_SKETCH_SELF_INTERSECT không phá hỏng document.

##### `INS-SW-09 / F04` — Sheet-Metal Feature History Tree, Bend Tree & Entities DFM Pill
- **Disposition:** `ADAPT_INTENTIONAL` | **Upgrade Source:** TubeCAD DualZoneSidebarPanel (SPEC_DESKTOP_UI_V2)
- **Nguồn chính thức:** R60 PDF2 (R65 HIDD_SHEET_METAL_FEATURE.htm) + SPEC_DESKTOP_UI_V2 | **Golden Benchmarks:** `GB-SM-UI-01`
- **Quy tắc hành vi (`rule`):** Hiển thị cây Feature History chuẩn SOLIDWORKS trên DualZoneSidebarPanel: node gốc "Sheet-Metal" gắn huy hiệu Rule, feature lồng Sketch con, node "Flat-Pattern1" ở đáy cây trên Rollback Bar hổ phách; ngăn dưới "ENTITIES & BOM" hiển thị Sheet-Metal Bodies (kèm kích thước phôi Blank LxW & số đường chấn) cùng nút "DFM: Brake OK / Alert".
- **Trigger:** Tự động cập nhật khi có Sheet-Metal Body; click/RMB trên từng node để Edit / Suppress / Rollback / Export DXF. · **Preconditions:** Có >= 1 Sheet-Metal Body trong PartDocument. · **Data Effect:** Đồng bộ 3 chiều Feature Tree <-> 3D Viewport <-> Tri-View 2D & Bend Table. · **Cancel / Failure:** Filter box (:sheet, :bend, :dfm) lọc tức thì không làm mất dữ liệu.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Click bất kỳ node Sheet-Metal Feature hoặc Body nào sẽ đồng bộ highlight 3D face/bend, Tri-View 2D bend line, Selection Breadcrumb và Instant Measure.
2. **Parameters & Defaults (`parameters_defaults`):** Mặc định thu gọn "Origin & Base Planes (4)", mở sẵn "Sheet-Metal" và ngăn "Sheet-Metal Bodies (N)"; Rollback Bar ở cuối cây.
3. **On-Canvas Affordances (`affordances`):** Huy hiệu màu (SS400 2mm xanh ngọc, ETCH tím magenta, DFM đỏ), thanh kéo Rollback Bar hổ phách, pill "DFM: Brake OK / N Alert" 1 dòng không gãy.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Tính lại Bounding Box phôi phẳng (Blank L x W x T) và tổng số bend O(N_bends) sau mỗi recompute.
5. **Lifecycle & Persistence (`lifecycle`):** Hỗ trợ đầy đủ RMB Edit Feature, Edit Sketch, Suppress/Unsuppress, Rollback to Here, Export Flat DXF 1:1 trực tiếp từ Body hoặc Flat-Pattern1.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Đa thân Sheet-Metal (Multi-body Sheet Metal) hiển thị mỗi body với Rule/Blank/Bend Count độc lập không đè nhau.

#### 3.3.2. Gói `INS-SW-10` — Flanges, Bends & Direct Pull / Instant3D (UP-03, UP-04, UP-06) (`6` Function IDs Phase 1)

##### `INS-SW-10 / F01` — Edge Flange (Multi-Edge Auto-Miter, 3 Length Datums, 5 Positions, Up-to-STL UP-06)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-06 (TubeCAD Up-to-STL + Weld Gap) + UP-03 (Instant3D)
- **Nguồn chính thức:** R61 PDF1-2 (R72 HIDD_FEAT_SM_EDGE_FLANGE.htm) + R60 PDF12 (R71 c_Bend_Positions.htm) + UP-06 | **Golden Benchmarks:** `GB-SM-04`, `GB-SM-05`, `GB-SM-13`, `GB-SM-NEG-02`
- **Quy tắc hành vi (`rule`):** Chọn 1 hoặc nhiều cạnh thẳng mép tấm tôn để bẻ cánh chấn; tự động cắt vát góc Auto-Miter với khe hở Gap Distance (mặc định 0.50 mm) khi chọn các cạnh liền kề. Hỗ trợ đủ 3 chuẩn đo chiều dài (Outer Virtual Sharp / Inner Virtual Sharp / Tangent Bend), 5 vị trí chấn (Material Inside / Material Outside / Bend Outside / Bend from Virtual Sharp / Tangent to Bend), chế độ End Condition (Blind / Up to Vertex / Up to Edge & Merge / Up to STL + Weld Gap), Offset, Trim Side Bends, Edit Flange Profile và override R/K/Auto-Relief.
- **Trigger:** Click "Edge Flange" trên Ribbon hoặc nút "↗ Pull Flange" trên On-Canvas Mini-Bar. · **Preconditions:** Có >= 1 Sheet-Metal Body; chọn >= 1 cạnh phẳng hợp lệ trên mặt trên/dưới tấm tôn. · **Data Effect:** Thêm EdgeFlangeFeature vào Feature History + cập nhật Bend Tree (1 BendNode/cạnh) + tự tính góc vát Auto-Miter. · **Cancel / Failure:** Esc / Cancel hủy Ghost Preview; nếu chiều dài < L_min V-Die hoặc giao cắt cánh kế -> báo DFM đỏ/vàng tức thì.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Pre/Post-select nhiều cạnh liên tiếp dạng Selection Chips (xóa lẻ từng cạnh bằng ×); đồng bộ highlight cạnh xanh dương, mạch Auto-Miter màu hổ phách và dòng Bend Table.
2. **Parameters & Defaults (`parameters_defaults`):** Angle=90.0° (1..179°), EndCondition=Blind (default 45.0mm) | Up to Vertex | Up to Edge & Merge | Up to STL (Weld Gap 1.0mm), LengthDatum=Outer Virtual Sharp | Inner Virtual Sharp | Tangent Bend, FlangePosition=Material Inside (default) | Material Outside | Bend Outside | Bend from Virtual Sharp | Tangent to Bend, AutoMiterGap=0.50mm, TrimSideBends=ON, EditFlangeProfile, CustomR/K/Relief (collapsed).
3. **On-Canvas Affordances (`affordances`):** Live 3D translucent flange preview, đường đứt nét cam Auto-Miter Gap, mũi tên đổi chiều ⇄ Flip, tay kéo Instant3D chiều dài & cung kéo góc, kiểm soát biên dạng cắt xéo theo lưới STL khi chọn Up-to-STL.
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0: Tính đúng dịch chuyển chân cánh theo từng Flange Position (Mat Inside không đổi kích thước phủ bì, Mat Outside cộng +T, Bend Outside cộng +R+T), tính chiều dài tiếp tuyến theo Outer/Inner Virtual Sharp chính xác <= 0.01 mm; Up-to-STL dùng BVH ray grid + detrended plane/contour trim giữ cạnh trên thẳng hoặc bám biên lưới cách đúng Weld Gap.
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature in-place + Edit Flange Profile sketch (hỗ trợ thu hẹp/vát cánh), Rollback, Undo/Redo, .tcproj roundtrip, TubeScript edge_flange(...) trên Desktop & WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Tự sinh Auto-Relief (Obround/Rect/Tear) khi Edit Flange Profile thu hẹp cánh vào trong thân tấm; cảnh báo ngay nếu Angle <= 0° hoặc >= 180°, hoặc flange đâm xuyên chính tấm gốc.

##### `INS-SW-10 / F02` — Direct "Pull Edge -> Flange" Mini-Bar (UP-04) & Instant3D Flange Drag Handles (UP-03)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-04 (Ansys SpaceClaim Pull Edge -> Flange) + UP-03 (Siemens Solid Edge Synchronous / TubeCAD Instant3D)
- **Nguồn chính thức:** Benchmark UP-03, UP-04 + INS-SW-05 Instant3DRulerOverlay | **Golden Benchmarks:** `GB-SM-04`
- **Quy tắc hành vi (`rule`):** Khi chọn cạnh mép tấm tôn ở trạng thái rảnh, bật On-Canvas Mini-Bar ngay cạnh con trỏ [↗ Pull Flange | ↻ Add Hem | ✂ Break Corner | ⇄ Flip] cho phép kéo thẳng chuột tạo cánh chấn trong 1 động tác không phải mở menu dài; trên mọi cánh chấn đã tạo, bật tay nắm Instant3D kéo trực tiếp chiều dài cánh (snap 5.0mm / Shift 0.5mm) và cung tròn xoay góc chấn (snap 5° / Shift 1°) kèm ô gõ số trực tiếp tại chỗ.
- **Trigger:** Click cạnh mép tấm tôn ở chế độ rảnh (Mini-Bar) hoặc click mặt cánh chấn khi Instant3D ON (Drag handles). · **Preconditions:** Có Sheet-Metal Body hợp lệ; đối tượng chọn là cạnh mép tấm hoặc mặt cánh thuộc BendNode. · **Data Effect:** Tạo EdgeFlange mới (Pull) hoặc sửa trực tiếp lengthMm / angleDeg của EdgeFlangeFeature đang có kèm 1 bước QUndoCommand khi nhả chuột. · **Cancel / Failure:** Esc giữa chừng khi kéo trả ngay về chiều dài/góc cũ; click ra ngoài ẩn Mini-Bar.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Kéo tay nắm Instant3D đồng bộ live số mm/độ về FloatingCommandCard, Bend Table, 2D Flat Pattern và Status Bar.
2. **Parameters & Defaults (`parameters_defaults`):** Length snap=5.0 mm (Shift=0.5 mm), Angle snap=5.0° (Shift=1.0°), hỗ trợ nhập biểu thức toán (vd "45+12.5").
3. **On-Canvas Affordances (`affordances`):** Thanh On-Canvas Mini-Bar tối nổi sát cạnh chọn, thước vạch vàng Instant3D, cung xoay góc màu xanh ngọc, tag số monospace kẹp biên không đè HUD/Card.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Tái chiếu tọa độ 3D->2D live theo vtkCamera::ModifiedEvent; khóa giới hạn góc [1°, 179°] và length > 0.
5. **Lifecycle & Persistence (`lifecycle`):** Ghi nhận thành EdgeFlangeFeature tham số chuẩn (không phá hỏng lịch sử) + Undo/Redo nguyên tử.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Kéo đảo chiều vượt qua 0 tự lật hướng bẻ cánh (Flip Direction) mượt mà; không kích hoạt khi đang mở Section View hoặc Measure.

##### `INS-SW-10 / F03` — Miter Flange (Biên dạng Sketch vuông góc quét quanh chuỗi cạnh có Auto-Miter)
- **Disposition:** `ADOPT` | **Upgrade Source:** None (SOLIDWORKS 2026 baseline)
- **Nguồn chính thức:** R61 PDF6-7 (R73 HIDD_SHEET_METAL_DVE_MITERED_FLANGE.htm) | **Golden Benchmarks:** `GB-SM-06`
- **Quy tắc hành vi (`rule`):** Từ 1 Sketch hở đa đoạn vẽ trên mặt phẳng vuông góc với cạnh mép tấm tôn, quét đồng thời biên dạng cánh chấn dọc theo 1 hoặc nhiều cạnh liên tiếp (Propagate tiếp tuyến/kề nhau), tự động cắt vát góc Auto-Miter với Gap Distance, hỗ trợ Start/End Offset, 3 vị trí chấn và Trim Side Bends.
- **Trigger:** Click "Miter Flange" trên Ribbon (Pre-select Sketch hở vuông góc cạnh hoặc Post-select cạnh rồi vẽ biên dạng). · **Preconditions:** Sketch hở gồm các đoạn Line/Arc liên tiếp nằm trong mặt phẳng vuông góc cạnh xuất phát của tấm tôn. · **Data Effect:** Tạo MiterFlangeFeature sinh nhiều BendNode nối tiếp dọc theo chuỗi cạnh và cắt góc vát tự động. · **Cancel / Failure:** Esc / Cancel hủy preview; báo lỗi rõ nếu chuỗi cạnh bị gián đoạn không nối đỉnh hoặc biên dạng tự giao ở góc hẹp.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Chọn chuỗi cạnh bằng Selection Chips + nút "Propagate" tự gom chuỗi cạnh tiếp tuyến/kề nhau.
2. **Parameters & Defaults (`parameters_defaults`):** FlangePosition=Material Inside (default) | Material Outside | Bend Outside, GapDistance=0.50mm, StartOffset=0mm, EndOffset=0mm, TrimSideBends=ON, UseDefaultRadius=ON.
3. **On-Canvas Affordances (`affordances`):** Live 3D preview toàn bộ chuỗi cánh chấn + vạch cam vị trí cắt góc Auto-Miter và mũi tên Start/End Offset.
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0: Quét từng đoạn biên dạng trên mỗi cạnh, cắt giao phẳng phân giác góc nhị diện giữa 2 cạnh kề trừ 0.5*Gap mỗi phía, tạo BendNode cho cả đường chấn gốc lẫn các đường chấn phụ trong profile; dung sai <= 0.01 mm.
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature & Edit Profile Sketch in-place, Rollback, Undo/Redo, .tcproj roundtrip, TubeScript miter_flange(...).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Xử lý đúng góc nối khác 90° (vd 45°/135°); chặn khi GapDistance lớn hơn bề rộng cánh.

##### `INS-SW-10 / F04` — Hem — Đủ 4 Kiểu Gập Mép (Closed / Open / Tear Drop / Rolled)
- **Disposition:** `ADOPT` | **Upgrade Source:** None (SOLIDWORKS 2026 baseline)
- **Nguồn chính thức:** R61 PDF8-9 (R74 HIDD_SM_HEM.htm) | **Golden Benchmarks:** `GB-SM-07`
- **Quy tắc hành vi (`rule`):** Gập mép cạnh thẳng tấm tôn để tăng cứng và khử cạnh sắc bằng đủ 4 kiểu chuẩn SOLIDWORKS: (1) Closed (Length), (2) Open (Length + Gap Distance), (3) Tear Drop (Angle 180..270° + Radius), (4) Rolled (Angle 180..270° + Radius); hỗ trợ Material Inside vs Bend Outside, Reverse Direction, Miter Gap cho 2 mép gập giao nhau và Edit Hem Width.
- **Trigger:** Click "Hem ▾" trên Ribbon hoặc "↻ Add Hem" trên On-Canvas Mini-Bar. · **Preconditions:** Chọn >= 1 cạnh thẳng tự do trên tấm tôn. · **Data Effect:** Tạo HemFeature và thêm BendNode 180° (hoặc góc cuốn) vào Bend Tree; tính đúng triển khai trải phẳng theo độ dài cung mép gập. · **Cancel / Failure:** Esc / Cancel hủy preview; cảnh báo DFM nếu chọn Closed Hem trên Nhôm cứng (Al 5052/6061) có nguy cơ nứt mép.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Chọn nhiều cạnh gập mép dạng Selection Chips; highlight mặt gập 3D và đường chấn Hem trên 2D Flat Pattern.
2. **Parameters & Defaults (`parameters_defaults`):** Type=Open (default L=10.0mm, Gap=1.50mm) | Closed (L=10.0mm) | Tear Drop (Angle=210°, R=1.5mm) | Rolled (Angle=225°, R=2.0mm); Position=Material Inside | Bend Outside; MiterGap=0.50mm; EditHemWidth (Start/End offset).
3. **On-Canvas Affordances (`affordances`):** Segmented 4-kiểu Hem kèm sơ đồ mặt cắt minh họa, nút Flip Direction, nút tách biệt Edit Width…, banner cảnh báo bán kính gập an toàn theo vật liệu Rule.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Theo chuẩn icon R74: Hem Length L đo từ đỉnh cung ngoài (R_out = R_in + T) tới đầu mút tự do của gờ gập, nên đoạn thẳng gờ L_hem_straight = L - R_out. Open Hem: R_in = Gap/2, BA_hem = pi*(R_in + K*T), L_flat(Mat Inside) = (L_base - R_out) + BA_hem + (L - R_out), L_flat(Bend Outside) = L_base + BA_hem + (L - R_out); Closed Hem chuẩn hóa R_in tối thiểu theo hệ số dập ép; TearDrop/Rolled dùng đúng cung A và R; sai số <= 0.01 mm.
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature in-place (đổi qua lại 4 kiểu Hem không mất ID), Rollback, Undo/Redo, .tcproj, TubeScript hem(...).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Từ chối Length <= R+T ở Open/Closed Hem hoặc Gap <= 0 ở Open Hem; tự cắt Miter Gap khi 2 Hem kề nhau chạm góc.

##### `INS-SW-10 / F05` — Jog (Bậc Chấn Kép từ 1 Đường Sketch)
- **Disposition:** `ADOPT` | **Upgrade Source:** None (SOLIDWORKS 2026 baseline)
- **Nguồn chính thức:** R61 PDF10-11 (R75 c_Jogs.htm) | **Golden Benchmarks:** `GB-SM-08`
- **Quy tắc hành vi (`rule`):** Tạo bậc lệch song song gồm 2 đường chấn ngược chiều từ 1 đường thẳng Sketch trên mặt phẳng tấm tôn: chọn Fixed Face, nhập Offset Distance (3 chuẩn đo: Outside Offset / Inside Offset / Overall Dimension), chọn Jog Position (Bend Centerline / Material Inside / Material Outside / Bend Outside), bật/tắt Fix Projected Length và Jog Angle (mặc định 90°).
- **Trigger:** Click "Jog" trên Ribbon (Pre-select Sketch chứa 1 đoạn thẳng trên mặt tấm tôn). · **Preconditions:** Sketch nằm trên mặt phẳng Sheet-Metal Body có 1 đoạn thẳng cắt ngang qua tấm. · **Data Effect:** Tạo JogFeature bổ sung cặp 2 BendNode ngược chiều (UP + DOWN) vào Bend Tree. · **Cancel / Failure:** Esc / Cancel hủy; từ chối Offset quá nhỏ không đủ chứa 2 bán kính R+T.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Click chọn Fixed Face (tô xanh ngọc trên 3D), phía còn lại tự động dịch chuyển bậc kèm preview sống.
2. **Parameters & Defaults (`parameters_defaults`):** OffsetDistance=12.0mm, DimensionRef=Outside Offset (default: mặt trên-tới-mặt trên = H_overall - T theo icon R75) | Inside Offset (H_overall - 2*T) | Overall Dimension (H_overall), FixProjectedLength=ON (bù thêm phôi giữ nguyên chiều dài hình chiếu 3D), JogPosition=Bend Centerline (default) | Material Inside | Material Outside | Bend Outside, JogAngle=90.0°.
3. **On-Canvas Affordances (`affordances`):** Highlight xanh lá Fixed Face, vạch đứt nét đường Sketch Jog, mũi tên vàng đổi chiều lên/xuống ⇄ Flip.
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0 (2 góc chấn ngược chiều tạo bậc chữ Z): Điều kiện hình học tối thiểu không tự giao là H_overall >= T + (2*R + T)*(1 - cos(A)) [tương đương Outside Offset >= (2*R + T)*(1 - cos(A)) và Inside Offset >= (2*R + T)*(1 - cos(A)) - T; tại A=90°: H_overall >= 2*(R+T), Inside Offset >= 2*R]. Khi FixProjectedLength=ON tại A=90°, 2 nhánh ngang lệch nhau T nên L_flat = L_proj + H_overall - 4*R - 3*T + 2*BA = L_proj + H_outside_offset + 2*T - 2*BD (sai số <= 0.01 mm).
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature & Edit Jog Sketch in-place, Rollback, Undo/Redo, .tcproj, TubeScript jog(...).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Từ chối nếu đường Jog đi xuyên qua vùng trụ uốn đã có hoặc không cắt hết phần tách bậc.

##### `INS-SW-10 / F06` — Sketched Bend (Chấn Theo Đường Vẽ 2D Bất Kỳ Trên Mặt Tấm)
- **Disposition:** `ADOPT` | **Upgrade Source:** None (SOLIDWORKS 2026 baseline)
- **Nguồn chính thức:** R61 PDF12 (R76 HIDD_SHEET_METAL_DVE_3D_BEND.htm) + R60 PDF12 (R71) | **Golden Benchmarks:** `GB-SM-08`
- **Quy tắc hành vi (`rule`):** Bẻ cong 1 phần tấm tôn dọc theo 1 hoặc nhiều đường thẳng vẽ trên mặt phẳng tấm: chọn Fixed Face, chọn 1 trong 4 Bend Positions (Bend Centerline / Material Inside / Material Outside / Bend Outside), góc chấn Bend Angle (1..179°), Reverse Direction và bán kính/K-Factor tùy chọn.
- **Trigger:** Click "Sketched Bend" trên Ribbon (Pre/Post-select Sketch chứa >= 1 đường thẳng trên mặt tấm tôn). · **Preconditions:** Sketch nằm trên mặt phẳng tấm tôn chứa các đoạn thẳng không giao nhau. · **Data Effect:** Tạo SketchedBendFeature và sinh 1 BendNode/đường thẳng vào Bend Tree. · **Cancel / Failure:** Esc / Cancel hủy; từ chối nếu 2 đường chấn cắt nhau trên cùng 1 mặt.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Click Fixed Face trên 3D (tô xanh lá); phần di động preview uốn sống theo góc kéo hoặc số nhập.
2. **Parameters & Defaults (`parameters_defaults`):** BendPosition=Bend Centerline (default) | Material Inside | Material Outside | Bend Outside, BendAngle=90.0°, ReverseDirection=OFF, UseDefaultRadius=ON.
3. **On-Canvas Affordances (`affordances`):** Highlight Fixed Face xanh lá, đường chấn nét đứt hổ phách, mũi tên ⇄ Flip hướng uốn lên/xuống, cung hiển thị góc.
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0: Tách vùng phẳng theo đường chấn (dịch biên tuyến tính theo BendPosition: -BA/2..+BA/2 cho Bend Centerline), dựng cung trụ bán kính R_in góc A và xoay cứng nhánh con quanh trục chấn; chiều dài triển khai bảo toàn <= 0.01 mm.
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature & Edit Sketch in-place, Rollback, Undo/Redo, .tcproj, TubeScript sketched_bend(...).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Từ chối đường chấn cắt nhau hoặc nằm hoàn toàn ngoài biên tấm tôn; tự cắt rãnh Relief nếu đường chấn chỉ kéo dài 1 phần bề rộng tấm.

#### 3.3.3. Gói `INS-SW-11` — Corners, Cuts, Etch (UP-03), Tab & Slot (UP-06) & STEP Unfold (UP-04) (`10` Function IDs Phase 1)

##### `INS-SW-11 / F01` — Closed Corner (Butt / Overlap / Underlap + Multi-Angle Non-90° UP-03)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-03 (Siemens Solid Edge Multi-Angle Close Corner)
- **Nguồn chính thức:** R62 PDF1-3 (R77 c_closed_corners.htm) + Benchmark UP-03 | **Golden Benchmarks:** `GB-SM-09`
- **Quy tắc hành vi (`rule`):** Đóng kín khe hở giữa 2 cánh chấn giao góc: chọn Faces to Extend & Faces to Match (hỗ trợ Auto-Propagation), chọn loại góc Butt / Overlap / Underlap, Gap Distance (default 0.50 mm), Overlap/Underlap Ratio (0..1), Open Bend Region và Coplanar Faces; nâng cấp giải ổn định cả các góc nghiêng không vuông 90° (30°..150°).
- **Trigger:** Click "Corners ▾ -> Closed Corner" trên Ribbon. · **Preconditions:** Có >= 2 cánh chấn kề nhau tạo khe hở góc trên cùng Sheet-Metal Body. · **Data Effect:** Kéo dài mặt biên cánh theo kiểu Butt/Overlap/Underlap và tự cắt lại đường bao 2D Flat Pattern tương ứng. · **Cancel / Failure:** Esc / Cancel hủy; báo lỗi không phá hủy nếu 2 mặt không giao nhau trong giới hạn hình học.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Click 1 mặt cạnh bên cánh (Faces to Extend) tự nhận mặt đối diện (Faces to Match) khi Auto-Propagation ON.
2. **Parameters & Defaults (`parameters_defaults`):** CornerType=Butt (default) | Overlap | Underlap, GapDistance=0.50mm, OverlapRatio=1.0, OpenBendRegion=OFF, CoplanarFaces=ON.
3. **On-Canvas Affordances (`affordances`):** Highlight xanh mặt kéo dài, tím mặt đối diện, đường vàng đậm đánh dấu khe hở Gap live trước khi OK.
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0: Tính giao tuyến mặt phẳng bù trừ đúng 0.5*Gap (Butt) hoặc phủ chồng mặt đối diện theo tỷ lệ Ratio (Overlap/Underlap) cho mọi góc nhị diện 30°..150°; kiểm chứng 0 tự giao khi trải phẳng.
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature in-place, Rollback, Undo/Redo, .tcproj, TubeScript closed_corner(...).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Tự động ngăn chồng lấn vùng bán kính uốn (Open Bend Region) khi khe Gap < 0.2 mm.

##### `INS-SW-11 / F02` — Welded Corner (Mối Hàn Góc Tôn Chấn)
- **Disposition:** `ADOPT` | **Upgrade Source:** None (SOLIDWORKS 2026 baseline)
- **Nguồn chính thức:** R62 PDF4-5 (R78 HIDD_SHEET_METAL_WELD_BEAD.htm) | **Golden Benchmarks:** `GB-SM-09`
- **Quy tắc hành vi (`rule`):** Đóng góc giao giữa 2 cánh chấn bằng mối hàn góc (Weld Bead) phục vụ mô phỏng TIG/MIG và bảng BOM hàn: chọn Side Face, bán kính/bề rộng đường hàn Fillet Radius, tùy chọn Stop at Bend và gắn siêu dữ liệu Weld Symbol.
- **Trigger:** Click "Corners ▾ -> Welded Corner" trên Ribbon. · **Preconditions:** 2 cánh tôn chấn cùng độ dày tạo góc khe hàn. · **Data Effect:** Thêm hình học mối hàn hiển thị ở trạng thái 3D gấp (tự ẩn khi trải phẳng 2D Flat Pattern để không làm sai biên cắt Laser!). · **Cancel / Failure:** Esc / Cancel hủy.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Chọn cạnh/mặt khe góc trên 3D; tự ghi chú vào Cut-List / Shop Pack.
2. **Parameters & Defaults (`parameters_defaults`):** WeldRadius=2.0mm, StopAtBend=ON, AddWeldSymbol=ON.
3. **On-Canvas Affordances (`affordances`):** Preview mối hàn màu hổ phách-đồng tại góc ghép 3D.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Tạo fillet/prism lấp khe 3D nhưng gắn cờ ExcludeFromFlatPattern=true để giữ nguyên khe cắt Laser 1:1.
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature, Suppress, Undo/Redo, .tcproj.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Bỏ qua an toàn khi trải phẳng Flat Pattern; tham gia kiểm tra TIG Torch Clearance.

##### `INS-SW-11 / F03` — Break-Corner / Corner-Trim (Vát/Bo Góc & Cắt Góc Thoát Khi Phẳng)
- **Disposition:** `ADOPT` | **Upgrade Source:** None (SOLIDWORKS 2026 baseline)
- **Nguồn chính thức:** R62 PDF6-8 (R79 HIDD_SHEET_METAL_BREAK_CORNER.htm) | **Golden Benchmarks:** `GB-SM-09`
- **Quy tắc hành vi (`rule`):** Ở trạng thái 3D gấp ("Break-Corner"): vát mép Chamfer hoặc bo tròn Fillet hàng loạt góc nhọn tấm tôn (chọn từng cạnh hoặc chọn cả mặt tấm để lấy toàn bộ góc ngoài/trong). Ở trạng thái trải phẳng ("Corner-Trim"): cắt góc thoát hình Circular / Square / Bend Waist tại các giao điểm đường chấn.
- **Trigger:** Click "Corners ▾ -> Break-Corner / Corner-Trim" hoặc nút "✂ Break Corner" trên On-Canvas Mini-Bar. · **Preconditions:** Có Sheet-Metal Body; Corner-Trim khả dụng ở trạng thái Flattened / Tri-View. · **Data Effect:** Bo/vát toàn bộ chiều dày tấm tôn luôn vuông góc mặt tấm để cắt Laser 2D sạch tuyệt đối. · **Cancel / Failure:** Esc / Cancel hủy; từ chối bán kính/khoảng vát vượt quá chiều dài cạnh.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Chọn nhiều cạnh đứng hoặc 1 mặt phẳng tấm (tự thu tập góc trong/ngoài); highlight xanh các góc xử lý.
2. **Parameters & Defaults (`parameters_defaults`):** BreakType=Chamfer (default 3.0mm) | Fillet (R=3.0mm); InternalCornersOnly=OFF; CornerTrim=Circular/Square/BendWaist (Ratio=0.5*T).
3. **On-Canvas Affordances (`affordances`):** Preview 3D & 2D đồng thời đường vát/bo góc.
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0: BRepFilletAPI_MakeFillet / MakeChamfer chỉ trên các cạnh vuông góc mặt tấm (đảm bảo thành cắt luôn Normal 90°).
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature, Rollback, Undo/Redo, .tcproj, TubeScript break_corner(...).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Từ chối cạnh nằm trên đường chấn trụ (chỉ áp dụng cạnh cắt xuyên chiều dày).

##### `INS-SW-11 / F04` — Corner Relief (2-Bend / 3-Bend) + Solid Edge Bend Bulge Relief (UP-03)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-03 (Siemens Solid Edge Bend Bulge Relief)
- **Nguồn chính thức:** R62 PDF9-12 (R80 HIDD_SHEET_METAL_CORNER_RELIEF.htm) + Benchmark UP-03 | **Golden Benchmarks:** `GB-SM-09`, `GB-SM-NEG-04`
- **Quy tắc hành vi (`rule`):** Cắt góc thoát ứng suất tại giao điểm 2 đường chấn hoặc 3 đường chấn (hộp kín) bằng đủ 5 dạng chuẩn SOLIDWORKS: Rectangular, Circular, Tear, Obround, Constant Width (hỗ trợ Collect All Corners, Centered on Bend Lines, Ratio to Thickness); bổ sung chế độ "Bend Bulge Relief" (UP-03) khoét tròn/elip nhỏ tại đầu đường chấn để chống phình mép tôn khi dập máy chấn.
- **Trigger:** Click "Corners ▾ -> Corner Relief". · **Preconditions:** Có >= 1 giao điểm 2-bend hoặc 3-bend trên Sheet-Metal Body. · **Data Effect:** Tạo lỗ/rãnh thoát ứng suất trong cả 3D lẫn 2D Flat Pattern và xóa cảnh báo WARN_MISSING_RELIEF. · **Cancel / Failure:** Esc / Cancel hủy.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Nút "Collect All Corners" tự quét toàn bộ nút giao 2-bend / 3-bend và gán chip chọn trên Card.
2. **Parameters & Defaults (`parameters_defaults`):** CornerType=2-Bend | 3-Bend, ReliefType=Circular (default Ø=2*T=4.0mm) | Rectangular | Obround | Tear | Constant Width | Bend Bulge Relief (UP-03), RatioToThickness=ON (min depth >= T+R).
3. **On-Canvas Affordances (`affordances`):** Khoanh tròn vàng hổ phách vị trí cắt thoát góc ngay trên 3D và 2D Flat Pattern.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Đảm bảo chiều sâu cắt thoát >= T + R theo luật Press-Brake DFM (UP-05), biên cắt kín không mảnh vỡ sliver.
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature, Undo/Redo, .tcproj, TubeScript corner_relief(...).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Cảnh báo nếu chọn kích thước lỗ thoát ăn chạm vào lỗ bắt bu-lông lân cận.

##### `INS-SW-11 / F05` — Normal Cut, Extruded Cut (Link to Thickness) & Hole Wizard trên Sheet Metal
- **Disposition:** `ADOPT` | **Upgrade Source:** None (SOLIDWORKS 2026 baseline)
- **Nguồn chính thức:** R62 PDF13 (R81 r_normal_cut_propertymanager.htm) | **Golden Benchmarks:** `GB-SM-10`, `GB-SM-NEG-03`
- **Quy tắc hành vi (`rule`):** Lệnh "Normal Cut" và tùy chọn "Normal Cut + Link to Thickness" trong Extruded Cut đảm bảo mọi vách lỗ/rãnh cắt trên tôn (kể cả cắt xiên qua vùng uốn trụ) luôn vuông góc 90° với mặt tấm khi trải phẳng (đúng vật lý tia Laser 2D, không tạo vách vát gây sai biên cắt). Hỗ trợ trọn vẹn Hole Wizard (ISO 273 + DIN 3124 Virtual Wrench) nối trực tiếp vào luật Hole-to-Bend DFM.
- **Trigger:** Click "Normal Cut" trên Ribbon Sheet Metal hoặc bật checkbox "Normal Cut / Link to Thickness" trong Extruded Cut. · **Preconditions:** Có Sketch cắt và Sheet-Metal Body. · **Data Effect:** Cắt xuyên chiều dày tấm với thành lỗ vuông góc bề mặt ngoài/trong (hỗ trợ Optimize Geometry gộp biên cắt gọn). · **Cancel / Failure:** Esc / Cancel hủy; tự bật cảnh báo WARN_HOLE_TO_BEND nếu mép lỗ cách đường chấn < 2.5T+R (hoặc rãnh < 4T+R).
1. **Pre/Post-Selection & Sync (`selection_sync`):** Chọn Sketch hoặc các mặt cần chuẩn hóa vách cắt; highlight đỏ biên cắt trên 3D và lớp CUT_INNER trên 2D.
2. **Parameters & Defaults (`parameters_defaults`):** LinkToThickness=ON (mặc định cắt đúng T không cần gõ chiều sâu), NormalCut=ON, OptimizeGeometry=ON, OffsetPlane=Auto.
3. **On-Canvas Affordances (`affordances`):** Preview lỗ cắt màu đỏ nhạt + kiểm tra live khoảng cách tới đường chấn gần nhất.
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0: Chiếu biên Sketch lên mặt trung hòa/ngoài của vùng uốn, trải sang không gian phẳng 2D để cắt vuông góc rồi cuộn ngược về 3D (chính xác 100% đường cắt tia Laser 2D, sai số <= 0.01 mm).
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature, Rollback, Undo/Redo, .tcproj, xuất lớp CUT_INNER chuẩn DXF.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Phát hiện và cảnh báo nếu lỗ cắt cắt đứt hoàn toàn đường chấn làm tách rời thành 2 mảnh rời.

##### `INS-SW-11 / F06` — Bend Notch — Khía Định Vị Đường Chấn Chuẩn SOLIDWORKS 2025/2026
- **Disposition:** `ADOPT` | **Upgrade Source:** None (SOLIDWORKS 2026 baseline)
- **Nguồn chính thức:** R62 PDF14 (R82 r_bend_notch_propertymanager.htm) | **Golden Benchmarks:** `GB-SM-10`
- **Quy tắc hành vi (`rule`):** Cắt khía định vị cơ khí trực tiếp tại 2 đầu đường chấn ở trạng thái trải phẳng Flat Pattern (đủ 3 hình học SOLIDWORKS 2025/2026: Triangular W×D, Circular R, Rectangular W×D + nút Collect All Bends) để thợ vận hành máy chấn căn lưỡi dao chuẩn từng milimet.
- **Trigger:** Click "Bend Notch" trên Ribbon Sheet Metal (khả dụng khi mở Tri-View 2D hoặc Flatten). · **Preconditions:** Sheet-Metal Body có >= 1 đường chấn. · **Data Effect:** Gắn khía định vị vào Flat-Pattern (chỉ sinh hình học khi trải phẳng để không làm nặng rebuild 3D) và xuất thẳng ra lớp CUT_OUTER của DXF 1:1. · **Cancel / Failure:** Esc / Cancel hủy; từ chối kích thước khía lớn hơn 0.4× chiều dài đường chấn.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Click từng đường chấn trên 2D/Bend Table hoặc bấm "Collect All Bends".
2. **Parameters & Defaults (`parameters_defaults`):** NotchType=Triangular (default Width=3.0mm, Depth=2.0mm) | Circular (R=1.5mm) | Rectangular (Width=2.5mm, Depth=2.0mm); ApplyToFlatOnly=ON.
3. **On-Canvas Affordances (`affordances`):** Preview khía chữ V/tròn/vuông tại 2 đầu đường chấn ngay trên cửa sổ 2D Flat Pattern.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Boolean 2D cắt chính xác tại giao điểm đường tâm chấn và biên CUT_OUTER, giữ đường bao kín 1 vòng liên tục (0 cạnh trùng).
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature, Suppress, Undo/Redo, .tcproj, xuất DXF CUT_OUTER.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Bỏ qua khía tại đầu đường chấn đã có lỗ Corner Relief lớn hơn kích thước khía.

##### `INS-SW-11 / F07` — Native Laser Etch / Weld Marking (UP-03 Solid Edge)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-03 (Siemens Solid Edge Native Etch)
- **Nguồn chính thức:** Benchmark UP-03 (Solid Edge Etch) + R63 PDF1 (R88 Retain Scribed Faces) | **Golden Benchmarks:** `GB-SM-10`, `GB-SM-15`
- **Quy tắc hành vi (`rule`):** Công cụ chuyên dụng khắc vạch định vị hàn, dấu lắp ráp, tâm lỗ hoặc mã chi tiết chữ đơn nét (Single-Stroke Stick Font) trực tiếp lên mặt tấm tôn (không cần lách bằng Split Line hay Cut 0.01 mm). Giữ nguyên trên cả 3D gấp lẫn 2D trải phẳng (kể cả đi xuyên qua vùng uốn) và xuất thẳng vào lớp "ETCH" (màu Magenta) trong DXF 1:1.
- **Trigger:** Click "Laser Etch" trên Ribbon Sheet Metal. · **Preconditions:** Chọn mặt tấm tôn và 1 Sketch 2D (nét hở/kín) hoặc nhập chuỗi mã Part ID / vị trí dấu hàn. · **Data Effect:** Tạo LaserEtchFeature (non-cutting metadata + 3D/2D projected polylines) gắn vào Sheet-Metal Body. · **Cancel / Failure:** Esc / Cancel hủy.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Tô nét đứt màu tím Magenta (#C026D3 / #E879F9) đồng bộ trên cả 3D Viewport và 2D Flat Pattern.
2. **Parameters & Defaults (`parameters_defaults`):** Source=Sketch Entities | Part ID Text (Single-Stroke CNC Font, height=6.0mm) | Auto Weld Locator Ticks; TargetSide=Top Face | Bottom Face; LayerName=ETCH.
3. **On-Canvas Affordances (`affordances`):** Preview nét khắc tím Magenta trực tiếp trên mặt tấm tôn (không cắt thủng khối 3D).
4. **Domain Math / Kernel / DFM (`math_protocol`):** Chiếu và ánh xạ đẳng cự (isometric UV unfold) qua từng mặt phẳng/mặt trụ uốn về tọa độ phẳng 2D <= 0.01 mm; xuất DXF chỉ trên layer ETCH.
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature, Suppress, Undo/Redo, .tcproj, TubeScript laser_etch(...).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Cảnh báo nếu nét khắc vượt ra ngoài biên tấm tôn (tự cắt gọn theo biên phôi phẳng).

##### `INS-SW-11 / F08` — Tab & Slot Hợp Nhất: Sheet-to-Sheet (SOLIDWORKS) + Tube-to-Sheet Round/SHS/RHS (UP-06)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-06 (TubeCAD Stage B-4 Tube-to-Sheet Tab & Slot)
- **Nguồn chính thức:** R62 PDF15-17 (R83 r_tab_slot_propertymanager.htm) + Benchmark UP-06 | **Golden Benchmarks:** `GB-SM-11`, `GB-SM-15`
- **Quy tắc hành vi (`rule`):** Hỗ trợ trọn vẹn Tab and Slot chuẩn SOLIDWORKS giữa 2 tấm tôn (Group List, Link Groups, Equal Spacing / Spacing Length / Center Align, Start/End Offset, Tab Length/Height/Thickness, Instances to Skip, Tab/Slot Fillet/Chamfer, Slot Clearance) VÀ mở rộng độc quyền TubeCAD cho phép ngàm trực tiếp cánh tôn chấn vào ống tròn / SHS / RHS của TubeFrameAssembly — tự động đồng bộ lỗ cắt vào cả Flat DXF tấm tôn lẫn Straight Notched Tube STEP!
- **Trigger:** Click "Tab & Slot" trên Ribbon Sheet Metal (dùng chung nhân với Stage B-4 tube.tab_and_slot). · **Preconditions:** Chọn 1 Tab Edge trên Sheet-Metal Body và 1 Slot Face trên Sheet-Metal Body khác hoặc TubeMember (Round/SHS/RHS). · **Data Effect:** Thêm ngàm lồi (Tab) vào Sheet-Metal Body (hiện ngay trên Flat DXF 1:1) và cắt lỗ mộng (Slot) có khe hở Laser Clearance trên tấm đối diện hoặc ghi TubeSlotCutSpec lên ống TubeFrameAssembly. · **Cancel / Failure:** Esc / Cancel hủy; từ chối nếu Tab Edge không tiếp giáp/giao với Slot Face trong dung sai.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Slot 1 (xanh dương) = Tab Edge; Slot 2 (tím) = Slot Face (tấm tôn hoặc mặt ống RHS/SHS/Round); hỗ trợ nhiều Group liên kết.
2. **Parameters & Defaults (`parameters_defaults`):** Spacing=Equal Spacing (default 3 instances) | Spacing Length | Center Align; Start/EndOffset=15.0mm; TabLength=15.0mm; TabHeight=Up to Surface / Blind 3.0mm; SlotClearance=0.10mm (Laser); TabEdgeTreat=Chamfer 1.0mm; SlotCorner=Fillet 0.5mm; SkipInstances list.
3. **On-Canvas Affordances (`affordances`):** Preview ngàm màu vàng cam cắm khớp vào rãnh trên ống/tấm + thông số khe hở hàn TIG ngay trên 3D.
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0: Bảo đảm chiều dài & chiều rộng rãnh = Tab + 2*Clearance (sai số <= 0.05 mm); trên ống tròn/SHS/RHS sinh TubeSlotCutSpec đồng bộ trải phẳng Laser ống.
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature in-place, Rollback, Undo/Redo, .tcproj v3, xuất đồng bộ trong Unified Shop Pack + TubeScript tab_and_slot(...).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Từ chối khi Tab đâm xuyên vào vùng Bend Cylinder hoặc chồng lên lỗ bu-lông sẵn có; bảo toàn bất biến FeatureRegistry == 17 hoặc mở rộng có kiểm soát theo quyết định kiến trúc.

##### `INS-SW-11 / F09` — Convert to Sheet Metal, Rip, Insert Bends & Recognize & Unfold STEP (UP-04)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-04 (Ansys SpaceClaim Geometry-First BendGraphUnfolder)
- **Nguồn chính thức:** R62 PDF18-22 (R84/R85/R86) + Benchmark UP-04 | **Golden Benchmarks:** `GB-SM-12`, `GB-SM-NEG-06`
- **Quy tắc hành vi (`rule`):** Hỗ trợ đủ 3 lệnh chuyển đổi chuẩn SOLIDWORKS: (1) Convert to Sheet Metal (khối đặc -> vỏ tôn: chọn Fixed Face, Bend Edges / Collect All Bends, Rip Edges/Sketches tự động, Corner Defaults Butt/Overlap/Underlap, Keep Body), (2) Rip (xẻ đường rách cạnh/góc độc lập 1/2 phía với Gap), (3) Insert Bends (vỏ mỏng có sẵn góc bo -> Sheet Metal) — VÀ nâng cấp nhân hình học thuần "BendGraphUnfolder" (UP-04) tự nhận diện & trải phẳng trực tiếp file .step tôn chấn trung tính nhập ngoài (quét cặp mặt song song cách đều T, nhận diện mặt trụ uốn & tự cắt chu trình thành đường Rip hợp lệ)!
- **Trigger:** Click "Convert to Sheet Metal", "Recognize STEP" hoặc "Insert Bends / Rip" trên nhóm BASE & RULES. · **Preconditions:** Có >= 1 Solid Body (tạo nội bộ hoặc Import STEP). · **Data Effect:** Chuyển đổi khối đặc/STEP thành SheetMetalBody hoàn chỉnh có Bend Tree & Flat Pattern sống (tùy chọn Keep Body giữ nguyên khối gốc). · **Cancel / Failure:** Esc / Cancel hủy; nếu file STEP có bề dày biến thiên vượt dung sai (> ±0.05 mm) hoặc mặt cong tự do không khai triển được -> tô đỏ đúng các mặt lỗi và giải thích rõ.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Click Fixed Face (tô xanh lá); chế độ Auto STEP Unfold tự tô xanh cyan toàn bộ Bend Cylinders và nét đứt cam toàn bộ Rip Seams kèm nhãn callout trên 3D (click vào từng cạnh cho phép đổi qua lại Bend <-> Rip).
2. **Parameters & Defaults (`parameters_defaults`):** Mode=Auto STEP Unfold (UP-04) | Convert Solid | Rip; Thickness=Auto-detected (STEP) hoặc theo Shop Rule; CornerDefault=Open Butt (Gap=0.50mm) | Overlap | Underlap; KeepOriginalBody=OFF; ShowCallouts=ON.
3. **On-Canvas Affordances (`affordances`):** Tô màu phân vai trực quan (Fixed=Xanh lá, Bends=Cyan, Rips=Cam nét đứt), callout pill trên từng góc, banner xác nhận "Uniform wall T ± delta · Spanning tree valid".
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0 + BendGraphUnfolder: Xây đồ thị kề giữa các cặp mặt phẳng song song (khoảng cách d = T ± 0.02 mm, pháp tuyến ngược nhau) nối bởi mặt trụ đồng trục (R_out - R_in = T ± 0.02 mm); tìm cây khung tối ưu (Spanning Tree) từ Fixed Face, tự đánh dấu cạnh thừa chu trình thành Rip; kiểm nghiệm sai số độ dày & diện tích trải phẳng <= 0.01 mm.
5. **Lifecycle & Persistence (`lifecycle`):** Edit Feature in-place (đổi Fixed Face / Bend <-> Rip / Rule), Undo/Redo, .tcproj, TubeScript unfold_step(...) trên Desktop & WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Từ chối sạch khối đúc biến thiên bề dày (ERR_NON_UNIFORM_THICKNESS) hoặc hình hộp kín không chọn Rip (tự đề xuất 4 cạnh Rip tối ưu thay vì treo).

##### `INS-SW-11 / F10` — Unfold / Fold Feature Pair & No Bends
- **Disposition:** `ADOPT` | **Upgrade Source:** None (SOLIDWORKS 2026 baseline)
- **Nguồn chính thức:** R62 PDF23 (R87 t_Flattening_Sheet_Metal_Bends.htm) + R63 PDF8-9 (R92 c_No_Bends.htm) | **Golden Benchmarks:** `GB-SM-10`
- **Quy tắc hành vi (`rule`):** Cặp lệnh tham số trên Feature History "Unfold" (chọn Fixed Face + Bends to Unfold / Collect All Bends) để trải tạm các đường chấn được chọn, vẽ cắt lỗ/khắc Etch xuyên qua vùng uốn, rồi dùng "Fold" gập trả lại thành 3D chính xác; kèm lệnh "No Bends" lùi tạm cây lịch sử về trước các đường chấn để chỉnh sửa gốc.
- **Trigger:** Click "Unfold / Fold" hoặc "Flatten / No Bends" trên Ribbon. · **Preconditions:** Sheet-Metal Body có >= 1 đường chấn (Fold yêu cầu đã có feature Unfold phía trên). · **Data Effect:** Ghi UnfoldFeature / FoldFeature trực tiếp vào cây tham số (khác với trạng thái xem tạm Flatten/Tri-View). · **Cancel / Failure:** Esc / Cancel hủy.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Click Fixed Face + click từng mặt trụ chấn (hoặc Collect All Bends) dạng Selection Chips.
2. **Parameters & Defaults (`parameters_defaults`):** FixedFace=Auto Base Face, BendsToUnfold=Selected / Collect All Bends.
3. **On-Canvas Affordances (`affordances`):** Highlight mặt trụ uốn đang chọn màu cyan; chuyển đổi mượt giữa trạng thái gập và trải tạm.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Biến đổi ngược/xuôi chính xác qua BendNode neutral arc mapping giữ nguyên mọi cut/etch feature nằm giữa cặp Unfold -> Fold.
5. **Lifecycle & Persistence (`lifecycle`):** Nằm chính thức trong Feature History, hỗ trợ Rollback, Suppress, Undo/Redo, .tcproj.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Cảnh báo nếu người dùng quên thêm Fold tương ứng trước khi xuất 3D STEP lắp ghép.

#### 3.3.4. Gói `INS-SW-12` — Tri-View (UP-01), Brake DFM & Fold Sim (UP-05), DXF 5-Layer & Co-Pilot (`5` Function IDs Phase 1)

##### `INS-SW-12 / F01` — Simultaneous Tri-View (3D ↔ 2D Live Flat Pattern ↔ Interactive Bend Table UP-01) + Flatten / Reorder Bends
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-01 (Onshape Simultaneous Sheet Metal)
- **Nguồn chính thức:** R63 PDF1-3,7 (R88 r_flat_pattern_propertymanager.htm, R91 HIDD_BEND_REORDER.htm) + Benchmark UP-01 | **Golden Benchmarks:** `GB-SM-01`, `GB-SM-14`, `GB-SM-NEG-01`
- **Quy tắc hành vi (`rule`):** Mở ngăn chia phải "Tri-View Flat 2D" (472 px) ngay trong Viewport 3D: nửa trên hiển thị bản trải phẳng 2D 1:1 theo đúng 5 màu layer DXF (CUT_OUTER, CUT_INNER, BEND_UP, BEND_DOWN, ETCH, khung Bounding Box L×W & mũi tên Grain Direction); nửa dưới là "Interactive Bend Table" (ID, Seq #, Dir UP/DN, Angle°, R, K-Factor, BA, Bend↔Rip, DFM). Click bất kỳ dòng nào hoặc đường chấn 2D/3D lập tức highlight đồng bộ 2 chiều; sửa trực tiếp R, K-Factor, thứ tự chấn (Reorder Bends R91) hoặc đổi Bend↔Rip ngay trong bảng sẽ recompute sống (< 40 ms) và khoanh đỏ tức thì nếu phôi phẳng tự giao (ERR_FLAT_SELF_INTERSECTION)! Vẫn giữ nút Flatten truyền thống.
- **Trigger:** Click nút Hero "Tri-View Flat 2D" trên Ribbon hoặc Double-Click "Flat-Pattern1" trên cây lịch sử. · **Preconditions:** Có >= 1 Sheet-Metal Body hợp lệ. · **Data Effect:** Tạo/cập nhật FlatPatternProjection2D song song; sửa ô inline trong Bend Table ghi 1 bước QUndoCommand cục bộ trên BendNode tương ứng. · **Cancel / Failure:** Click lại "Tri-View Flat 2D" hoặc bấm Esc thu gọn ngăn; nếu có lỗi tự giao phôi phẳng vẫn hiển thị bản 2D kèm tô đỏ vùng chồng lấn để kỹ sư sửa ngay.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Đồng bộ chọn 4 chiều thời gian thực: 3D Bend Cylinder <-> 2D Flat Bend Line <-> Interactive Bend Table Row <-> Feature Tree Feature.
2. **Parameters & Defaults (`parameters_defaults`):** MergeFaces=ON, ShowBendNotes=ON (UP/DN Angle° R), ShowBoundingBox=ON, ShowGrainDirection=ON, InlineEdit=[Order#, R, K-Factor, Bend↔Rip].
3. **On-Canvas Affordances (`affordances`):** Thanh phân tách kéo giãn độ rộng drawer, zoom/pan độc lập khung 2D, bảng chú giải 5 màu layer DXF, ô chỉnh inline viền xanh dương.
4. **Domain Math / Kernel / DFM (`math_protocol`):** OCCT 7.9.0 + BendGraphUnfolder: Quét DFS từ Fixed Face xoay tuần tự các mặt con về mặt phẳng chuẩn với dịch chuyển neutral arc BA = pi*(R+K*T)*A/180; kiểm tra đa giác tự giao 2D O(E log E) (Sweep-line/BOPAlgo) báo chính xác diện tích & vùng chồng lấn.
5. **Lifecycle & Persistence (`lifecycle`):** Mọi sửa đổi R/K/Order#/Bend↔Rip trong bảng lưu trực tiếp vào .tcproj v3, hỗ trợ Undo/Redo và đồng bộ sang Bend_Tables.csv + WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Đa thân Sheet-Metal cho phép chọn body đang xem ở đầu drawer; tự gắn nhãn "Read-Only" nếu đang Rollback phía trên feature.

##### `INS-SW-12 / F02` — Live Press-Brake DFM (4 Luật Xưởng: Tự Giao, V-Die, Lỗ/Rãnh, Relief UP-05)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-05 (SendCutSend / Protocase Designer Instant Press-Brake DFM)
- **Nguồn chính thức:** Benchmark UP-05 (SendCutSend / Protocase Instant DFM) | **Golden Benchmarks:** `GB-SM-NEG-01`, `GB-SM-NEG-02`, `GB-SM-NEG-03`, `GB-SM-NEG-04`
- **Quy tắc hành vi (`rule`):** Tự động kiểm tra 4 luật Press-Brake DFM sống sau mỗi thay đổi, gắn kết quả lên "DFM Pill" ở Sidebar, khoanh đỏ/vàng trên cả 3D & 2D và đẩy thẳng vào AI Co-Pilot VerifierLoop: (1) ERR_FLAT_SELF_INTERSECTION (chồng phôi phẳng > 0.01 mm²), (2) WARN_MIN_FLANGE_VDIE (L_min < max(4T+R, 0.7*V)), (3) WARN_HOLE_TO_BEND (lỗ tròn d < 2.5T+R; rãnh song song d < 4T+R), (4) WARN_MISSING_RELIEF (chiều sâu rãnh thoát < T+R).
- **Trigger:** Chạy ngầm liên tục sau mỗi rebuild; click DFM Pill hoặc "Press-Brake DFM" để mở thẻ chi tiết & bấm [Locate] phóng thẳng vào lỗi. · **Preconditions:** Có >= 1 Sheet-Metal Body gắn Shop Rule (có V-Die). · **Data Effect:** Sinh PressBrakeDfmReport (chỉ đọc, không phá hủy hình học) đồng bộ lên 3D/2D overlays và VerifierLoop. · **Cancel / Failure:** Esc ẩn hộp chi tiết DFM; không bao giờ crash hoặc khóa thao tác chỉnh sửa của kỹ sư.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Click nút [Locate] cạnh bất kỳ lỗi DFM nào tự phóng tới (zoom-to) và nháy đỏ đúng lỗ/cánh/góc trên cả 3D và 2D Flat Pattern + đánh dấu đỏ dòng feature trên Tree.
2. **Parameters & Defaults (`parameters_defaults`):** DFM Thresholds: L_min = max(4T+R, 0.7*V_die), HoleToBend = 2.5T+R, SlotToBend = 4.0T+R, ReliefDepth = T+R (kế thừa T, R, V-Die từ Shop Rule).
3. **On-Canvas Affordances (`affordances`):** Thẻ "Press-Brake Live DFM (4 Rules)" tóm tắt xanh/đỏ góc trên 3D, vòng tròn đỏ nháy quanh lỗ/cánh vi phạm trên cả 3D & 2D, và Sidebar DFM Pill.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Khoảng cách 2D chính xác trên mặt phẳng triển khai giữa biên lỗ/rãnh với đường tiếp tuyến vùng chấn (tangent bend zone); kiểm tra tự giao 2D O(E log E) với diện tích giao > 0.01 mm².
5. **Lifecycle & Persistence (`lifecycle`):** Không làm bẩn undo stack hay file .tcproj; báo cáo DFM được nhúng vào JSON của AI Co-Pilot VerifierLoop và cảnh báo trước khi xuất Shop Pack.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Phân biệt chính xác rãnh dài (slot) song song đường chấn (4T+R) vs lỗ tròn (2.5T+R); không báo false-positive khi d >= ngưỡng.

##### `INS-SW-12 / F03` — Thanh Trượt Mô Phỏng Gấp 0%..100% & Kiểm Sơ Bộ Va Chạm Dao Chấn (Advisory UP-05)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-05 (TruTops Boost / BySoft / Radbend Press-Brake Fold Simulation)
- **Nguồn chính thức:** Benchmark UP-05 (Radbend / TruTops Boost) + R63 PDF7 (R91 HIDD_BEND_REORDER.htm) | **Golden Benchmarks:** `GB-SM-14`, `GB-SM-NEG-07`
- **Quy tắc hành vi (`rule`):** Chế độ "Fold Sim 0%..100%" trượt mô phỏng gập tuần tự theo đúng thứ tự chấn Seq #1..#N từ Bend Table (hỗ trợ Reorder Bends R91), đồng thời kiểm tra sơ bộ khe hở va chạm giữa các cánh đang chấn với bao hình dao trên (Gooseneck / Straight Punch) & cối V-Die; hiển thị rõ nhãn "Advisory Pre-Check" (không sinh G-code máy chấn CNC vật lý).
- **Trigger:** Click nút Hero "Fold Sim 0..100%" trên Ribbon Sheet Metal. · **Preconditions:** Có >= 1 Sheet-Metal Body có >= 1 đường chấn và V-Die từ Shop Rule. · **Data Effect:** Biến đổi ma trận góc gập tạm thời t in [0..1] trên nhánh BendTree theo thứ tự Seq #1..#N để dựng preview 3D (chỉ đọc). · **Cancel / Failure:** Esc / đóng thanh Fold Sim lập tức trả chi tiết về trạng thái 100% Folded 3D ban đầu.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Click bước Step #k trên thanh trượt hoặc đổi thứ tự Seq # trong Bend Table tự cập nhật chuỗi hoạt ảnh & góc mở tương ứng.
2. **Parameters & Defaults (`parameters_defaults`):** Punch Profile = Gooseneck (default) | Straight; V-Die = kế thừa Shop Rule (vd V16 88°); Slider = 0%..100% + Step #1..#N; ModeBadge = Advisory Pre-Check.
3. **On-Canvas Affordances (`affordances`):** Thanh trượt xanh lam-ngọc mượt mà, bao hình dao Gooseneck/Straight màu hổ phách nét đứt, cối V-Die và chỉ số Min Clearance (+mm xanh SAFE / -mm đỏ COLLISION).
4. **Domain Math / Kernel / DFM (`math_protocol`):** Kiểm va chạm dao dùng BVH/BRepExtrema giữa nhánh tôn quay theo góc A*t và biên dạng Punch 2D đùn dọc trục chấn; tại t=0% chi tiết phẳng z=T, tại t=100% khớp 3D gốc <= 0.01 mm.
5. **Lifecycle & Persistence (`lifecycle`):** Hoàn toàn không làm bẩn QUndoStack hay hình học lưu trong .tcproj; tuân thủ biên giới an toàn Decision Gate Q5 (Advisory only, không xuất NC/G-code).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Hộp sâu chữ C có gờ gấp trong (return flange) phải báo WARN_PUNCH_COLLISION với Straight Punch và xác nhận khoảng hở dương an toàn khi đổi sang Gooseneck Punch.

##### `INS-SW-12 / F04` — 1-Click DXF 5-Layer Chuẩn Máy Laser + Bend_Tables.csv trong Unified Shop Pack (UP-06)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-06 (TubeCAD Unified Shop Pack + Solid Edge/TRUMPF 5-Layer DXF)
- **Nguồn chính thức:** R63 PDF4-6 (R89 HIDD_DVE_PART_EXPORT_OPTIONS.htm, R90 t_Saving_Sheet_Metal_Flat_Patterns_DXF_Files.htm) + Benchmark UP-06 | **Golden Benchmarks:** `GB-SM-15`, `GB-SM-NEG-01`
- **Quy tắc hành vi (`rule`):** Xuất 1-click file DXF 1:1 (R12 AC1009, $INSUNITS=4 mm, 0 nét trùng, vòng ngoài CCW, lỗ trong CW) tự động tách sạch 5 layer chuẩn máy cắt Laser CNC: CUT_OUTER (trắng/cyan), CUT_INNER (xanh lam), BEND_UP (xanh lá nét đứt), BEND_DOWN (hổ phách gạch chấm), ETCH (tím magenta), kèm bảng Bend_Tables.csv (Bend ID, Seq, Dir, Angle°, Inside R, K-Factor, BA, BD, V-Die, Blank L×W) tự động đóng gói vào Unified Shop Pack (.zip / TCEX_ZIP) cùng với Tube STEP, YBC CSV & CutList_BOM.csv!
- **Trigger:** Click "DXF 5-Layer Pack" trên Ribbon Sheet Metal, RMB "Export Flat DXF 1:1" trên Flat-Pattern1, hoặc gọi "Fabrication Pack" / MCP tool cad.export_shop_pack. · **Preconditions:** Có >= 1 Sheet-Metal Body trải phẳng hợp lệ (cảnh báo chặn mềm nếu còn ERR_FLAT_SELF_INTERSECTION). · **Data Effect:** Ghi nguyên tử qua QSaveFile (Desktop) hoặc in-memory TCEX_ZIP (WASM/MCP) các file `SheetMetal_FlatPatterns_1to1/<Body>.dxf` và `Bend_Tables.csv`. · **Cancel / Failure:** Esc / Cancel không ghi file; nếu ERR_FLAT_SELF_INTERSECTION chặn xuất mặc định (chỉ cho Force Export khi người dùng xác nhận).
1. **Pre/Post-Selection & Sync (`selection_sync`):** Cho phép xuất riêng 1 Sheet-Metal Body đang chọn hoặc xuất lô toàn bộ Sheet-Metal Bodies trong dự án.
2. **Parameters & Defaults (`parameters_defaults`):** Format=DXF R12 (AC1009) 1:1 mm, Layers=[CUT_OUTER, CUT_INNER, BEND_UP, BEND_DOWN, ETCH] tất cả ON, IncludeBendTablesCsv=ON, MergeCollinearSegments=ON, DeduplicateTol=0.005mm.
3. **On-Canvas Affordances (`affordances`):** Checkbox chọn từng layer trên Card + xem trước trực tiếp 5 màu layer ngay trong Tri-View 2D.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Kiểm chứng hình học DXF đầu ra: 100% thực thể LINE/ARC/CIRCLE nằm trên Z=0, 0 đoạn trùng đè (dedupe <= 0.005mm), vòng CUT_OUTER khép kín <= 0.001mm, $INSUNITS=4, tọa độ dịch về góc (0,0) dương.
5. **Lifecycle & Persistence (`lifecycle`):** Đồng bộ 100% giữa Desktop C++ exporter, WASM in-memory TCEX_ZIP và MCP tool cad.export_shop_pack.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Từ chối ghi file nếu lỗi self-intersection chưa được xác nhận; tránh trùng tên body khi xuất hàng loạt bằng hậu tố _01, _02.

##### `INS-SW-12 / F05` — Multi-Domain STL/Wrench/TIG DFM + TubeScript v3 (Python ↔ WASM) & AI Co-Pilot Ctrl+K Parity (UP-06)
- **Disposition:** `UPGRADE` | **Upgrade Source:** UP-06 (TubeCAD Multi-Domain Scan/Tube + AI Co-Pilot v2 Dual-Edition Sync)
- **Nguồn chính thức:** Benchmark UP-06 + UPGRADE_STATUS.md (AI Co-Pilot v2 Dual-Edition) | **Golden Benchmarks:** `GB-SM-16`, `GB-SM-NEG-02`, `GB-SM-NEG-03`
- **Quy tắc hành vi (`rule`):** Mọi Sheet-Metal Body tham gia nguyên bản vào bộ kiểm định đa miền của TubeCAD (StlCollisionClearanceMap chống đâm lưới Scan, VirtualWrenchClearanceChecker DIN 3124 cho lỗ trên cánh tôn, TigTorchClearanceChecker 24 điểm tại mối hàn Sheet↔Tube). Mở rộng ngôn ngữ TubeScript v3 đồng bộ lockstep 1:1 giữa Python Desktop và TypeScript Web Lite (tubecad_kernel.wasm), nối thẳng vào AI Co-Pilot Ctrl+K Ghost Preview + VerifierLoop (kiểm tra tự động cả 4 luật Press-Brake DFM trước khi trả lời)!
- **Trigger:** Nhấn Ctrl+K gõ mô tả pát tôn chấn bằng tiếng Việt/Anh, chạy TubeScript trên Desktop/Web, hoặc chạy DFM / TIG Check. · **Preconditions:** Co-Pilot mode L2/L3 hoặc phiên làm việc Desktop/WASM đang mở. · **Data Effect:** Sinh Non-Destructive Ghost Preview được C++ Sandbox Worker + VerifierLoop kiểm chứng Press-Brake DFM -> nhấn Tab để Commit vào Feature History. · **Cancel / Failure:** Esc / Reject xóa sạch Ghost; nếu kịch bản AI vi phạm Press-Brake DFM (vd lỗ sát đường chấn) -> VerifierLoop trả về mã lỗi cụ thể để AI tự sửa trước khi hiện cho người dùng.
1. **Pre/Post-Selection & Sync (`selection_sync`):** Tận dụng Active Selection + UniversalMeasure gửi ngữ cảnh STL FitPlane / Tube RHS đang chọn vào Ctrl+K; hỗ trợ "✎ Tune in Card" mở lại đúng FloatingCommandCard của cánh tôn vừa tạo.
2. **Parameters & Defaults (`parameters_defaults`):** TubeScript v3 API: sheet_rule(), base_flange(), edge_flange(), miter_flange(), hem(), jog(), sketched_bend(), closed_corner(), break_corner(), corner_relief(), normal_cut(), bend_notch(), laser_etch(), tab_and_slot(), unfold_step(), export_sheet_dxf().
3. **On-Canvas Affordances (`affordances`):** Thanh Co-Pilot Ghost dưới đáy Viewport hiển thị huy hiệu xanh "✓ VerifierLoop: DFM OK" / [✓ Accept (Tab)] / [✎ Tune] / [✕ Reject].
4. **Domain Math / Kernel / DFM (`math_protocol`):** Độ lệch diện tích, thể tích và kích thước phôi phẳng giữa Desktop C++ OCCT 7.9.0 và Web Lite tubecad_kernel.wasm phải <= 0.01 mm trên cùng 1 kịch bản TubeScript.
5. **Lifecycle & Persistence (`lifecycle`):** Đảm bảo SandboxRpcHostFsGuard không ghi file trái phép; chạy bộ Eval Suite v3 Sheet Metal (Pass@1) + Vitest WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Khi L0 Off, không bật Co-Pilot hoặc Ghost; kịch bản AI vượt giới hạn số bend (> 64) hoặc tạo tự giao bị VerifierLoop chặn sạch.

#### 3.3.5. Ghi Chú 6 Mục Cho Nhóm Chia Phase 2 (`DEFER` — Chờ Quyết Định `Q4`)

##### `INS-SW-12 / F06-DEFER-PHASE2` — Danh mục 7 Lệnh Chuyên Biệt SOLIDWORKS Đề Xuất Chia Phase 2 (DEFER — Chờ User Chốt Tại Review Gate)
- **Disposition:** `DEFER` | **Upgrade Source:** Zero-Omission Disposition Gate (R63 PDF10..26)
- **Nguồn chính thức:** R63 PDF10-26 (R93/R94/R95/R96/R97/R98/R99) | **Golden Benchmarks:** `GB-SM-12`
- **Quy tắc hành vi (`rule`):** DEFER (Đề xuất tách sang Phase 2 để giữ gọn kiến trúc Phase 1, KHÔNG bỏ im lặng — trình rõ tại Cổng duyệt thiết kế để user quyết định): (1) Lofted-Bend (R93 — chuyển tiếp tròn-vuông đa đoạn chấn / Formed + Bend Deviation), (2) Swept Flange (R94 — cánh quét 3D/hình nón phức tạp), (3) Forming Tool (R95 — thư viện chày cối dập .SLDFTP louver/lance), (4) Stamp (R96 — dập nổi tự do SW 2024/2025), (5) Sheet Metal Gusset (R97 — gân dập lồi xuyên góc chấn), (6) Cross-Break (R98 — gân chéo HVAC), (7) Vent (R99 — lưới tản nhiệt đa vành, thuộc Fastening Features trong SW).
1. **Pre/Post-Selection & Sync (`selection_sync`):** Không đưa nút chết/stub lên Ribbon Phase 1 (tuân thủ Zero-Stub Rule của SPEC_DESKTOP_UI_V2).
2. **Parameters & Defaults (`parameters_defaults`):** Đã trích xuất đầy đủ tham số PropertyManager trong R63 PDF10..26 sẵn sàng mở ở Phase 2.
3. **On-Canvas Affordances (`affordances`):** Nếu gõ tên các lệnh này trong Command Finder [S], hiển thị rõ trạng thái "(Phase 2 Roadmap)" thay vì không phản hồi.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Lofted-Bend yêu cầu chia mặt khai triển trụ/nón (triangulation/facet bend lines); Forming Tool & Stamp yêu cầu biến dạng cục bộ không khai triển phẳng tuyến tính (non-developable stamping).
5. **Lifecycle & Persistence (`lifecycle`):** Giữ nguyên Schema .tcproj v3 có trường mở rộng cho Phase 2 mà không phá vỡ tương thích ngược.
6. **Edge-Cases & Failure Modes (`edge_cases`):** File STEP nhập ngoài có louver/dập nổi (Forming/Stamp) được BendGraphUnfolder gắn cờ "Faces To Exclude" (như R88) để vẫn trải phẳng được phần tôn xung quanh!

---

## 4. Cổng Duyệt Thiết Kế — 5 Quyết Định Đã Chốt (`APPROVED` — `DEC-SC-036`, `2026-12-04`, User: `"duyệt"`)

1. **`Q1` (`APPROVED`) — Vị trí Domain Tab & Bộ Preset `Shop Sheet-Metal Rules` (`INS-SW-09`):**
   - **Đã chốt:** Đặt Tab **`Sheet Metal`** ở vị trí **#3** (`Features | Sketch | Sheet Metal | Tube & Weldments | 3D Scan | Evaluate & Export`) và cài sẵn 6 preset xưởng VN (`SS400 1.5/2.0/3.0/5.0 mm`, `Inox 304 2.0 mm`, `Al 5052 2.0 mm` với cối `V = 8×T`, `K = 0.38..0.45`, vẫn cho chỉnh tự do & nhập Gauge CSV).
2. **`Q2` (`APPROVED`) — Tương tác Trực tiếp `Pull Edge → Flange` Mini-Bar (`INS-SW-10`):**
   - **Đã chốt:** Bật mặc định On-Canvas Mini-Bar `[↗ Pull Flange | ↻ Add Hem | ✂ Break Corner | ⇄ Flip]` khi click cạnh mép tấm tôn ở chế độ rảnh (tắt được trong Settings), kết hợp kéo thước `Instant3D` Length/Angle ngay trên cánh chấn.
3. **`Q3` (`APPROVED — Phương án A`) — Hợp nhất `Tab & Slot` & Quản trị `FeatureRegistry` (`INS-SW-11`):**
   - **Đã chốt:** Dùng chung 1 lõi `Tab & Slot` cho cả `Sheet↔Sheet` lẫn `Sheet↔Tube (Round/SHS/RHS)`. Thực thi theo **Phương án A**: quản trị cụm Sheet Metal trong `libs/TubeCAD.SheetMetalCore/` + `CadWorkspaceDocument::sheetMetalAssembly()` (mỗi `SheetMetalPart` sở hữu `BendTree` nội tại và đẩy khối 3D gập vào `BodyRegistry`, giao dịch Undo/Redo qua `WorkspaceDomainOp` `sheet.*` và xuất schema AI qua `FeatureRegistry::sheetMetalDefinitions()`), nhờ đó giữ nguyên tuyệt đối bất biến hồi quy **`FeatureRegistry::allDefinitions().size() == 17`** (`0` vỡ test cũ).
4. **`Q4` (`APPROVED`) — Danh mục 7 Lệnh Chuyên Biệt SOLIDWORKS Chia Phase 2 (`INS-SW-12 / F06-DEFER-PHASE2`):**
   - **Đã chốt tách sang Phase 2:** `Lofted-Bend`, `Swept Flange`, `Forming Tool (.SLDFTP)`, `Stamp`, `Sheet Metal Gusset`, `Cross-Break`, `Vent` (không đưa stub lên Ribbon Phase 1; Command Finder `[S]` báo rõ `(Phase 2 Roadmap)` và `BendGraphUnfolder` hỗ trợ `Faces to Exclude` khi nhập STEP có dập nổi).
5. **`Q5` (`APPROVED`) — Biên giới An toàn Công nghiệp của `Fold Sim 0%..100%` (`INS-SW-12`):**
   - **Đã chốt:** Phase 1 dừng nghiêm ở mức **Advisory Pre-Check** (mô phỏng góc gập `0%..100%` theo thứ tự `Seq #1..#N` + kiểm va chạm sơ bộ với bao hình dao `Straight` / `Gooseneck Punch` & `V-Die`, tuyệt đối không tự xuất G-code/NC điều khiển máy chấn CNC vật lý).
