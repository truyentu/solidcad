# Kiểm toán Hành vi 7 Điểm — Cụm 4 (`Wave 4`): Weldments / Tube Frame & Scan-to-CAD Reverse Engineering (`6` Hạng mục)

- **Ngày thực hiện:** 2026-12-03
- **Phương pháp:** Nghiên cứu Manual chính hãng **SOLIDWORKS 2025 Weldments & ScanTo3D** + Benchmark **Onshape Frames, Bend-Tech Pro / BLM ArTube, Geomagic Design X** × Kiểm toán mã nguồn C++ (`libs/TubeCAD.App/tools/tube/`, `libs/TubeCAD.App/tools/scan/`, `libs/TubeCAD.TubeCore/`, `src/app/`) × Kiểm chứng trực tiếp (`Computer Use`) trên `TubeCAD.exe` ở độ phân giải thực `1366×768` (`debug_output/wave4-sw-audit-20261203/w4-01..w4-10.png`).
- **Tài liệu gốc:** [SW_DAILY_90_MASTER_CATALOG.md](SW_DAILY_90_MASTER_CATALOG.md) · [SPEC_DESKTOP_UI_V2.md](specs/SPEC_DESKTOP_UI_V2.md).

---

## Tóm tắt Kết quả Kiểm toán Cụm 4 (`6` Hạng mục: `W4-T01 .. W4-T06`)

| Phân loại đánh giá | Số lượng | Danh sách Hạng mục |
|---|---:|---|
| 🚨 **CRITICAL GAP** (Đứt gãy luồng xuất xưởng / thiếu bảng Cut-List BOM / bắt nhập 6 ô XYZ thô) | **2** | `W4-T02` (**Cut-Weld Structural Member**: bắt gõ 6 ô `Start/End X/Y/Z` thô, không bám Sketch/Datum/Axis, chỉ có ống tròn `OD×Wall`, thiếu `Groups` & `Corner Treatment`), `W4-T05` (**End Cap, Cut-List BOM & Shop Export**: **thiếu hoàn toàn bảng `Weldment Cut-List / BOM`**, các nút `Export STEP / Export LRA / Selected Tube` trên Ribbon bị nối nhầm về bộ điều khiển Legacy cũ và bỏ rơi `TubeFrameAssembly` mới!) |
| ⚠️ **PARTIAL** (Lõi tính toán B-Rep / CNC / BVH rất mạnh nhưng thiếu Live 3D Preview, Edit Lifecycle & nối tắt 1-click) | **3** | `W4-T01` (**CNC Bent Tube**: có `CLR Die Catalog` + `YBC` + `Min Clamp` đỏ, nhưng **không có Ghost Tube 3D Preview trước khi bấm OK**, tắt Snap, không sửa lại được ống đã tạo), `W4-T04` (**Corner Gusset & Tab-Slot**: lỗi `&` nuốt chữ thành `Tab _Slot`, cắt cụt `Flip Leg A/B` ở `1366×768`, không có 3D Preview tấm ke, `TabAndSlotBuilder` bị nhốt riêng cho `Tube A` trong Gusset), `W4-T06` (**Scan-to-CAD**: thuật toán IRLS/RANSAC/ICP/Stud rất tốt, nhưng thiếu nút nối tắt 1-click `Fit Plane → Sketch + Auto-Slice`, `Fit Cylinder → Tube`, thiếu tô vùng tam giác Inlier & bị lặp 2 banner lỗi) |
| ✅ **GOOD** (Lõi vượt trội SOLIDWORKS cho gia công ống tròn, chỉ cần bổ sung Preview & Nút ngữ cảnh 3D) | **1** | `W4-T03` (**2-Click Quick Notch & Auto-Notch All**: **bù chiều dày vách `Laser ID (4-Axis)` `ID Pen: 0.00 mm` vs `Laser OD`**, tự xếp hạng `MainHoop > CrossBar`, 2-click raycast trực tiếp & `Auto-Notch All` có Undo nguyên tử; chỉ thiếu Live Cut Preview trước khi OK & nút `[⇄ Swap Branch/Header]`) |

### Bằng chứng Kiểm chứng Trực tiếp (`Computer Use` — `10` ảnh chụp sống ở `1366×768`)
- [w4-01-bent-tube-card-live.png](../../../debug_output/wave4-sw-audit-20261203/w4-01-bent-tube-card-live.png): Mở `Bent Tube` trên `Tab 4: Tube Frame` — banner tính đúng `3 bends | DevLen 1253 mm | MinSeg 172 >= 65 mm`, nhưng **viewport 3D hoàn toàn trống (không có Ghost Tube Preview)** và ô `Min Clamp (mm)` bị khuất sau thanh cuộn.
- [w4-02-cut-weld-and-bent-tube-live.png](../../../debug_output/wave4-sw-audit-20261203/w4-02-cut-weld-and-bent-tube-live.png): Sau khi tạo `MainHoop_1 (Bent Ø38.1)`, mở `Cut-Weld` — bắt nhập 6 ô `Start/End X/Y/Z` (`End Z` bị khuất cuộn), không có 3D preview ống thẳng, và `MainHoop_1` không xuất hiện trên thanh Timeline đáy.
- [w4-03-quick-notch-live.png](../../../debug_output/wave4-sw-audit-20261203/w4-03-quick-notch-live.png): `2-Click Notch` tự nhận `Branch = #2 CrossBar_2` và `Header = #1 MainHoop_1` (`Cope Laser ID | Angle 63.4° | ID Pen: 0.00 mm`), form gọn không tràn, nhưng chưa tô màu phân biệt Branch/Header hay preview miệng cắt yên ngựa trước khi nhấn `OK`.
- [w4-04-corner-gusset-tab-slot-live.png](../../../debug_output/wave4-sw-audit-20261203/w4-04-corner-gusset-tab-slot-live.png): Bắt sống **4 lỗi UI cùng lúc** trên `Corner Gusset`: (1) lỗi `&` mnemonic biến `Tab & Slot` thành `Tab _Slot (Tube A)`, (2) cắt cụt 3 dòng cuối (`Tab Clearance`, `Flip Leg A`, `Flip Leg B`) ở `1366×768`, (3) không có 3D preview tấm ke tam giác dù có 4 góc phần tư, (4) cột trái cắt chữ `CrossBar_2 (Cut-Weld Ø38.0) [N...`.
- [w4-05-end-cap-and-committed-gusset-live.png](../../../debug_output/wave4-sw-audit-20261203/w4-05-end-cap-and-committed-gusset-live.png): Tấm `CornerGusset_1_2` có lỗ giảm trọng lượng xuất hiện trong `Solid Bodies`; mở `End Cap` có preview 3D nhưng **mặc định chọn nhầm `Start End` (đầu ống đã bị cắt ngàm vào `MainHoop_1`)** thay vì đầu hở `Finish End`, và hiện thừa ô `Internal Inset` khi đang ở chế độ `Outward`.
- [w4-06-welding-jig-amber-preview-live.png](../../../debug_output/wave4-sw-audit-20261203/w4-06-welding-jig-amber-preview-live.png): Preview 3D màu hổ phách rất trực quan của đồ gá in 3D `Welding Jig` (`1823 tris | FDM +0.30 mm | Slot 110°`), đồng thời lộ điểm cần cải tiến: đồ gá chưa khoét rãnh né tấm ke `CornerGusset_1_2` vừa hàn!
- [w4-07-dfm-tig-torch-24pt-live.png](../../../debug_output/wave4-sw-audit-20261203/w4-07-dfm-tig-torch-24pt-live.png): Điểm sáng kỹ thuật cực mạnh — `DFM / TIG Check` bắn 24 tia mỏ hàn TIG quanh mối nối và **phát hiện chính xác tấm ke `CornerGusset_1_2` che khuất 3/24 điểm hàn (`TIG 21/24 (3 blocked)`)** với vòng hạt xanh/đỏ trên 3D; chỉ vướng lỗi nhỏ lặp chữ `DFM / TIG: DFM ALERT:`.
- [w4-08-tab5-inspect-export-live.png](../../../debug_output/wave4-sw-audit-20261203/w4-08-tab5-inspect-export-live.png): Kiểm tra `Tab 5: Inspect & Export` — xác nhận thiếu hoàn toàn bảng `Cut-List / BOM`, còn `Selected Tube` / `All Tubes` trỏ về `RollCageProject` cũ.
- [w4-09-tab1-321-align-live.png](../../../debug_output/wave4-sw-audit-20261203/w4-09-tab1-321-align-live.png): `3-2-1 Align` cắt cụt `Flip Primary Normal` & `Reset Alignment` ở `1366×768` và hiện 2 khung báo lỗi trùng nhau.
- [w4-10-tab2-fit-plane-live.png](../../../debug_output/wave4-sw-audit-20261203/w4-10-tab2-fit-plane-live.png): `Fit Plane` hiện 2 banner trùng lặp (`Fit Plane: No scan loaded` + `[NO_SCAN]`) trên thanh Ribbon `2. Datum (STL)` đang trộn lẫn 15 nút Scan, Datum CAD, Legacy Tube Pick và Views.

---

## Kiểm toán Chi tiết 7 Điểm cho Từng Hạng mục (`W4-T01 .. W4-T06`)

---

### `W4-T01` — CNC Bent Tube (`CLR Die Catalog`, `3D PI Routing`, `Min Clamp Guard` & `YBC`)
- **Đánh giá:** ⚠️ **PARTIAL**
- **Đối chiếu chuẩn SOLIDWORKS Weldments × Bend-Tech Pro / BLM ArTube:**
  - Chọn khuôn uốn thực tế (`OD × Wall × CLR × Min Clamp`), dẫn hướng đường tâm qua chuỗi đoạn thẳng Sketch 2D/3D hoặc bắt điểm `Datum Point / Fit Cylinder Axis / Vertex`, hiển thị **Ghost 3D Tube Preview** trực tiếp khi đổi kích thước/chấm điểm, tô đỏ đoạn thẳng vi phạm kẹp máy uốn (`Min Clamp`) hoặc chồng cung (`Bend Overlap`), cho phép **Double-Click sửa lại** đường ống bất kỳ lúc nào và xuất thẳng bảng **CNC `YBC / LRA`**.
- **Hiện trạng Mã nguồn C++ & Computer Use:**
  - Mã nguồn: [TubeMemberTools.cpp](../../../libs/TubeCAD.App/tools/tube/TubeMemberTools.cpp#L83-L350), [TubeFrameController.cpp](../../../libs/TubeCAD.App/tools/tube/TubeFrameController.cpp#L316-L335), [TubeFrameModel.h](../../../libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeFrameModel.h#L80-L151).
  - **7 Điểm Hành vi:**
    1. *Entry Flows (`Pre-Select ↔ Tool-First`):* Chưa nhận chọn trước đường dẫn 2D/3D Sketch hay chuỗi điểm `Datum Point`.
    2. *Click Choreography & Live Preview:* **Thiếu Ghost 3D Tube Preview trước khi nhấn `OK`** (`w4-01`) — `BentTubeTool` chỉ đẩy `violationHighlights` (đoạn lỗi đỏ) lên `TubeFrameOverlay`, còn hình khối ống chỉ sinh ra trong `commit()`. Hơn nữa, `TubeFrameController.cpp:331` gọi `setSnapEnabled(false)` và chỉ nghe tín hiệu `pointPicked` từ lưới STL; nếu chưa nạp STL thì click trên viewport/Sketch/Datum hoàn toàn vô tác dụng!
    3. *Key / Esc / Enter FSM:* `Enter` commit, `Esc` xóa highlight đỏ và đóng Card sạch.
    4. *Smart Auto-Inference:* Lõi `BentTubeValidator` rất chuẩn xác — tính sẵn bảng `YbcBendRecord` (`Feed Y`, `Rotate B`, `Bend C`, `CLR`), chiều dài phôi khai triển `DevLen`, và phát hiện `ERR_MIN_CLAMP_VIOLATION` (cho phép tạo kèm cảnh báo cam) lẫn `ERR_BEND_OVERLAP` (chặn cứng).
    5. *Edge-Case UX:* Ở `1366×768`, ô `Min Clamp (mm)` bị cuộn khuất (`w4-01`). Đặc biệt, **đứt mạch xuất CNC LRA/STEP**: `TubeFrameAssembly::ybcTableForMember(id)` đã tính đủ YBC nhưng nút `Export LRA` & `Export STEP` trên `Tab 4` (`MainWindow.cpp:243-244`) lại gọi `m_tubePanelController` cũ, khiến ống tạo bằng `Bent Tube` mới không xuất được LRA/STEP từ Ribbon!
    6. *Edit & Undo Lifecycle:* Có `AddBentTubeCommand` (`Ctrl+Z/Y`), hàm `TubeFrameAssembly::updateBentTube(id, spec)` đã có sẵn ở tầng Kernel (`TubeFrameModel.h:133`), **nhưng UI chưa nối Double-Click / Context Menu `Edit Tube`** (`SolidWorksInspireWiring.cpp:361` chỉ bắt `feature_` và `body_`).
    7. *Modern CAD Upgrade (`Bend-Tech × Onshape`):*
       - Bật **Live Translucent 3D Tube + Centerline PI Gizmo Preview** ngay khi mở lệnh và khi kéo/nhập số.
       - Cho phép **Click chọn chuỗi cạnh 2D Sketch / Datum Point / Fit Cylinder Axis** để dựng đường tâm PI ngoài 3 mẫu Preset.
       - Mở **Double-Click `Edit Bent Tube`** + Xem nhanh bảng `YBC Table` ngay trong tab phụ của Card + nối thông nút xuất `STEP / YBC CSV`.

---

### `W4-T02` — Cut-Weld Structural Member (`Straight Round / Square / Rectangular Frame`)
- **Đánh giá:** 🚨 **CRITICAL GAP**
- **Đối chiếu chuẩn SOLIDWORKS 2025 `Structural Member` × Onshape `Frame`:**
  - Trong SOLIDWORKS `Structural Member` và Onshape `Frame`, người dùng chọn chuẩn tiết diện (`Round Tube CHS`, `Square SHS`, `Rectangular RHS`, `Angle/Channel`), rồi **click liên tiếp các đoạn thẳng Sketch 2D/3D hoặc 2 điểm nút** (hỗ trợ `Groups` liên thông tự cắt vát góc `End Miter` / `End Butt 1 & 2`, `Locate Profile` căn mép trên/dưới/tâm và xoay góc tiết diện `0°..90°`). Không ai gõ tay 6 con số tọa độ `Start X/Y/Z` – `End X/Y/Z`!
- **Hiện trạng Mã nguồn C++ & Computer Use:**
  - Mã nguồn: [TubeMemberTools.cpp](../../../libs/TubeCAD.App/tools/tube/TubeMemberTools.cpp#L354-L494).
  - **7 Điểm Hành vi:**
    1. *Entry Flows:* Không nhận chọn trước đoạn thẳng Sketch hay 2 điểm Datum.
    2. *Click Choreography & Live Preview:* Mở ra hiện **6 ô nhập tọa độ thô `Start X, Y, Z` & `End X, Y, Z`** (`w4-02`, cuộn che khuất `End Z`), **không có 3D Preview ống trước khi bấm `OK`**, và click chuột chỉ ăn nếu có lưới STL.
    3. *Key / Esc / Enter FSM:* Tuân thủ `Enter` / `Esc`, giữ chuẩn bất biến kiến trúc `DEC-SC-004` (`CutWeldMemberSpec` tuyệt đối không chứa trường `CLR / YBC`).
    4. *Smart Auto-Inference:* Mới chỉ kiểm tra `Wall < OD/2` và `L >= 5 mm`; chưa bắt dính đầu mút ống có sẵn, tâm `Fit Cylinder`, điểm `Datum Point`, hay cạnh `2D Sketch`.
    5. *Edge-Case UX:* **Chỉ hỗ trợ duy nhất ống tròn `OD × Wall`** — thiếu hoàn toàn **ống hộp vuông / chữ nhật (`SHS / RHS`, ví dụ `40×40×3`, `50×25×2.5`)** vốn chiếm ~50% khung gá hàn, bàn máy và khung phụ ô tô!
    6. *Edit & Undo Lifecycle:* Có Undo/Redo tạo mới, nhưng chưa cho Double-Click sửa lại tọa độ/tiết diện của thanh `Cut-Weld` đã tạo.
    7. *Modern CAD Upgrade (`SOLIDWORKS Weldments × Onshape Frames`):*
       - Thay 6 ô XYZ thô (đẩy vào nhóm thu gọn `Advanced Coordinates`) bằng **2 chế độ chọn chuẩn CAD**: **(a) `Sketch / Edge Chain` (click 1 phát ăn cả khung chữ nhật 4 thanh kèm tự cắt góc `Miter 45° / Butt`)** và **(b) `Point-to-Point Snap` (bắt dính Vertex, Datum Point, Tube Endpoint, Fit Cylinder Axis)** kèm **Live 3D Tube Preview**.
       - Bổ sung thư viện tiết diện **Ống hộp vuông/chữ nhật (`SHS / RHS`) + Ống tròn (`CHS`)** kèm `Profile Alignment (Center / Top / Side)` & góc xoay `Rotation °` (vẫn bảo toàn `DEC-SC-004` zero CLR/YBC).

---

### `W4-T03` — 2-Click Quick Notch & Auto-Notch All (`4-Axis Laser ID/OD` & `Miter`)
- **Đánh giá:** ✅ **GOOD** *(Vũ khí chuyên ngành vượt SOLIDWORKS chuẩn — cần thêm Live Cut Preview & Joint Badge)*
- **Đối chiếu chuẩn SOLIDWORKS `Trim/Extend` × Onshape `Frame Trim` × BLM ArTube:**
  - SOLIDWORKS `Trim/Extend` cắt Boolean bề mặt rất tốn thao tác với khung nhiều ống và **không tự bù chiều dày vách trong (`ID Wall Compensation`)** cho máy cắt laser ống 4 trục (khiến ống nhánh đâm cấn mặt trong vào ống chính khi lắp hàn). `TubeCAD` đã giải quyết xuất sắc bài toán này!
- **Hiện trạng Mã nguồn C++ & Computer Use:**
  - Mã nguồn: [TubeNotchTools.cpp](../../../libs/TubeCAD.App/tools/tube/TubeNotchTools.cpp#L136-L542).
  - **7 Điểm Hành vi:**
    1. *Entry Flows:* Hỗ trợ chọn trước 1 ống trong `Scene Browser` (`SolidWorksInspireWiring.cpp:408`) hoặc mở lệnh rồi click 2 ống trên 3D viewport.
    2. *Click Choreography & Live Preview:* Raycast 2-click (`Branch` → `Header`) mượt, tự chọn nút giao gần vị trí click nhất nếu ống cong giao 2 đầu (`TubeNotchTools.cpp:286-291`). **Điểm thiếu:** `recomputePreview()` mới tính góc giao `63.4°` trên chữ (`w4-03`), **chưa hiển thị hình ống đã cắt ngàm trực tiếp trên 3D trước khi nhấn `OK`** và chưa tô màu phân biệt ống `Branch` (vàng/đỏ phần cắt bỏ) vs `Header` (xanh giữ nguyên).
    3. *Key / Esc / Enter FSM:* Gọn, chuẩn.
    4. *Smart Auto-Inference:* Rất thông minh — tự sắp thứ tự ưu tiên kết cấu `MainHoop > APillarHalo > DoorBar > CrossBar > GussetBrace` (`tubeRolePriorityRank`), tính chính xác độ lẹm vách `OD Wall Intrusion ~X mm` so với `Laser ID (ID Pen: 0.00 mm)`, và `Auto-Notch All` quét toàn bộ khung trong 1 click!
    5. *Edge-Case UX:* Chặn sạch ống song song `< 10°` (`ERR_PARALLEL_TUBES`) và ống không giao nhau (`ERR_TUBES_DO_NOT_INTERSECT`). Thiếu nút **`[⇄ Swap Branch / Header]` 1-click** và nút **`Reset / Clear Notch`** cho 1 ống.
    6. *Edit & Undo Lifecycle:* Undo/Redo lưu snapshot B-Rep đầy đủ. Tuy nhiên ngàm cắt đang lưu dưới dạng `TopoDS_Shape notchedShape` tĩnh thay vì danh sách `NotchJointSpec` tự tính lại khi dịch chuyển ống mẹ.
    7. *Modern CAD Upgrade (`BLM ArTube × Onshape`):*
       - Hiển thị **Live 3D Saddle-Cut Preview** (tô mờ đỏ phần đầu ống bị cắt bỏ để thấy rõ hướng `Flip Keep Side` trước khi bấm `OK`).
       - Gắn nút **`[⇄ Swap Branch/Header]`** ngay trên Card + **Huy hiệu nổi tại nút giao 3D (`[⇄ | ID-Cope | Gap 0.5]`)**, và lưu tham số `NotchJointSpec` để tự cập nhật khi sửa kích thước ống.

---

### `W4-T04` — Corner Gusset & Tab-and-Slot (`Laser Plate + Interlocking Slot`)
- **Đánh giá:** ⚠️ **PARTIAL**
- **Đối chiếu chuẩn SOLIDWORKS 2025 `Gusset` + `Tab and Slot`:**
  - SOLIDWORKS tách `Gusset` (chọn 2 mặt/ống → hiện **Live 3D Preview** tấm ke tam giác hoặc vát mũi `Polygonal`, chọn vị trí căn giữa/lệch mặt bên, nút đảo chiều nhanh) và `Tab and Slot` (lệnh độc lập tạo vấu lồi `Tab` trên bất kỳ tấm B-Rep nào và tự đục lỗ mộng `Slot` có khe hở lắp ghép `Clearance` trên ống hoặc tấm nhận để tự định vị không cần đồ gá).
- **Hiện trạng Mã nguồn C++ & Computer Use:**
  - Mã nguồn: [TubeFabTools.cpp](../../../libs/TubeCAD.App/tools/tube/TubeFabTools.cpp#L119-L334), [CornerGussetAndTabSlot.h](../../../libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/CornerGussetAndTabSlot.h#L14-L80).
  - **7 Điểm Hành vi:**
    1. *Entry Flows:* Click 2 ống trên viewport hoặc chọn từ combobox.
    2. *Click Choreography & Live Preview:* **Không có Live 3D Preview tấm ke trước khi nhấn `OK`** (`w4-04`)! Vì tấm ke ở nút giao chữ T/X có tới 4 góc phần tư (`Flip Leg A` × `Flip Leg B`), việc không thấy preview khiến người dùng phải bấm `OK` mò mẫm rồi `Ctrl+Z`!
    3. *Key / Esc / Enter FSM:* Chuẩn.
    4. *Smart Auto-Inference:* Tự tìm cặp ống giao nhau đầu tiên, tự dựng mặt phẳng ke vuông góc chuẩn cắt laser 2D `FlatPlateDxfExporter` và tự kiểm tra va chạm B-Rep khi tạo `Tab & Slot`!
    5. *Edge-Case UX (Bắt sống trên `w4-04`):*
       - **Lỗi hiển thị `&`:** Nhãn `"Tab & Slot (Tube A)"` bị `QCheckBox` nuốt dấu `&` thành **`Tab _Slot (Tube A)`** (cần đổi thành `"Tab && Slot"` hoặc Progressive Disclosure).
       - **Tràn chiều cao ở `1366×768`:** Form 12 dòng phẳng khiến `Tab Clearance`, `Flip Leg A`, `Flip Leg B` bị che khuất hoàn toàn dưới đáy cuộn (`w4-04`).
       - **`TabAndSlotBuilder` bị giam hẹp:** Kernel `TabAndSlotBuilder::applyTabAndSlot(plateShape, receiverShape, req)` (`CornerGussetAndTabSlot.h:75`) nhận `TopoDS_Shape` tổng quát, nhưng trên UI chỉ cho bật trên cạnh `Tube A` của `Corner Gusset` (chưa bật được trên cả `Tube B`, và chưa có lệnh `Tab & Slot` độc lập cho pát `Extrude` gắn lên ống!).
    6. *Edit & Undo Lifecycle:* Tạo `ImportedBodyFeature` trong `PartDocument` + đục rãnh `Tube A` có Undo nguyên tử, nhưng vì lưu thành `ImportedBodyFeature` tĩnh nên sau khi tạo không Double-Click đổi lại `Leg Length` hay `Hole Dia` được.
    7. *Modern CAD Upgrade:*
       - Bật **Live 3D Preview tấm ke + vấu Tab** ngay khi mở Card (tái sử dụng kênh preview giống `TubeEndCapTool`), sửa `"Tab && Slot"`, ẩn `Tab Width / Clearance` khi chưa tích chọn (**Progressive Disclosure** để xóa sạch thanh cuộn ở `1366×768`).
       - Hỗ trợ **ke vát mũi (`Chamfered Nose`)**, chọn **Tab cả 2 cạnh (`Tube A & Tube B`)**, và mở thêm lệnh **`Tab & Slot` độc lập** cho pát gá 3D bất kỳ lắp vào ống/tấm!

---

### `W4-T05` — Tube End Cap, Cut-List BOM, Welding Jig & TIG/Scan DFM
- **Đánh giá:** 🚨 **CRITICAL GAP** *(Lõi End Cap / Jig / TIG DFM rất xuất sắc, nhưng đứt gãy Xuất xưởng & Thiếu hẳn bảng `Weldment Cut-List / BOM`)*
- **Đối chiếu chuẩn SOLIDWORKS `End Cap` + `Weldment Cut-List` × Onshape `Frames Cut List`:**
  - `End Cap`: click đầu ống hở → đặt nắp bịt ngoài (`Outward`), lọt lòng mép (`Inward` có `TIG Setback`) hoặc thụt sâu (`Internal` có `Inset`), hỗ trợ bo góc cho ống hộp.
  - `Weldment Cut-List`: **Tự động gom nhóm các thanh ống cùng tiết diện + cùng chiều dài + cùng góc cắt và các tấm phẳng cùng biên dạng + bề dày**, hiển thị bảng trực tiếp (`Item # | Qty | Profile/Plate | Cut/Dev Length | Bends/Notches | Mass`) và xuất **1-Click Shop Fabrication Pack (`STEP + YBC/LRA CSV + 1:1 DXF từng tấm + Cut-List CSV`)**.
- **Hiện trạng Mã nguồn C++ & Computer Use:**
  - Mã nguồn: [TubeEndCapTool.cpp](../../../libs/TubeCAD.App/tools/tube/TubeEndCapTool.cpp), [TubeDfmAndJigTools.cpp](../../../libs/TubeCAD.App/tools/tube/TubeDfmAndJigTools.cpp), [MainWindow.cpp](../../../src/app/MainWindow.cpp#L241-L245), [SolidWorksPayloadController.cpp](../../../src/app/SolidWorksPayloadController.cpp#L121-L148), [ProjectPersistenceExchange.cpp](../../../src/app/ProjectPersistenceExchange.cpp#L170-L250).
  - **7 Điểm Hành vi & Phát hiện Thực chiến:**
    1. *Điểm cộng Độc bản (`Welding Jig` & `DFM / TIG Check`):*
       - `TubeEndCapTool` (`w4-05`) và `WeldingJigTool` (`w4-06`) đều **có Live 3D Preview màu hổ phách** rất mượt!
       - `TubeDfmCheckTool` (`w4-07`) là tính năng "ăn tiền" bậc nhất của TubeCAD: kiểm tra đồng thời va chạm lưới `STL Scan` lẫn **24 hướng tiếp cận mỏ hàn `TIG Torch`** và phát hiện chính xác tấm ke `CornerGusset_1_2` cản 3 điểm hàn (`TIG 21/24 (3 blocked)`).
    2. *Các lỗi & khoảng trống nghiêm trọng cần xử lý:*
       - **Thiếu hoàn toàn `Weldment Cut-List / BOM Table` (`CRITICAL`):** Chưa có bảng thống kê phôi ống + tấm phẳng trong UI lẫn xuất CSV/BOM (`w4-08`).
       - **Đứt gãy Nút Xuất trên Ribbon (`CRITICAL`):**
         - `Export STEP` & `Export LRA` trên `Tab 4` gọi `m_tubePanelController` (Legacy), hoàn toàn không xuất các ống trong `TubeFrameController`!
         - `Part STEP` trên `Tab 5` chỉ xuất `PartDocument` (bỏ sót toàn bộ ống `Roll Cage Tubes`!), còn `Flat DXF 1:1` chỉ xuất được khi `PartDocument` có đúng 1 tấm phẳng duy nhất (nếu có cả Gusset + 2 End Cap + Bracket sẽ báo lỗi hoặc gộp sai)!
         - `Selected Tube` / `All Tubes` (trải phẳng ống cắt ngàm) trên `Tab 5` chỉ đọc `m_rollCageProject` cũ thay vì `TubeFrameController::session()->assembly`!
       - **UX thông minh cho `End Cap` (`w4-05`):** Mặc định chọn `Start End` kể cả khi đầu đó đã cắt ngàm chữ T vào ống khác (cần tự ưu tiên đầu hở chưa cắt ngàm hoặc nhận biết đầu ống gần điểm click chuột nhất), và ẩn `Internal Inset` khi đang chọn `Outward`.
       - **Va chạm `Welding Jig` với `Gusset` (`w4-06`):** `WeldingJigStlBuilder` cần tùy chọn trừ Boolean (`BRepAlgoAPI_Cut`) các tấm pát/gusset lân cận để đồ gá in 3D lắp vừa khít sau khi đính ke, đồng thời bỏ lặp chữ `DFM / TIG: DFM ALERT:` (`w4-07`).

---

### `W4-T06` — Scan-to-CAD Reverse Engineering (`Align`, `Fit Primitives`, `Live Slice` & `Smart Fit`)
- **Đánh giá:** ⚠️ **PARTIAL** *(Thuật toán hình học Rất Mạnh — Cần nối tắt Workflow 1-Click kiểu Geomagic Design X & gom gọn UI)*
- **Đối chiếu chuẩn Geomagic Design X × SOLIDWORKS ScanTo3D:**
  - Geomagic Design X vượt xa ScanTo3D nhờ: (1) **Tô sáng trực tiếp vùng tam giác Inlier + bản đồ sai số màu (`±mm Deviation`)** ngay khi quét chọn mặt phẳng/trụ trên lưới STL, (2) **Luồng 1-Click nối tiếp** (`Fit Plane` → bấm ngay **`[Sketch & Auto-Slice Here]`**; `Fit Cylinder` → bấm ngay **`[Create Tube Member]`**; `Stud/Bolt` → bấm ngay **`[Place Clearance Hole]`**), và (3) `3-2-1 Alignment` dẫn dắt tuần tự 3 bước chọn mặt/cạnh/gốc rõ ràng.
- **Hiện trạng Mã nguồn C++ & Computer Use:**
  - Mã nguồn: [ScanPrepTools.cpp](../../../libs/TubeCAD.App/tools/scan/ScanPrepTools.cpp), [ScanAlignTools.cpp](../../../libs/TubeCAD.App/tools/scan/ScanAlignTools.cpp), [ScanDatumFitTools.cpp](../../../libs/TubeCAD.App/tools/scan/ScanDatumFitTools.cpp).
  - **7 Điểm Hành vi:**
    1. *Entry Flows & Ribbon Layout:* Hiện các lệnh Scan bị xé lẻ qua `Tab 1` (`11` nút), `Tab 2` (`15` nút trộn lẫn cả Datum CAD + Legacy Tube Pick + Views, `w4-10`) và thanh `ViewportHudOverlay` (`STL 100% | Lock STL | Crop | Slice | Auto-Clip`). Trong UI v2.1, gom toàn bộ về 1 tab **`3D Scan`** mạch lạc + 1 nút popover **`Scan Lens`** trên `Heads-Up Pill` sẽ sạch và chuyên nghiệp hơn hẳn.
    2. *Click Choreography & Live Preview:* `Fit Plane` có `Magic Wand` (chống tràn mặt khuất `AntiBleedCamera`) + Huber IRLS báo ngay `RMS mm` và `% Inliers`; `Fit Cylinder` có RANSAC+LM + cảnh báo cung quét hẹp `< 60°`; `Stud/Bolt` tự nhận ren `M5..M20`. **Điểm thiếu:** Chưa tô sáng các tam giác STL vừa được `Magic Wand / Brush` gom chọn trên màn hình 3D, nên người dùng chỉnh `Search R` / `Max Angle` mà không thấy vùng chọn nở ra tới đâu!
    3. *3-2-1 Align UX (`w4-09`):* Đang bắt chọn nút gạt chữ `Z/Y/X/Custom` và cắt cụt 2 checkbox dưới ở `1366×768`; khi click lên STL mới chỉ gán đồng thời `Origin` + `Primary Normal` mà thiếu bước click chọn cạnh/mặt thứ cấp (`Secondary Axis`).
    4. *Lỗi lặp 2 Banner trên toàn bộ thẻ Scan/Datum (`w4-09`, `w4-10`):* Mọi thẻ Scan/Datum đều gắn cả `LiveMetricBanner` lẫn `ValidationSummary` đỏ bên dưới, làm hiện 2 câu `No scan loaded` + `[NO_SCAN] Import an STL scan...` chồng lên nhau tốn diện tích.
    5. *Modern CAD Upgrade (`Geomagic Design X` 1-Click Bridges):*
       - Thêm nút hành động phụ **`[✓ OK & Sketch Slice]`** ngay trên Card `Fit Plane` (1 click vừa lưu mặt phẳng, vừa bật `Live Slice + Auto-Clip`, vừa mở `2D Sketch` vuông góc!).
       - Thêm nút **`[✓ OK & Build Tube]`** trên `Fit Cylinder` (dựng ngay ống `Cut-Weld` trùng tâm và đường kính vừa đo từ lưới Scan!) và cho phép `Bent Tube` / `Cut-Weld` bắt dính trực tiếp vào trục `Cyl Axis` / điểm `Stud M10`.
       - Tô màu xanh ngọc vùng tam giác Inlier đang được `Magic Wand / Paint Brush` chọn trực tiếp trên lưới STL.

---

## Tổng hợp Backlog Cải tiến Cụm 4 (`Wave 4 Prioritized Backlog`)

| Mức ưu tiên | Mã | Hạng mục nâng cấp Cụm 4 | Tệp / Tầng kiến trúc dự kiến |
|---|---|---|---|
| **P0 (Critical)** | `W4-B01` | **Hợp nhất đường xuất xưởng (`Unified Shop Export`) & Gỡ nút Legacy gây nhiễu:** Nối `Export STEP`, `Export LRA/YBC CSV`, `Selected/All Straight Tube` và `Per-Body Flat DXF 1:1` đọc trực tiếp từ `TubeFrameController::session()->assembly` + `PartDocument` (kèm nút **1-Click Fabrication Pack**); ẩn/gom các nút Legacy cũ. | `ProjectPersistenceExchange.cpp`, `TubeFrameController`, `FusionRibbonSpecs.h` |
| **P0 (Critical)** | `W4-B02` | **Bảng `Weldment Cut-List & Plate BOM` thời gian thực:** Tự động gom nhóm ống (`Bent` có số góc uốn + `DevLen` / `Cut-Weld` chiều dài cắt + trạng thái `Notch`) và tấm phẳng (`Gusset`, `End Cap`, `Bracket` kèm bề dày `t` + kích thước phôi DXF + khối lượng) ngay ở ngăn dưới `DualZoneSidebarPanel` + xuất `CutList_BOM.csv`. | `TubeCore` (`CutListGenerator`), `DualZoneSidebarPanel` |
| **P0 (Critical)** | `W4-B03` | **Nâng cấp `Cut-Weld` & `Bent Tube` chuẩn SOLIDWORKS × Onshape:** Bật **Live 3D Ghost Tube Preview** trước khi bấm `OK`; cho phép click chọn **cạnh 2D Sketch / Datum Point / Tube Endpoint / Fit Cylinder Axis** (bật lại Snap thông minh thay vì tắt cứng `setSnapEnabled(false)` và đẩy 6 ô XYZ thô vào mục thu gọn); mở **Double-Click `Edit Tube`** trong cây và bổ sung tiết diện **Ống hộp vuông/chữ nhật (`SHS / RHS`)**. | `TubeMemberTools`, `TubeFrameOverlay`, `TubeFrameController` |
| **P1 (High)** | `W4-B04` | **Nâng cấp `Corner Gusset`, `Tab & Slot` độc lập & sửa lỗi Card `1366×768`:** Sửa lỗi `"Tab && Slot"` (`Tab _Slot`), áp dụng Progressive Disclosure xóa thanh cuộn, thêm **Live 3D Gusset Preview**, hỗ trợ ke vát mũi + Tab 2 cạnh, và mở lệnh **`Tab & Slot` độc lập** cho pát 3D bất kỳ lắp vào ống/tấm. | `TubeFabTools`, `AdjacentPropertyCard` |
| **P1 (High)** | `W4-B05` | **Nâng cấp `2-Click Notch`, `End Cap` & `Welding Jig` thông minh:** Thêm **Live 3D Saddle-Cut Preview** + nút **`[⇄ Swap Branch/Header]`** cho `2-Click Notch`; `End Cap` tự ưu tiên đầu ống hở chưa cắt ngàm (hoặc bắt đầu ống gần chỗ click); `Welding Jig` tự khoét rãnh né tấm ke `Gusset` lân cận; bỏ lặp chữ banner `DFM / TIG`. | `TubeNotchTools`, `TubeEndCapTool`, `WeldingJigStlBuilder` |
| **P1 (High)** | `W4-B06` | **Cầu nối 1-Click `Geomagic Design X` cho `3D Scan`:** Thêm `[OK & Sketch Slice]` trong `Fit Plane`, `[OK & Build Tube]` trong `Fit Cylinder`, tô sáng vùng tam giác Inlier của `Magic Wand / Brush`, dẫn dắt 3 bước chọn trên 3D cho `3-2-1 Align`, bỏ lặp 2 banner lỗi và gom gọn `Scan Lens` lên `Heads-Up Pill`. | `ScanDatumFitTools`, `ScanAlignTools`, `HeadsUpViewPill` |
| **P2 (Polish)** | `W4-B07` | **Lưu lịch sử tham số cho `NotchJointSpec` & Huy hiệu 3D tại nút giao ống:** Tự tính lại miệng cắt khi sửa kích thước ống mẹ và hiện pill `[⇄ | ID-Cope | Gap]` khi click vào mối nối trên 3D. | `TubeFrameModel`, `TubeFrameOverlay` |
