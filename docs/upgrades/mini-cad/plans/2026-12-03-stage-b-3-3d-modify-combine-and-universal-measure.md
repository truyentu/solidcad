# Kế hoạch Kỹ thuật Chi tiết — Chặng 4 (Stage B-3): 3D Modify, Multi-Body `Combine Bodies`, `Pattern/Mirror 3D` & `Universal Measure 3D`

- **Trạng thái:** `CLOSED & VERIFIED — D1–D5 APPROVED, B3-S1..B3-S6 + GATE G-B3 LIVE VERIFIED (110/110 Release CTest PASS, 808 C++ files, 0 guardrail violations, MainWindow.cpp == 380)`
- **Ngày lập:** `2026-12-03`
- **Tài liệu nguồn đối chiếu:**
  - `docs/upgrades/mini-cad/UPGRADE_STATUS.md` (Nền đã đóng & xác minh: Stage UI-1 + Stage B-1 + Stage B-2 — `104/104` Release CTest PASS, `0` guardrail violations, `MainWindow.cpp == 380`).
  - `docs/upgrades/mini-cad/specs/SPEC_DESKTOP_UI_V2.md` (Mục `3.3`: `B3-01..B3-04` và Mục `4`: `Stage B-3 / Gate G-B3`).
  - `docs/upgrades/mini-cad/SW_WAVE3_3D_MODIFY_AND_EVAL_AUDIT.md` (`W3-M01..W3-M08`, `W3-E01..W3-E03`, ảnh `w3-01..12.png`).
- **Lưu ý đồng bộ tên chặng:** `UPGRADE_STATUS.md` dòng 6/74 từng ghi gọn tiêu đề dòng tóm tắt là *"Stage B-3: 3D Modify, Tube Frame & Evaluate/Export"*. Theo `SPEC_DESKTOP_UI_V2.md` Mục 3.3 & Mục 4, **Stage B-3** bao phủ chính xác **`3D Modify, Multi-Body & Universal Evaluate` (`B3-01..B3-04` + Gate `G-B3`)**, còn Tube / Weldments / Cut-List BOM / Shop Pack thuộc **Stage B-4 (`B4-01..B4-05` + Gate `G-B4`)**. Khi bắt đầu triển khai sẽ chuẩn hóa lại câu chữ mục Next Action trong `UPGRADE_STATUS.md`.
- **Phạm vi kỹ thuật bắt buộc:** `B3-01` (P0), `B3-02` (P0), `B3-03` (P0), `B3-04` (P1) và Cổng nghiệm thu sống `G-B3`.

---

## Mục tiêu & Nguyên tắc An toàn Cứng

1. **Giữ sạch kiến trúc 4 tầng không vòng lặp (`tubecad-architecture-guard`):**
   - `src/app/MainWindow.cpp` giữ nguyên **`380 / 380` dòng** (**KHÔNG sửa**).
   - `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json` (**KHÔNG sửa**, giữ nguyên `32` ratchet và `0` vi phạm).
   - **Layer 1–2** (`libs/TubeCAD.Model/*`) tuyệt đối **0% VTK, 0% `QtWidgets`, 0% `QtGui`** (đặc biệt `UniversalMeasureEngine`, `FeaturePatternOps`, `OffsetFaceCylinderOps`, `BooleanFeature` đều thuần OCCT 7.9.0 + Eigen3 + QtCore).
   - Toàn bộ file tạo mới giữ mục tiêu `<= 430` dòng `.cpp` / `<= 170` dòng `.h` (trần cứng `550 / 220`). Chủ động **tách 3 vùng đang chạm trần đỏ** (`SolidPatternTransformTools.cpp` 546, `SolidModifyTools.cpp` 533, `CadEvaluateAndSketchPlaneController.cpp` 542) và **không chạm** `MainWindowWorkbenchWiring.cpp` (`548 -> 545`, giảm dòng!), `SolidWorksInspireWiring.cpp` (`547`), `ScanPrepController.cpp` (`546`), `FloatingCommandCard.cpp` (`542`).
2. **An toàn OCCT 7.9.0 & Tương thích ngược (`tubecad-occt-vtk-handbook`):**
   - Mọi phép trích xuất mặt/cạnh/đỉnh B-Rep & Tube đều tái sử dụng `SolidRaycastHelper` (tôn trọng `TopLoc_Location`).
   - Mọi phép biến đổi đối xứng (`gp_Trsf::SetMirror`, `det = -1`) phải kiểm `signedVolume < 0` + `Reverse()` / `ShapeFix_Solid` trước khi chạy Boolean để chống lộn ngược pháp tuyến (inside-out B-Rep).
   - Mọi phép Boolean / Chamfer / Fillet / Shell / Offset Cylinder đều bọc `SetFuzzyValue(1e-4)` + `BRepCheck_Analyzer` + kiểm thể tích dương + bảo toàn `FeatureShapeHistory` cho TopoRef v2 hạ lưu.
   - Bảo toàn `FeatureRegistry::allDefinitions().size() == 17` (`WebP2KernelBridgeTest`) vì cả 7 feature liên quan (`BooleanFeature`, `Pattern3DFeature`, `ChamferFeature`, `FilletFeature`, `ShellFeature`, `OffsetFaceFeature`, `TransformBodyFeature`) **đều đã có mặt trong 17 definition hiện hữu** — nâng cấp tại chỗ, không phá vỡ hợp đồng Web/AI Replay!
   - Đọc 100% file `.tcproj v2` cũ và bảo toàn toàn bộ **`104/104` CTest hiện hữu**.
3. **Tái sử dụng tối đa hạ tầng Stage UI-1 & Stage B-2 đã có:**
   - `FloatingCommandCard` **đã có sẵn** `setSelectionChips()`, `selectionChipRemoved`, `setSelectionIntentMode(0=Single, 1=Tangent, 2=Loop)`, `selectionIntentChanged`, và `tabGroup` — **KHÔNG cần phình `FloatingCommandCard.cpp` (`542/550`)**!
   - `EngineeringStatusBarV2` **đã có sẵn** `setInstantMeasureText(const QString&)` (`EngineeringStatusBarV2.h:29`).
   - `SolidRaycastHelper` (`src/app/SolidRaycastHelper.{h,cpp}`) **đã có sẵn** `raycastSolidBodyDetailed` & `raycastSolidEdgeOrVertex` hỗ trợ cả `PartDocument` B-Rep lẫn `TubeFrameAssembly`!
   - `MassPropertiesCalculator` **đã có sẵn** `computeForShapes(shapes, density)` (`MassPropertiesCalculator.h:57`).

---

## Phần 1 — Kiểm toán Ngân sách Số dòng & Kiến trúc Module 4 Tầng

### 1.1. Bảng Kiểm toán Số dòng Thực tế (Đo trực tiếp từ mã nguồn hiện tại)

> Không có file nào trong phạm vi Stage B-3 nằm trong `oversizedFileRatchet` — tất cả đều chịu trần chuẩn **`550` dòng `.cpp` / `220` dòng `.h`**.

| File hiện hữu | Dòng hiện tại | Trần cứng | Vùng rủi ro | Chiến lược Ngân sách trong Stage B-3 | Dự kiến sau Stage B-3 |
|---|---:|---:|:---:|---|---:|
| `src/app/MainWindow.cpp` | `380` | `380` (cứng) | 🔒 KHÓA | **KHÔNG SỬA** | `380` |
| `src/app/MainWindowWorkbenchWiring.cpp` | `548` | `550` | 🔴 ĐỎ | Gỡ `"scan.measure"` khỏi `ScanPrepController` & gỡ 3 dòng `measurePickRequested` cũ (chuyển sang `StageB3ModifyMeasureWiring`) | **`545` (-3)** |
| `src/app/SolidWorksInspireWiring.cpp` | `547` | `550` | 🔴 ĐỎ | **KHÔNG SỬA** | `547` |
| `src/app/ScanPrepController.cpp` | `546` | `550` | 🔴 ĐỎ | **KHÔNG SỬA** (`scan.measure` được định tuyến về `UniversalMeasureController`) | `546` |
| `libs/TubeCAD.App/tools/solid/SolidPatternTransformTools.cpp` | `546` | `550` | 🔴 ĐỎ | **TÁCH LÀM 3 FILE**: giữ `Pattern3DTool` (Linear/Circular), tách `Mirror3DTool.{h,cpp}` & `MoveCopyBodyTool.{h,cpp}` | **`~340` (-206)** |
| `libs/TubeCAD.UI/src/Widgets/FloatingCommandCard.cpp` | `542` | `550` | 🔴 ĐỎ | **KHÔNG SỬA** (dùng sẵn `setSelectionChips`, `selectionIntent`, `tabGroup`) | `542` |
| `src/app/CadEvaluateAndSketchPlaneController.cpp` | `542` | `550` | 🔴 ĐỎ | **TÁCH**: trích logic chọn từng body Mass Properties sang `MassPropertiesSelectionOps.{h,cpp}` | **`~505` (-37)** |
| `src/app/ParametricHistoryController.cpp` | `534` | `550` | 🟠 CAM | **KHÔNG SỬA** (chỉ mở rộng nhỏ ở `ParametricFeatureEditOps.cpp` nếu cần) | `534` |
| `libs/TubeCAD.App/tools/solid/SolidModifyTools.cpp` | `533` | `550` | 🟠 CAM | **TÁCH**: chuyển `OffsetFaceTool` sang `OffsetFaceTool.{h,cpp}`, tạo `CombineBodiesTool.{h,cpp}`, giữ `SplitBodyTool` + `ShellTool` | **`~365` (-168)** |
| `src/app/SolidToolController.cpp` | `532` | `550` | 🟠 CAM | Chỉ thêm `+4` dòng gọi `registerStageB3SolidTools(...)` + tín hiệu `selectionChipRemoved` / `selectionIntentChanged` (phần xử lý đặt trong `StageB3SolidToolsRegistration.{h,cpp}`) | `~538` |
| `src/app/ModernShellWiring.cpp` | `528` | `550` | 🟠 CAM | **KHÔNG SỬA** (wiring mới đặt trọn trong `StageB3ModifyMeasureWiring.{h,cpp}`) | `528` |
| `src/app/SolidFaceSketchCoordinator.cpp` | `515` | `550` | 🟠 CAM | Chỉ thêm `+6` dòng gọi callback `Deps::onIdleEntityPicked` cho Instant Measure | `~521` |
| `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2FeatureCodec.cpp` | `512` | `550` | 🟠 CAM | Chỉ thêm `+8` dòng mở rộng `PendingLink::extraIds` + gọi helper ngoài `ProjectSerializerV2B3ExtCodec` cho `BooleanFeature` | `~520` |
| `src/app/SolidDirectPickExtended.cpp` | `495` | `550` | 🟡 VÀNG | Chỉ thêm `+6` dòng dispatch sang `SolidDirectPickB3Ops` | `~501` |
| `libs/TubeCAD.Model/src/Documents/PartDocumentBodies.cpp` | `488` | `550` | 🟡 VÀNG | Cập nhật `keepToolBodies`, `extraToolShapes`, `PatternScope::Features`, `TransformBodyFeature::createCopy/copyCount` (`+38` dòng) | `~526` |
| `src/app/ParametricFeatureEditOps.cpp` | `487` | `550` | 🟡 VÀNG | Hỗ trợ `Edit Feature` cho `BooleanFeature` (`Combine`), `Chamfer` Angle×Dist, `Pattern3D` (`+25` dòng) | `~512` |
| `libs/TubeCAD.Model/src/Parametric/FeatureDefsModifyAndBody.cpp` | `471` | `550` | 🟡 VÀNG | Cập nhật `Pattern3D`, `TransformBody`, `OffsetFace` (`+45` dòng; nếu sát 520 sẽ tách helper) | `~516` |
| `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2AdvancedCodec.cpp` | `468` | `550` | 🟡 VÀNG | Thêm `ChamferMode/angleDeg` & `FilletMode/fullRoundFaceRefs` (`+34` dòng) | `~502` |
| `src/app/SolidDirectPickCoordinator.cpp` | `460` | `550` | 🟡 VÀNG | Chỉ ủy quyền sang `SolidDirectPickB3Ops` (`+12` dòng) | `~472` |
| `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2ModifyCodec.cpp` | `443` | `550` | 🟡 VÀNG | Thêm các trường Stage B-3 của `Pattern3D`, `OffsetFace`, `TransformBody` (hoặc đặt helper vào `ProjectSerializerV2B3ExtCodec.cpp`) | `~485` |
| `src/viewer/SolidFeaturePreviewOverlay.cpp` | `426` | `550` | 🟢 XANH | Thêm highlight mặt xóa màu hồng (`setHighlightedFaces`) & điểm skip instance (`setInstanceMarkers`) (`+65` dòng) | `~491` |
| `libs/TubeCAD.Model/src/Parametric/FeatureDefsEdgeAndHole.cpp` | `393` | `550` | 🟢 XANH | Cập nhật `BooleanFeatureDef`, `ChamferFeatureDef`, `FilletFeatureDef` (`+55` dòng) | `~448` |
| `libs/TubeCAD.Model/src/Features/ShellFeature.cpp` | `387` | `550` | 🟢 XANH | Bảo toàn tương thích ngược + helper expose danh sách mặt xóa cho preview (`+18` dòng) | `~405` |
| `libs/TubeCAD.Model/src/Features/Pattern3DFeature.cpp` | `380` | `550` | 🟢 XANH | Ủy quyền tính transform + Feature-scope cho `FeaturePatternOps` (`+45` dòng) | `~425` |
| `libs/TubeCAD.Model/src/Features/OffsetFaceFeature.cpp` | `375` | `550` | 🟢 XANH | Ủy quyền Cylinder Radial Offset cho `OffsetFaceCylinderOps` + vòng lặp Multi-Face (`+55` dòng) | `~430` |
| `libs/TubeCAD.App/tools/solid/FilletChamferTool.cpp` | `373` | `550` | 🟢 XANH | Thêm `Angle × Dist`, `Full Round`, `Face Loop`, Selection Chips (`+95` dòng) | `~468` |
| `libs/TubeCAD.Model/src/Features/ChamferFeature.cpp` | `315` | `550` | 🟢 XANH | Thêm `ChamferMode::DistanceAngle` (`AddDA`) + helper lấy vector setback `u1` (`+65` dòng) | `~380` |
| `src/app/SolidPreviewAndFlipArrow.cpp` | `274` | `550` | 🟢 XANH | Sửa mũi tên `⇄ Flip` của `Chamfer` & `OffsetFace` theo hình học thật (`+45` dòng) | `~319` |
| `libs/TubeCAD.Model/src/Features/FilletFeature.cpp` | `269` | `550` | 🟢 XANH | Thêm `FilletMode::FullRound` (3 mặt kề nhau) + Face Loop (`+85` dòng) | `~354` |
| `src/app/ModernRibbonSpecs.cpp` | `254` | `550` | 🟢 XANH | Thêm `part.combine` (`Combine Bodies`) và `part.mirror_3d` (`Mirror 3D`) lên Tab `Features` (`+14` dòng) | `~268` |
| `libs/TubeCAD.Model/src/Features/TransformBodyFeature.cpp` | `220` | `550` | 🟢 XANH | Thêm `createCopy`, `copyCount`, `pointToPoint`, `alignFlipNormal`, `resultBodies()` (`+65` dòng) | `~285` |
| `libs/TubeCAD.Model/src/Features/BooleanFeature.cpp` | `146` | `550` | 🟢 XANH | Nâng cấp `1..N` tools, `externalToolShapes` (Tube), `keepToolBodies`, `SetNonDestructive` (`+120` dòng) | `~266` |
| `src/app/StageB2SolidDatumWiring.cpp` | `145` | `550` | 🟢 XANH | Thêm `+2` dòng gọi `wireStageB3ModifyAndMeasure(r, selGestureCtrl, evalCtrl)` | `147` |

### 1.2. Sơ đồ Kiến trúc Module Mới & File Tách theo 4 Tầng (Acyclic)

```mermaid
flowchart TD
    subgraph L2["Layer 2 — TubeCAD.Model (0% VTK / QtWidgets / QtGui)"]
        M1["BooleanFeature.{h,cpp}\n(1..N tools + Tube Saddle + keepToolBodies)"]
        M2["UniversalMeasureEngine.{h,cpp} [NEW]\n(BRepExtrema_DistShapeShape + C-to-C + Angle + ΔXYZ)"]
        M3["FeaturePatternOps.{h,cpp} [NEW]\n(Linear 2D, Circular Origin, Mirror Fix, Feature-Scope)"]
        M4["OffsetFaceCylinderOps.{h,cpp} [NEW]\n(GeomAbs_Cylinder Radial Hole/Boss + Multi-Face)"]
        M5["ChamferFeature / FilletFeature / TransformBodyFeature\n(AddDA, Full Round, Copy N + Point/Mate Align)"]
        M6["ProjectSerializerV2B3ExtCodec.{h,cpp} [NEW]\n(Codec tách gọn .tcproj v2/v3 cho B3)"]
    end

    subgraph L3["Layer 3 — TubeCAD.App (0% VTK / QtWidgets)"]
        A1["CombineBodiesTool.{h,cpp} [NEW]\n(part.combine)"]
        A2["SolidPatternTransformTools.{h,cpp} [SPLIT]\n(Pattern3DTool: Linear/Circular + Dir2 + Skip)"]
        A3["Mirror3DTool.{h,cpp} [NEW]\n(part.mirror_3d tách riêng, không có Count)"]
        A4["MoveCopyBodyTool.{h,cpp} [NEW]\n(part.transform_body: Copy N, Triad, Pt2Pt, Mate)"]
        A5["OffsetFaceTool.{h,cpp} [NEW — SPLIT]\n(Multi-Face + Cylinder Radial + Chips)"]
        A6["FilletChamferTool + ShellTool\n(Angle×Dist, Full Round, Loop, 0-Face=Closed Hollow)"]
    end

    subgraph L4["Layer 4 — src/app & src/viewer (QtWidgets + VTK)"]
        W1["StageB3ModifyMeasureWiring.{h,cpp} [NEW]\n(Nối toàn bộ B3-01..B3-04 + Instant Measure)"]
        W2["StageB3SolidToolsRegistration.{h,cpp} [NEW]\n(Đăng ký tool B3 + chip/intent handlers)"]
        W3["SolidDirectPickB3Ops.{h,cpp} [NEW]\n(Pick Combine/Tube, Axis/Edge, Skip, Loop, Triad)"]
        W4["UniversalMeasureController.{h,cpp} [NEW]\n(scan.measure + Idle Onshape Instant Status Bar)"]
        W5["UniversalMeasureOverlay.{h,cpp} [NEW]\n(Line + ΔX Red / ΔY Green / ΔZ Blue + Callout)"]
        W6["MoveBodyTriadGizmo.{h,cpp} [NEW]\n(RGB XYZ Arrows + 3 Rotation Rings + Pivot)"]
        W7["MassPropertiesSelectionOps.{h,cpp} [NEW]\n(Chọn từng Body / Tube cho Mass Properties)"]
    end

    L4 --> L3
    L4 --> L2
    L3 --> L2
```

**Danh sách toàn bộ file tạo mới (mục tiêu `<= 420` dòng `.cpp` / `<= 160` dòng `.h`):**
- **Layer 2 (`libs/TubeCAD.Model`):**
  1. `include/TubeCAD/Model/Analysis/UniversalMeasureEngine.h` (`~130` dòng) & `src/Analysis/UniversalMeasureEngine.cpp` (`~360` dòng)
  2. `include/TubeCAD/Model/Features/FeaturePatternOps.h` (`~95` dòng) & `src/Features/FeaturePatternOps.cpp` (`~390` dòng)
  3. `include/TubeCAD/Model/Features/OffsetFaceCylinderOps.h` (`~65` dòng) & `src/Features/OffsetFaceCylinderOps.cpp` (`~290` dòng)
  4. `src/Persistence/ProjectSerializerV2B3ExtCodec.h` (`~45` dòng) & `src/Persistence/ProjectSerializerV2B3ExtCodec.cpp` (`~270` dòng)
- **Layer 3 (`libs/TubeCAD.App`):**
  5. `tools/solid/CombineBodiesTool.h` (`~115` dòng) & `tools/solid/CombineBodiesTool.cpp` (`~340` dòng)
  6. `tools/solid/Mirror3DTool.h` (`~95` dòng) & `tools/solid/Mirror3DTool.cpp` (`~260` dòng)
  7. `tools/solid/MoveCopyBodyTool.h` (`~130` dòng) & `tools/solid/MoveCopyBodyTool.cpp` (`~350` dòng)
  8. `tools/solid/OffsetFaceTool.h` (`~95` dòng) & `tools/solid/OffsetFaceTool.cpp` (`~290` dòng)
- **Layer 4 (`src/app` & `src/viewer`):**
  9. `src/app/StageB3ModifyMeasureWiring.h` (`~30` dòng) & `src/app/StageB3ModifyMeasureWiring.cpp` (`~230` dòng)
  10. `src/app/StageB3SolidToolsRegistration.h` (`~35` dòng) & `src/app/StageB3SolidToolsRegistration.cpp` (`~160` dòng)
  11. `src/app/SolidDirectPickB3Ops.h` (`~80` dòng) & `src/app/SolidDirectPickB3Ops.cpp` (`~410` dòng)
  12. `src/app/UniversalMeasureController.h` (`~115` dòng) & `src/app/UniversalMeasureController.cpp` (`~390` dòng)
  13. `src/viewer/UniversalMeasureOverlay.h` (`~85` dòng) & `src/viewer/UniversalMeasureOverlay.cpp` (`~340` dòng)
  14. `src/viewer/MoveBodyTriadGizmo.h` (`~115` dòng) & `src/viewer/MoveBodyTriadGizmo.cpp` (`~360` dòng)
  15. `src/app/MassPropertiesSelectionOps.h` (`~65` dòng) & `src/app/MassPropertiesSelectionOps.cpp` (`~185` dòng)

---

## Phần 2 — Thiết kế Chi tiết Dữ liệu, Persistence, Thuật toán OCCT & FSM (`B3-01..B3-04`)

### 2.1. `B3-01` (P0) — `Combine Bodies` (`Add / Subtract / Common` + `Keep Tool Bodies` + `Tube Saddle Cut`)

#### Hiện trạng đã xác minh trong mã nguồn
- `BooleanFeature` (`libs/TubeCAD.Model/src/Features/BooleanFeature.cpp`, 146 dòng) đã có mặt trong Layer 2, `FeatureRegistry` (`solid.boolean`) và `.tcproj v2`, nhưng **chưa có lệnh UI/Tool nào gọi tới** (`W3-M05`).
- Giới hạn hiện tại của `BooleanFeature` + `PartDocumentBodies.cpp:462-464`:
  1. Chỉ nhận đúng `1` `m_firstShape` + `1` `m_secondShape` (`IFeature*`), chưa hỗ trợ `1..N` Tool Bodies và chưa nhận được ống từ `TubeFrameAssembly`.
  2. `PartDocumentBodies.cpp:463-464` luôn tiêu thụ (`consumed.insert(...)`) cả `firstShape` lẫn `secondShape` — không có tùy chọn `Keep Tool Bodies`.

#### Mô hình Dữ liệu & Persistence (`.tcproj v2/v3` & `FeatureRegistry`)
- Mở rộng `BooleanFeature` (giữ nguyên toàn bộ API cũ để `Stage0CoreFoundationTest` & mọi test cũ không đổi):
  ```cpp
  void setKeepToolBodies(bool keep);
  bool keepToolBodies() const noexcept { return m_keepToolBodies; }

  void setExtraToolShapes(const std::vector<IFeature*>& tools);
  void addExtraToolShape(IFeature* tool);
  const std::vector<IFeature*>& extraToolShapes() const noexcept { return m_extraToolShapes; }
  std::vector<IFeature*> allToolFeatureShapes() const;

  void setExternalToolShapes(const std::vector<TopoDS_Shape>& shapes,
                             const std::vector<int>& tubeMemberIds = {},
                             const std::vector<QString>& labels = {});
  const std::vector<TopoDS_Shape>& externalToolShapes() const noexcept;
  const std::vector<int>& externalTubeMemberIds() const noexcept;
  const std::vector<QString>& externalToolLabels() const noexcept;
  ```
- **Lưu/nạp `.tcproj v2/v3` (`ProjectSerializerV2B3ExtCodec`):**
  - Ghi giữ nguyên `firstFeatureId`, `secondFeatureId` (có thể `-1` nếu chỉ cắt bằng ống ngoài `externalToolShapes`), `booleanType`.
  - Ghi thêm các trường tùy chọn khi khác mặc định: `keepToolBodies` (`bool`, mặc định `false`), `extraToolFeatureIds` (`int[]`), `externalTubeMemberIds` (`int[]`), `externalToolLabels` (`string[]`), `externalToolBrepsZ` (`string[]` nén inline B-Rep của hình dạng ống tại thời điểm cắt để bảo đảm mở lại file offline vẫn dựng đúng y hệt ngay cả khi không có assembly, đồng thời **rebind** lại `TubeFrameAssembly::member(id)->activeShape()` nếu thành viên ống tồn tại trong workspace!).
  - Trong `ProjectSerializerV2FeatureCodec.cpp`: bổ sung `std::vector<int> extraIds` vào `PendingLink` để topo-sort & kiểm chu trình DAG kiểm soát trọn vẹn `extraToolFeatureIds`.
- **`PartDocumentBodies.cpp`:**
  - `updateCombinedShape()`: luôn tiêu thụ `firstShape`; chỉ `consumed.insert(secondShape->id())` và `consumed.insert(extra->id())` khi `!boolean->keepToolBodies()`.
  - `detachRemovedFeatureReferences()` / `reattachRestoredFeatureReferences()`: xử lý sạch `extraToolShapes` khi xóa/Undo một Tool Body.
- **`FeatureDefsEdgeAndHole.cpp` (`BooleanFeatureDef`):** giữ `typeId() == "solid.boolean"` (số lượng `FeatureRegistry::allDefinitions().size()` giữ nguyên **`17`**!), bổ sung `ParamSpec` tùy chọn `keepToolBodies`, `extraToolFeatureIds`, `externalTubeMemberIds`.

#### Thuật toán OCCT 7.9.0 (`BooleanFeature::execute()`)
1. Thu thập `mainShape = m_firstShape->shape()` và danh sách `toolShapes` hợp lệ gồm `m_secondShape`, `m_extraToolShapes`, `m_externalToolShapes` (loại trùng con trỏ và cấm `tool == m_firstShape`).
2. Luôn chạy `SetNonDestructive(Standard_True)` và `SetFuzzyValue(1e-4)` trên `BRepAlgoAPI_Fuse` / `BRepAlgoAPI_Cut` / `BRepAlgoAPI_Common`:
   - `Union (Add)` & `Cut (Subtract)`: truyền 1 lần `SetArguments({mainShape})` và `SetTools(allTools)` (OCCT 7.9.0 BOPAlgo xử lý đa công cụ trong 1 lần phân hoạch tốt hơn vòng lặp nối tiếp khi nhiều ống giao nhau cùng vùng!). Nếu multi-tool gặp lỗi cục bộ, tự động fallback chạy tuần tự từng tool và báo rõ tool nào gây lỗi.
   - `Intersection (Common)`: chạy lặp từng cặp `res = Common(res, tool_i)` và dừng báo lỗi rõ ràng `"Bodies do not intersect (empty common volume)"` nếu tập giao rỗng.
3. Với `Union`/`Cut`, thử `ShapeUpgrade_UnifySameDomain(rawRes, Standard_True, Standard_True, Standard_False)` trong `try/catch`; chỉ chấp nhận bản unify nếu `BRepCheck_Analyzer` pass và thể tích lệch `< 0.1%`, nếu không giữ `rawRes` sạch.
4. Kiểm `BRepCheck_Analyzer(candidate).IsValid()` + `BRepGProp::VolumeProperties` (`vol > 1e-6`).
5. Lan truyền `m_shapeHistory.propagateFromParent(mainShape, m_firstShape->shapeHistory(), op.History(), candidate, m_id, TopoRole::GenericFace)` để TopoRef v2 hạ lưu (Fillet, Chamfer, Hole Wizard trên khối đã Combine) không bị gãy!

#### UI & FSM Tương tác (`CombineBodiesTool` + `SolidDirectPickB3Ops`)
- **Vị trí Ribbon (`ModernRibbonSpecs.cpp`):** Tab `Features` → nhóm `Cut & Fasteners` (hoặc `Modify & Pattern` ngay cạnh `Split Clamp`): lệnh `part.combine` (`Combine Bodies`, icon `combine_bodies`).
- **Floating Command Card (`CombineBodiesTool`):**
  1. `operation` (`SegmentedToggleField`: `Add` | `Subtract` | `Common`).
  2. `mainBody` (`PickSlotField`: `Main Body`, max 1, auto-advance sang `toolBodies`, 1 Selection Chip).
  3. `toolBodies` (`PickSlotField`: `Tool Bodies (Solids / Tubes)`, min 1, max 32, danh sách Selection Chips xóa từng cái được).
  4. `keepToolBodies` (`CheckboxField`: `Keep Tool Bodies`).
  5. `status` (`LiveMetricBanner`: báo số body đầu vào, trạng thái Keep Tools, thể tích ước tính).
- **Direct 3D Pick:** click vào khối B-Rep hoặc ống `TubeFrameAssembly` trên viewport (raycast sắp theo độ sâu bằng `SolidRaycastHelper`). Khi slot `Main Body` active -> gán Main Body (không cho phép chọn ống làm Main Body nếu ống không thuộc `PartDocument`, hiện thông báo hướng dẫn chọn B-Rep làm Main Body và ống làm Tool Body cho Saddle Cut!). Khi slot `Tool Bodies` active -> toggle thêm/bớt B-Rep Body hoặc Tube Member. Preview chạy **chung 1 hàm dựng OCCT** với `BooleanFeature::execute()` (tô Xanh dương cho Main, Đỏ bán trong suốt cho vùng Cut / Xanh lá cho vùng Add).

---

### 2.2. `B3-02` (P0) — `Universal Measure 3D` (B-Rep ↔ Tube ↔ STL + `Onshape Instant Measure`)

#### Hiện trạng lỗi đã xác minh trong mã nguồn
- `MainWindowWorkbenchWiring.cpp:310,508` trỏ `scan.measure` vào `ScanPrepController`.
- `ScanPrepController.cpp:386`: `if (!hasActiveTool() || !m_state || !m_state->hasRawMesh()) return;` — chặn hoàn toàn việc đo khi chưa nạp file STL, và `ScanMeasureTool` không biết B-Rep hay Tube là gì (`W3-E01`).
- `EngineeringStatusBarV2.h:29` **đã có sẵn** `setInstantMeasureText(const QString&)` nhưng chưa được nuôi dữ liệu từ chọn rảnh trên viewport (`W3-E03`).

#### Kiến trúc Layer 2 (`UniversalMeasureEngine.{h,cpp}` — 0% VTK/QtGui)
- **Kiểu thực thể đo (`MeasureEntity`):**
  ```cpp
  enum class MeasureEntityKind {
      None, Vertex, LinearEdge, CircularEdge, CurveEdge,
      PlanarFace, CylindricalFace, ConicalFace, SphericalFace,
      SolidBody, TubeMember, StlPoint, DatumPlane, DatumAxis, DatumPoint
  };
  struct MeasureEntity {
      MeasureEntityKind kind = MeasureEntityKind::None;
      QString domainTag;   // "B-Rep", "Tube", "STL", "Datum"
      QString label;       // e.g. "Cyl Face Ø11.0 (Bracket_1)"
      TopoDS_Shape shape;  // Vertex / Edge / Face / Solid (null for pure STL point)
      Eigen::Vector3d anchorPointWorld = Eigen::Vector3d::Zero();
      Eigen::Vector3d axisOriginWorld = Eigen::Vector3d::Zero();
      Eigen::Vector3d axisOrNormalWorld = Eigen::Vector3d::UnitZ();
      double radiusMm = 0.0;
      double lengthMm = 0.0;
      double areaMm2 = 0.0;
      bool hasAxisOrNormal = false;
      bool hasCenter = false;
      bool isInternalHole = false;
      int sourceId = -1;
  };
  ```
- **Kết quả đo (`MeasureResult`):**
  - `valid`, `isPair`
  - **Đơn thực thể (`measureSingle(const MeasureEntity&)`):**
    - `LinearEdge`: chiều dài `lengthMm` (`BRepGProp::LinearProperties`), tọa độ 2 đầu mút & `ΔX, ΔY, ΔZ`.
    - `CircularEdge` / `CylindricalFace` / `SphericalFace`: đường kính `diameterMm = 2*R`, bán kính `radiusMm`, tọa độ tâm `centerWorld`, hướng trục `axisOrNormalWorld` (+ diện tích mặt nếu là Face).
    - `PlanarFace`: diện tích `areaMm2` (`BRepGProp::SurfaceProperties`), chu vi `perimeterMm`, pháp tuyến `normal`.
    - `Vertex` / `StlPoint` / `DatumPoint`: tọa độ thế giới `(X, Y, Z)`.
  - **Cặp thực thể (`measurePair(const MeasureEntity& a, const MeasureEntity& b, MeasureDistanceMode mode)`):**
    - Hỗ trợ 3 chế độ (`MinClearance`, `CenterToCenter`, `MaxExtent`):
    - **Khoảng cách nhỏ nhất chính xác (`Min Dist`):**
      - Nếu cả `a` và `b` có `TopoDS_Shape` (hoặc tạo `BRepBuilderAPI_MakeVertex` cho `StlPoint` / `DatumPoint`): gọi `BRepExtrema_DistShapeShape distCalc(shapeA, shapeB)` (đã kiểm chữ ký OCCT 7.9.0 trong `BRepExtrema_DistShapeShape.hxx:46-108`) → lấy `distCalc.Value()`, `PointOnShape1(1)`, `PointOnShape2(1)`.
      - Tính chính xác `delta = p2 - p1` (`ΔX, ΔY, ΔZ`) và khoảng cách chiếu trên từng mặt chuẩn.
      - Nếu hai mặt phẳng song song (`|n1 · n2| > 0.9999`): báo thêm **khoảng cách pháp tuyến vuông góc (`Perp Dist = |(p2 - p1) · n1|`)** (đo độ dày tấm, khoảng hở hai mặt pát song song chuẩn `0.000 mm`!).
    - **Center-to-Center & Min/Max cho lỗ / trụ / ống:**
      - Nếu hai thực thể đều là đường tròn / mặt trụ / ống:
        - Trường hợp hai trục song song (`|d1 · d2| > 0.9999`): `c2cDist` = khoảng cách vuông góc giữa hai trục, `minClearance = max(0, c2cDist - r1 - r2)` (hoặc `|r1 - r2| - c2cDist` khi đồng tâm/lồng nhau!), `maxExtent = c2cDist + r1 + r2`.
        - Trường hợp hai điểm tròn (CircularEdge): `c2cDist = (center2 - center1).norm()`, đồng thời giữ khoảng cách trực giao giữa hai trục nếu hai trục chéo nhau (skew axes).
    - **Góc (`angleDeg`):** khi cả 2 thực thể có trục hoặc pháp tuyến (`PlanarFace`, `LinearEdge`, `CylindricalFace`, `DatumPlane`, `DatumAxis`):
      - `theta = acos(clamp(|d1 · d2|, 0.0, 1.0)) * 180 / π`, hiển thị cả góc nhọn `theta` và góc bù `180° - theta` (khi `0.01° < theta < 89.99°`).
  - **Đo B-Rep ↔ Bề mặt STL (không chỉ 1 điểm):** khi 1 đầu là B-Rep Face/Edge/Solid và đầu kia người dùng chọn `STL Surface`, `UniversalMeasureController` dùng `ScanBvh::closestPoint` (trong không gian STL thô qua `ScanTransform`) so với các đỉnh/điểm mẫu trên B-Rep để tìm điểm gần nhất thực sự trên STL rồi chuyển thành `MeasureEntity(StlPoint)` đưa qua `UniversalMeasureEngine` — giữ Layer 2 100% không phụ thuộc `TubeCAD.Scan`!

#### Kiến trúc Layer 4 (`UniversalMeasureController` + `UniversalMeasureOverlay`)
- **Định tuyến lệnh thống nhất:**
  - Nút Ribbon `Evaluate & Export -> Measure 3D` (`scan.measure`), nút HUD Measure, và phím tắt **`M`** đều kích hoạt `UniversalMeasureController` (kể cả khi 0 STL, chỉ B-Rep, chỉ Tube, hoặc đủ cả 3!).
  - Gỡ `"scan.measure"` khỏi `ScanPrepController` (file `MainWindowWorkbenchWiring.cpp` giảm từ `548` xuống `545` dòng!).
- **Raycast thống nhất có thứ tự ưu tiên theo chiều sâu (Depth-Sorted Unified Pick):**
  1. Bắn tia kiểm `raycastSolidEdgeOrVertex` (ngưỡng màn hình `10 px`, ưu tiên Vertex → CircularEdge → LinearEdge) trên cả `PartDocument::activeBodies()` và `TubeFrameAssembly::members()`.
  2. Bắn tia `raycastSolidBodyDetailed` trên B-Rep & Tube (lấy `faceT`). Nếu có Edge/Vertex hit với `edgeT <= faceT + 0.5 mm`, ưu tiên Edge/Vertex; ngược lại chọn Face (`Planar`, `Cylindrical`, `Conical`, `Spherical`) — tránh tuyệt đối lỗi xuyên qua mặt khối phía trước!
  3. So sánh `rayT` với `ReferencePlane` / `DatumPoint` / `DatumAxis` và `ScanBvh` STL (nếu STL hiện & không bị khóa). Thực thể gần camera nhất thắng!
- **3D Overlay (`UniversalMeasureOverlay.{h,cpp}`):**
  - Vẽ đoạn đo chính `p1 — p2` (Vàng/Cyan, nét 3.0px) + 2 chấm cầu tại `p1, p2`.
  - Khi bật `Show ΔX / ΔY / ΔZ`: vẽ đường gấp khúc 3 màu **Đỏ (`ΔX`)**, **Xanh lá (`ΔY`)**, **Xanh dương (`ΔZ`)** qua các đỉnh trung gian `(p2.x, p1.y, p1.z)` và `(p2.x, p2.y, p1.z)`.
  - Vẽ nhãn nổi 3D (child `QLabel` bán trong suốt trên `VTKViewerWidget` tự theo camera qua `WorldToDisplay`, sắc nét HiDPI ở cả `Photo Booth` & `Dark Sky`): `"45.00 mm  |  ΔX 30.0  ΔY 33.5  ΔZ 0.0"`.
- **Onshape-style Instant Status Measure (Chế độ rảnh — Idle Selection):**
  - Khi không có tool/sketch nào đang chạy, `SolidFaceSketchCoordinator` gọi callback `onIdleEntityPicked(MeasureEntity, bool ctrlHeld)` sang `UniversalMeasureController`:
    - Click thường (1 thực thể): cập nhật `EngineeringStatusBarV2::setInstantMeasureText(...)` ngay lập tức (VD: `Edge: L = 60.00 mm`, `Hole: Ø 11.00 mm`, `Face: 2400.0 mm²`).
    - `Ctrl + Click` thực thể thứ 2: đo cặp ngay và hiện `Dist: 45.00 mm | ΔX 30.0 ΔY 33.5 ΔZ 0.0 | Angle: 90.0°` trên Status Bar (kèm vẽ đường đo nhẹ tạm thời trên 3D; click nền trống tự xóa sạch!).

---

### 2.3. `B3-03` (P0) — Sửa `Circular Pattern 3D` Tâm `(0,0,0)`, Pick Trục/Cạnh, Tách `Mirror 3D` & `Scope: [Bodies | Features]`

#### Hiện trạng lỗi đã xác minh trong mã nguồn
- `SolidPatternTransformTools.cpp:308` & `337`: `feat->setAxisOrigin(Geometry::Point3::origin());` — cứng tọa độ `(0,0,0)` dù `Pattern3DFeature` đã có sẵn `m_axisOrigin` và `.tcproj` đã lưu sẵn `axisOrigin`!
- `SolidPatternTransformTools.cpp:40-100`: gom chung `Mirror / Linear / Circular` khiến chế độ Mirror hiện ô `Count` thừa, không pick được Cạnh thẳng (Linear) hay Mặt trụ/Đường tròn (Circular), không có Direction 2, không có Skip Instances, và chỉ nhân bản toàn bộ Body (không pattern/mirror riêng từng `HoleWizard`, `CutExtrude`, `Extrude`, `Rib`, `Fillet`, `Chamfer`).

#### Mô hình Dữ liệu & Persistence (`Pattern3DFeature` + `FeaturePatternOps`)
- Mở rộng `Pattern3DFeature` (tương thích 100% mặc định với v2):
  ```cpp
  enum class PatternScope { Bodies = 0, Features = 1 };

  // Scope & Seed Features
  PatternScope m_scope = PatternScope::Bodies;
  std::vector<IFeature*> m_seedFeatures; // dùng khi m_scope == Features

  // Linear Direction 2 (M x N grid)
  bool m_dir2Enabled = false;
  Geometry::Vector3 m_linearDirection2{0.0, 1.0, 0.0};
  double m_linearSpacing2Mm = 25.0;
  int m_count2 = 2;

  // Instances to Skip (0-based flat index: j * count + i, seed=0 không bỏ qua)
  std::vector<int> m_skippedIndices;

  // Optional TopoRef / Datum reference để tự chạy theo hình học gốc
  TopoRef m_axisTopoRef{};
  TopoRef m_mirrorFaceRef{};
  int m_referenceAxisId = -1;
  int m_referencePlaneId = -1;
  ```
- **Lưu/nạp `.tcproj v2/v3` (`ProjectSerializerV2B3ExtCodec` + `PendingLink::extraIds`):**
  - Ghi các trường mới khi khác mặc định (`scope`, `seedFeatureIds`, `dir2Enabled`, `linearDirection2`, `linearSpacing2Mm`, `count2`, `skippedIndices`, `axisTopoRef`, `mirrorFaceRef`, `referenceAxisId`, `referencePlaneId`).
  - `PendingLink::extraIds` trong `ProjectSerializerV2FeatureCodec.cpp` nạp & kiểm topo-sort toàn bộ `seedFeatureIds` để đảm bảo mọi seed feature (ví dụ `HoleWizardFeature`) luôn được dựng trước `Pattern3DFeature`.
  - File `.tcproj v2` cũ không có các khóa này nạp y hệt mặc định (`Bodies`, `dir2Enabled=false`, `skippedIndices={}`).

#### Thuật toán OCCT 7.9.0 (`FeaturePatternOps.{h,cpp}` — Layer 2)
1. **Tái phân giải trục/mặt tham chiếu động (nếu có `m_axisTopoRef` / `m_mirrorFaceRef`):**
   - Nếu `m_axisTopoRef` hợp lệ: resolve mặt trụ / cạnh tròn / cạnh thẳng trên `targetBody` (hoặc tra `m_referenceAxisId` trong `PartDocument`) → cập nhật `(axisOrigin, axisDir)` thật trước khi tạo ma trận biến đổi! Nếu không tìm thấy TopoRef, fallback mềm về `(m_axisOrigin, m_axisDirection)` kèm cảnh báo nhẹ.
2. **Xây danh sách ma trận biến đổi (`buildInstanceTransforms`):**
   - **Linear (1D & 2D `M × N`):** vòng `j = 0..count2-1` (nếu `dir2Enabled`, ngược lại `0..0`), `i = 0..count-1`; bỏ qua `(0,0)` (seed) và mọi `flatIdx = j * count + i` nằm trong `m_skippedIndices`. `trsf.SetTranslation(dir1 * (i * spacing1) + dir2 * (j * spacing2))`.
   - **Circular:** với `axis = gp_Ax1(gp_Pnt(axisOrigin), gp_Dir(axisDir))`:
     - Nếu `equalSpacing == true`: góc bước `stepDeg = (abs(totalAngleDeg - 360.0) < 1e-6) ? (360.0 / count) : (totalAngleDeg / (count - 1))`.
     - Nếu `equalSpacing == false`: `stepDeg = totalAngleDeg` (chính là `Instance Spacing`, góc giữa 2 bản liên tiếp!).
     - Vòng `i = 1..count-1` (bỏ qua nếu `i ∈ m_skippedIndices`): `trsf.SetRotation(axis, i * stepDeg * M_PI / 180.0)`.
   - **Mirror:** `trsf.SetMirror(gp_Ax2(origin, normal, xAxis))`.
3. **An toàn định hướng Mirror (`det = -1`):**
   - Hàm `safeTransformShape(const TopoDS_Shape& src, const gp_Trsf& trsf, bool isMirror)`:
     - Chạy `BRepBuilderAPI_Transform(src, trsf, Standard_True)`.
     - Nếu `isMirror` (hoặc `signedVolume(res) < 0`): gọi `res.Reverse()` + `ShapeFix_Solid` sửa định hướng vỏ ngoài → xác minh `signedVolume(res) > 1e-6 && BRepCheck_Analyzer(res).IsValid()`!
4. **Thực thi `PatternScope::Features` (`applyFeaturePatternOnBody`):**
   - Bắt đầu từ `TopoDS_Shape acc = targetBody->shape()` (copy non-destructive).
   - Hỗ trợ **6 loại Seed Feature cốt lõi** của CAD cơ khí:
     1. **`HoleWizardFeature`:** nhân bản từng điểm vào `entryPt` + trục `holeAxis` theo `trsf` (với Mirror: phản chiếu cả điểm lẫn vector trục lỗ), dựng dao cắt trụ/counterbore/countersink tương ứng và `BRepAlgoAPI_Cut(acc, allHoleCutters)` 1 lượt!
     2. **`CutExtrudeFeature` / `CutRevolveFeature`:** gọi `buildCutterShape()` (đã chuẩn hóa từ Stage B-2), biến đổi dao cắt qua `safeTransformShape`, gom vào `TopTools_ListOfShape cutters` rồi `BRepAlgoAPI_Cut(acc, cutters)`!
     3. **`ExtrudeFeature` / `RevolveFeature` / `RibFeature`:** lấy khối lồi thuần trước bước merge (hoặc dùng chính `seed->shape()` nếu là body độc lập), biến đổi qua `safeTransformShape` rồi `BRepAlgoAPI_Fuse(acc, bosses)`!
     4. **`FilletFeature` / `ChamferFeature`:** biến đổi tâm & tiếp tuyến các cạnh gốc của Fillet/Chamfer qua `trsf`, tìm cạnh khớp trên `acc` trong dung sai `0.25 mm` + góc tiếp tuyến `< 2°`, rồi chạy `BRepFilletAPI_MakeFillet` / `MakeChamfer` với cùng bán kính / D1-D2-Angle!
   - Nếu người dùng chọn seed feature không thuộc nhóm trên (ví dụ `ShellFeature` hay `ImportedBodyFeature`), trả về mã lỗi rõ ràng `ERR_UNSUPPORTED_SEED_FEATURE` đề xuất chuyển sang `Scope: Bodies` — không âm thầm bỏ qua!
5. **`PartDocumentBodies.cpp`:**
   - Khi `scope == PatternScope::Features`: `Pattern3DFeature` thay thế `targetBody` (giống `CutExtrude` / `HoleWizard`) và xuất 1 khối cập nhật.
   - Khi `scope == PatternScope::Bodies`: giữ hành vi `fuseWithParent` (`true` -> 1 body gộp; `false` -> `1 + K` body độc lập theo số bản không bị skip).

#### Tách 2 Lệnh & 2 Card Độc lập (`Pattern3DTool` vs `Mirror3DTool`)
- **`Pattern3DTool` (`part.pattern_3d`, trong `SolidPatternTransformTools.{h,cpp}` <= 340 dòng):**
  - Chỉ chứa **`Linear`** & **`Circular`** (không còn Mirror!).
  - Các trường gọn 2 Tab (`Pattern` | `Direction 2 & Skip`):
    - Tab 1 (`Pattern`): `mode` (`Linear | Circular`), `scope` (`Bodies | Features`), PickSlot `Bodies / Features`, PickSlot `Direction 1 / Rotation Axis` (nhận Cạnh thẳng, Mặt trụ, Cạnh tròn, Reference Axis; hiện chip VD `Cyl Axis Ø24 @ (50, 0, 10)`), `spacingMode` (`Equal Spacing | Instance Spacing` cho Circular), `spacingOrAngle`, `count`, `flipDirection`, `fuseWithParent` (chỉ khi `Bodies`).
    - Tab 2 (`Direction 2 & Skip`): `dir2Enabled`, PickSlot `Direction 2`, `spacing2Mm`, `count2`, PickSlot `Instances to Skip` (click trực tiếp chấm xanh/vàng trên 3D để bật/tắt skip + danh sách chip `Skip #3`, `Skip #5`).
- **`Mirror3DTool` (`part.mirror_3d`, file mới `Mirror3DTool.{h,cpp}` <= 260 dòng):**
  - Lệnh riêng trên Ribbon `Features -> Modify & Pattern` (SplitHero `Pattern 3D` / `Mirror 3D` hoặc 2 nút rõ ràng để giữ thanh Ribbon gọn đẹp ở `1366×768`).
  - Card sạch tuyệt đối, **KHÔNG CÓ trường `Count` thừa**: `scope` (`Bodies | Features`), PickSlot `Mirror Plane / Planar Face`, PickSlot `Bodies / Features to Mirror`, `mergeSolids` (khi `Bodies`), `status` Live Metric Banner.
  - Commit ra `Pattern3DFeature` với `mode = Pattern3DMode::Mirror` — dùng chung toàn bộ persistence, `Edit Feature`, và `FeatureRegistry` (`17` defs)!

---

### 2.4. `B3-04` (P1) — Nâng cấp `Chamfer`, `Fillet`, `Shell`, `Offset Face` (Cylinder + Multi-Face), `Move/Copy 3D Triad` & Per-Body `Mass Properties`

#### (a) `Chamfer` — `Angle × Distance (D × α°)` + Sửa Mũi tên `⇄ Flip` + `Face Loop` + Selection Chips
- **Layer 2 (`ChamferFeature.{h,cpp}`):**
  - Thêm `enum class ChamferMode { Symmetric = 0, TwoDistances = 1, DistanceAngle = 2 };` và `double m_angleDeg = 45.0;`.
  - Khi `m_mode == ChamferMode::DistanceAngle`: gọi đúng API OCCT 7.9.0 đã xác minh (`BRepFilletAPI_MakeChamfer.hxx:129-132`):
    ```cpp
    const double angleRad = std::clamp(m_angleDeg, 1.0, 89.0) * (M_PI / 180.0);
    chamfer.AddDA(m_distance, angleRad, edge, refFace);
    ```
    với `refFace = m_flipFaces ? adjFaces[1] : adjFaces[0]`.
  - Bổ sung helper tĩnh `ChamferFeature::computeSetbackArrow(const TopoDS_Shape& shape, const TopoDS_Edge& edge, bool flipFaces, Eigen::Vector3d& outMid, Eigen::Vector3d& outSetbackDir)` dùng `TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, map)` + `BRepAdaptor_Surface` để trả về đúng **trung điểm cạnh** và **vector hướng đi vào lòng mặt D1 đang chọn**.
  - Lưu/nạp `chamferMode`, `angleDeg` trong `ProjectSerializerV2AdvancedCodec.cpp` & `FeatureDefsEdgeAndHole.cpp` (mặc định: nếu v2 cũ có `hasExplicitDistance2=true` → `TwoDistances`, ngược lại `Symmetric`, `angleDeg=45.0`).
- **Layer 3 & 4 (`FilletChamferTool`, `SolidPreviewAndFlipArrow.cpp`):**
  - Card Chamfer có `chamferType` = `Equal (45°)` | `D1 × D2` | `Dist × Angle`, hiện trường `Angle (deg)` khi chọn `Dist × Angle`.
  - Sửa `SolidPreviewAndFlipArrow.cpp:239-245`: thay `Eigen::Vector3d(1,1,1).normalized()` bằng `ChamferFeature::computeSetbackArrow(...)`!
  - Kết nối `FloatingCommandCard::setSelectionChips(0, ...)` & `selectionChipRemoved` để xóa từng cạnh đã chọn; kết nối `selectionIntentChanged` (`0=Single, 1=Tangent, 2=Face Loop`) để khi ở chế độ `Loop` (hoặc click mặt phẳng) lấy toàn bộ cạnh biên kín của mặt đó!

#### (b) `Fillet` — Selection Chips + `Face Loop` + `Full Round Fillet` (3 Mặt Kề Nhau)
- **Layer 2 (`FilletFeature.{h,cpp}`):**
  - Thêm `enum class FilletMode { ConstantRadius = 0, FullRound = 1 };` và `std::vector<TopoRef> m_fullRoundFaceRefs;` (3 mặt: `Side 1`, `Center`, `Side 2`).
  - **Thuật toán `Full Round Fillet` an toàn trên OCCT 7.9.0:**
    1. Phân giải 3 mặt `(F1, Fcenter, F2)` qua `TopoRefResolver::resolveFace`.
    2. Tìm 2 cạnh giao `E1 = F1 ∩ Fcenter` và `E2 = Fcenter ∩ F2` (kiểm tồn tại và khác nhau; nếu người dùng pick sai thứ tự `Center` ở giữa, tự kiểm mặt nào kề cả 2 mặt còn lại để tự chuẩn hóa `Fcenter`!).
    3. Đo bề rộng `W` giữa `F1` và `F2` tại `E1, E2` bằng `BRepExtrema_DistShapeShape(E1, E2)` (hoặc khoảng cách pháp tuyến nếu `F1 // F2`). Yêu cầu `W > 0.1 mm`.
    4. Đặt `R_target = 0.5 * W - std::min(1e-3, 1e-4 * W)` và chạy `BRepFilletAPI_MakeFillet` trên `{E1, E2}`. Nếu OCCT gặp biên suy biến tiếp tuyến tại `eps = 1e-3`, tự thử lại 1 lần với `eps = 0.01 mm` (vệt phẳng dư `0.01 mm` nhỏ hơn 10× mạch cắt laser!). Sau đó chạy `ShapeUpgrade_UnifySameDomain` (nếu valid) + `BRepCheck_Analyzer` + kiểm thể tích dương!
  - Lưu/nạp `filletMode`, `fullRoundFaceRefs` trong `ProjectSerializerV2AdvancedCodec.cpp` & `FeatureDefsEdgeAndHole.cpp` (v2 cũ mặc định `ConstantRadius`).
- **Layer 3 & 4 (`FilletChamferTool`, `SolidDirectPickB3Ops`):**
  - Card Fillet thêm `filletMode` (`Constant Radius` | `Full Round`), Selection Chips xóa từng cạnh/mặt, và `Face Loop` (click mặt phẳng → nạp đủ vòng cạnh biên ngoài/trong của mặt vào danh sách cạnh!).

#### (c) `Shell` — Dọn dẹp UX & Quy ước `0 Mặt = Closed Hollow` + Tô Mặt Xóa Màu Hồng
- **Layer 3 (`SolidModifyTools.cpp` — `ShellTool`):**
  - **Loại bỏ khỏi Card:** bỏ ô số nguyên thô `Open Face (-1 Auto)` (`openFaceIndex`) và checkbox thừa `Hollow Cavity (0 Open Faces)` (`W3-M06`).
  - **Quy ước nhất quán 100% SolidWorks/Fusion:**
    - PickSlot `Faces to Remove (0 = Closed Hollow)` kèm Selection Chips (`Face #1`, `Face #4`).
    - Nếu `m_openFaceIndices.empty()` → đặt `feat->setHollowCavity(true)` (tạo khoang rỗng kín, **KHÔNG bao giờ âm thầm xóa mặt trên cùng**!), Live Metric hiển thị rõ `"Closed Hollow Cavity (0 faces removed) — click any face to open"`.
    - Nếu `>= 1` mặt được chọn → `feat->setHollowCavity(false)` + truyền `openFaceRefs`/`openFaceIndices`.
    - Giữ hỗ trợ `onPropertyChanged("openFaceIndex", ...)` ở tầng lập trình (ẩn khỏi UI schema) để không làm gãy bất kỳ unit test cũ nào gọi thẳng API tool!
- **Layer 4 (`SolidFeaturePreviewOverlay` + `SolidDirectPickB3Ops`):**
  - Tô tất cả các mặt đang nằm trong `ShellTool::selectedFaceIndices()` bằng **màu hồng/magenta bán trong suốt (`#EC4899`, opacity `0.45`)** ngay trên viewport để người dùng thấy rõ mặt nào sắp bị bỏ!

#### (d) `Offset Face` — Mở khóa `GeomAbs_Cylinder` Radial Offset + Multi-Face + Sửa Mũi tên `⇄ Flip`
- **Layer 2 (`OffsetFaceFeature.{h,cpp}` + NEW `OffsetFaceCylinderOps.{h,cpp}`):**
  - Hỗ trợ **Multi-Face**: thêm `std::vector<TopoRef> m_extraFaceRefs;` (giữ nguyên `m_faceRef` & `m_faceIndex` cho tương thích ngược v2).
  - **Quy ước dấu rõ ràng & thống nhất:** `+offsetMm` = đẩy theo pháp tuyến vật liệu hướng ra ngoài (mặt phẳng lồi ra, trục lồi **tăng Ø**, lỗ trong **thu nhỏ Ø**); `-offsetMm` = kéo lùi vào trong vật liệu (mặt phẳng lõm vào, trục lồi **giảm Ø**, lỗ trong **phóng to Ø**). Live metric in rõ trực quan cả `Ø_old → Ø_new` để kỹ sư kiểm chứng ngay bằng mắt!
  - **Thuật toán `OffsetFaceCylinderOps::offsetCylindricalFace(shape, face, offsetMm)` (0% VTK, thuần OCCT 7.9.0):**
    1. Kiểm `BRepAdaptor_Surface surf(face)` có `GetType() == GeomAbs_Cylinder`; trích `gp_Cylinder cyl`, trục `ax`, bán kính `R_old = cyl.Radius()`.
    2. Xác định **Lỗ trong (`isInternalHole`) vs Trụ lồi ngoài (`!isInternalHole`)**: lấy 1 điểm `(uMid, vMid)` trên mặt, tính pháp tuyến hướng ra ngoài vật liệu `n_out` (tôn trọng `face.Orientation() == TopAbs_REVERSED`), tính vector hướng tâm `r_vec = (P - proj(P, ax)).normalized()`: nếu `n_out · r_vec < 0` ⇒ **Lỗ trong**, ngược lại ⇒ **Trụ lồi ngoài**.
    3. Tính bán kính mới: `R_new = isInternalHole ? (R_old - offsetMm) : (R_old + offsetMm)`. Kiểm cứng `R_new >= 0.1 mm` (nếu vi phạm báo lỗi tường minh `"Target cylinder radius %1 mm is below minimum 0.1 mm"`).
    4. Xác định khoảng dọc trục `[vMin, vMax]` của mặt trụ và kiểm tra 2 đầu có mở ra biên khối không (để xử lý chính xác cả **lỗ xuyên suốt** lẫn **lỗ mù / bậc counterbore**):
       - **Lỗ phóng to (`isInternalHole && R_new > R_old`):** dựng trụ đồng trục `BRepPrimAPI_MakeCylinder(axAtZ0, R_new, spanH)` (dư `1.0 mm` ở đầu mở ra không khí, giữ sát ở đáy lỗ mù!) → `BRepAlgoAPI_Cut(shape, cylTool)`.
       - **Lỗ thu nhỏ (`isInternalHole && R_new < R_old`):** dựng ống lót đồng trục `(R_old + 0.05) \ R_new` trong đúng khoảng `[vMin, vMax]` → `BRepAlgoAPI_Fuse(shape, sleeve)` → `ShapeUpgrade_UnifySameDomain`.
       - **Trụ lồi tăng Ø (`!isInternalHole && R_new > R_old`):** dựng trụ `(R_new, [vMin, vMax])` → `BRepAlgoAPI_Fuse` + `UnifySameDomain`.
       - **Trụ lồi giảm Ø (`!isInternalHole && R_new < R_old`):** dựng ống dao cắt `(R_old + 1.0) \ R_new` trên `[vMin - openMargin, vMax + openMargin]` → `BRepAlgoAPI_Cut`.
    5. Xác minh `BRepCheck_Analyzer` + thể tích dương + lan truyền `FeatureShapeHistory`. Hoạt động tin cậy trên **cả khối dựng mới lẫn khối STEP import (`ImportedBodyFeature`)**!
- **Layer 3 & 4 (`OffsetFaceTool.{h,cpp}` — tách từ `SolidModifyTools.cpp`, `SolidPreviewAndFlipArrow.cpp`):**
  - Ẩn ô `Face Index: 0` khỏi Card, thay bằng **PickSlot `Faces to Offset` + Selection Chips** (`Planar #2`, `Hole Ø10.0 → Ø12.0`).
  - Sửa `SolidPreviewAndFlipArrow.cpp:254-265`: đặt mũi tên `⇄ Flip` tại **tâm mặt thực tế đang chọn** theo đúng **pháp tuyến hướng ra ngoài của mặt đó** (với mặt trụ: đặt trên thành trụ theo hướng bán kính!), xóa hẳn vị trí cứng `bbox top-center +Z`.

#### (e) `Move / Copy Body` — `3D Triad Gizmo` Trực quan + `[✓] Copy Body (N copies)` + `Point-to-Point` & `Mate Align`
- **Layer 2 (`TransformBodyFeature.{h,cpp}` + `PartDocumentBodies.cpp`):**
  - Thêm:
    - `bool m_createCopy = false;`, `int m_copyCount = 1;` (giới hạn `[1, 64]`), `std::vector<TopoDS_Shape> m_resultBodies;`
    - `bool m_pointToPointEnabled = false;`, `Geometry::Point3 m_fromPoint`, `Geometry::Point3 m_toPoint` (khi bật, phép tịnh tiến = `m_toPoint - m_fromPoint`).
    - `bool m_alignFlipNormal = true;` (khi Face-to-Face Mate: `true` = úp mặt đối diện anti-parallel như lắp pát, `false` = đồng phẳng cùng chiều pháp tuyến!).
  - Trong `TransformBodyFeature::execute()`: tính `gp_Trsf stepTrsf`; nếu `!m_createCopy` trả 1 shape như cũ; nếu `m_createCopy` lặp `k = 1..m_copyCount` áp dụng `stepTrsf^k` (dùng phép nhân ma trận `accTrsf.Multiply(stepTrsf)`) để tạo `m_copyCount` khối bản sao độc lập.
  - Trong `PartDocumentBodies.cpp`: chỉ `consumed.insert(targetBody->id())` khi `!xform->createCopy()`; khi `createCopy == true`, giữ nguyên `targetBody` Active và đăng ký từng khối trong `xform->resultBodies()` thành các Active Body độc lập trong `PartBodyRegistry`!
  - Lưu/nạp `createCopy`, `copyCount`, `pointToPointEnabled`, `fromPoint`, `toPoint`, `alignFlipNormal` trong `ProjectSerializerV2B3ExtCodec` & `FeatureDefsModifyAndBody.cpp` (mặc định cũ `false, 1, false` → tương thích ngược 100%).
- **Layer 3 (`MoveCopyBodyTool.{h,cpp}` — tách từ `SolidPatternTransformTools.cpp`):**
  - Đổi nhãn hiển thị thành **`Move / Copy Body`**.
  - Card 2 Tab gọn (`Translate / Rotate` | `Align & Copy`):
    - Tab 1: `mode` (`Free Drag / XYZ` | `Point-to-Point` | `Face Mate Align`), PickSlot `Body to Move/Copy`, 6 ô `Move X/Y/Z (mm)` & `Rotate X/Y/Z (deg)` (hoặc 2 PickSlot `From Point / To Point` hoặc `From Face / To Face` + `Flip Mate Normal` tùy mode!), `createCopy` (`[✓] Copy Body`), `copyCount` (`Copies: 1..64` chỉ hiện khi `createCopy == true`), Live Metric Banner.
- **Layer 4 (`MoveBodyTriadGizmo.{h,cpp}` — NEW `<= 360` dòng):**
  - Hiển thị ngay tại trọng tâm khối (hoặc custom pivot) khi `MoveCopyBodyTool` kích hoạt ở chế độ `Free Drag / XYZ`:
    - 3 trục tịnh tiến RGB (`X` Đỏ, `Y` Xanh lá, `Z` Xanh dương) có đầu mũi tên hình nón.
    - 3 vòng cung xoay (`RX` Đỏ, `RY` Xanh lá, `RZ` Xanh dương) bán kính tự động theo kích thước bounding box khối (`0.45 * diag`, giới hạn `[28, 95] mm`).
    - Hạt cầu Pivot ở giữa (giữ `Alt + Drag` hoặc click nút Pivot để dời tâm xoay sang một đỉnh/cạnh bất kỳ!).
  - Cài `eventFilter` trên `VTKViewerWidget`: hover đổi màu vàng sáng, nhấn giữ chuột trái kéo dọc trục (snap `1.0 mm`, giữ `Shift` snap `0.1 mm`) hoặc xoay theo cung (snap `5°`, giữ `Shift` snap `1°`), cập nhật 2 chiều tức thì với Card và bản preview bán trong suốt! Tự động dọn sạch toàn bộ actor khi Commit hoặc Cancel.

#### (f) Per-Body `Mass Properties` (`MassPropertiesSelectionOps.{h,cpp}` + `CadEvaluateAndSketchPlaneController.cpp`)
- Bổ sung vào Card `Mass Properties`:
  - `PickSlotField("selectedBodies", "Bodies (Empty = All Active)", 0U, 0, 32, false)` kèm Selection Chips (`Bracket_1`, `Tube #2`).
- Khi Card `Mass Properties` đang mở, click vào bất kỳ B-Rep Body hoặc Tube Member trên viewport sẽ **toggle** khối đó vào tập `m_selectedMassBodyIds` / `m_selectedMassTubeIds`:
  - Tập chọn rỗng → gọi `MassPropertiesCalculator::computeForDocument(...)` (tính toàn bộ Active Bodies + Tubes như hiện tại).
  - Tập chọn `>= 1` khối → gọi **`MassPropertiesCalculator::computeForShapes(selectedShapes, m_customDensityGCm3)`** (hàm đã có sẵn trong Layer 2!), di chuyển chấm đỏ `COM` tới đúng trọng tâm của khối/nhóm khối đang chọn, và ghi rõ phạm vi trong banner + báo cáo Clipboard!

---

## Phần 3 — Ma trận Edge-Cases OCCT / B-Rep & Tương thích Ngược

| # | Hạng mục | Tình huống biên (Edge-Case) | Cơ chế xử lý & Phòng thủ OCCT 7.9.0 | Kiểm thử xác nhận |
|---|---|---|---|---|
| **E1** | `B3-01` Combine | Chọn cùng 1 body cho cả Main và Tool, hoặc 2 body không chạm nhau trong `Common` | Chặn ngay ở `validate()` khi `toolId == mainId`; trong `Common`, nếu thể tích giao `<= 1e-6` trả `false` kèm thông báo `"Selected bodies do not intersect"` — không tạo shape rỗng làm sập viewer | `StageB3CombineBodiesTest` |
| **E2** | `B3-01` Combine | `Subtract` với `Keep Tool Bodies = ON`, sau đó sửa kích thước Tool Body hoặc Undo | Dùng `SetNonDestructive(Standard_True)` trên `BRepAlgoAPI_Cut` để hình học gốc của Tool không bị biến dạng; `PartDocumentBodies` không thêm Tool vào tập `consumed`; Undo trả lại chính xác trạng thái Active Bodies ban đầu | `StageB3CombineBodiesTest` |
| **E3** | `B3-01` Combine | `Tube Saddle Cut` bằng ống từ `TubeFrameAssembly`, lưu `.tcproj`, mở lại ở phiên không có ống | Lưu song song `externalTubeMemberIds` + `externalToolBrepsZ` (nén B-Rep); khi nạp lại ưu tiên rebind hình dạng sống từ `TubeFrameAssembly` nếu khớp ID, ngược lại dùng `externalToolBrepsZ` giữ nguyên hình học saddle cut | `StageB3CombineBodiesTest` |
| **E4** | `B3-02` Measure | Đo 2 lỗ đồng tâm (1 lỗ to, 1 lỗ nhỏ) hoặc 2 trục chéo nhau (skew cylinders) | Đồng tâm: `C-to-C = 0.000 mm`, `Min Clear = |R1 - R2|`; Chéo nhau: tính khoảng cách vuông góc giữa 2 đường thẳng trục bằng tích có hướng `(p2 - p1) · (d1 × d2) / |d1 × d2|`, không chia 0 khi `|d1 × d2| < 1e-9` | `StageB3UniversalMeasureTest` |
| **E5** | `B3-02` Measure | Đo B-Rep ↔ STL khi STL chưa load, bị khóa hoặc đã xoay/dịch qua `ScanTransform` (3-2-1 Align) | Khi không có STL, B-Rep/Tube vẫn đo hoàn hảo (gỡ hẳn cổng `if (!hasRawMesh()) return`); khi có STL, luôn đổi điểm/tia qua `ScanTransform::worldRayToRaw` & `rawToWorld` để tọa độ chuẩn xác `0.001 mm` | `StageB3UniversalMeasureTest` |
| **E6** | `B3-03` Pattern | `Circular Pattern` với tâm xoay lệch khỏi `(0,0,0)` (VD trục trụ ở `(80, 40, 0)`) và `Equal Spacing` vs `Instance Spacing` | Dùng đúng `gp_Ax1(m_axisOrigin, m_axisDirection)`; phân biệt rõ `Equal Spacing` (`360°/N` khi góc = 360°, hoặc `total/(N-1)` khi `< 360°`) với `Instance Spacing` (`i * stepAngle`) | `StageB3PatternMirrorTest` |
| **E7** | `B3-03` Mirror | `Mirror` khối hoặc dao cắt (`CutExtrude`/`HoleWizard`) làm đảo định hướng (`det = -1`) gây lỗi Boolean ngược | `safeTransformShape()` kiểm `signedVolume(mirrored) < 0` → `Reverse()` + `ShapeFix_Solid` + `BRepCheck_Analyzer` trước khi `Cut`/`Fuse` | `StageB3PatternMirrorTest` |
| **E8** | `B3-03` Pattern | `Feature Pattern` lỗ rơi ra ngoài biên pát (1 bản không cắt trúng vật liệu) hoặc có `Instances to Skip` | Lỗ nằm trong `m_skippedIndices` bị bỏ qua trước khi tạo dao; nếu 1 bản nằm ngoài vật liệu nhưng có `>= 1` bản cắt trúng, vẫn hoàn tất hợp lệ kèm cảnh báo nhẹ thay vì crash | `StageB3PatternMirrorTest` |
| **E9** | `B3-04` Chamfer | `Distance × Angle` với góc tiệm cận `0°` hoặc `90°`, hoặc `D` vượt chiều rộng mặt kề | Kẹp góc an toàn `[1.0°, 89.0°]` trước khi đổi sang radian cho `AddDA(D, rad, E, F)`; kiểm `BRepCheck_Analyzer` + thể tích dương, báo rõ lỗi nếu `D * tan(angle)` ăn thủng mặt đối diện | `StageB3ChamferFilletTest` |
| **E10** | `B3-04` Fillet | `Full Round Fillet` trên tai pát có độ dày `W` khiến mặt giữa biến mất (tangent vanishing) | Dùng `R = 0.5*W - min(1e-3, 1e-4*W)`, fallback `0.5*W - 0.01 mm` + `ShapeUpgrade_UnifySameDomain` + xác minh `BRepCheck_Analyzer` | `StageB3ChamferFilletTest` |
| **E11** | `B3-04` Offset | `Offset Face` mặt trụ lỗ mù / lỗ xuyên thu nhỏ về `R <= 0` hoặc mở rộng ăn thủng biên ngoài khối | Chặn cứng `R_new >= 0.1 mm` trước khi dựng OCCT; với lỗ mù chỉ kéo dài dao cắt qua đầu mở, giữ nguyên đáy lỗ mù; kiểm `BRepCheck_Analyzer` + thể tích dương | `StageB3ShellOffsetTest` |
| **E12** | `B3-04` Shell | File `.tcproj v2` cũ lưu `ShellFeature(hollowCavity=false, openFaceIndices={})` vs UI mới `0 faces = Closed Hollow` | `ShellTool` mới luôn truyền `hollowCavity=true` khi `0` mặt được pick; `ShellFeature::recompute()` giữ nguyên nhánh legacy auto-top khi nạp v2 cũ không có `hollowCavity=true` để `104/104` test cũ giữ nguyên 100% | `StageB3ShellOffsetTest` |
| **E13** | `B3-04` Move/Copy | Kéo `MoveBodyTriadGizmo` quá nhanh rồi bấm `Esc` / `✕` hoặc đóng lệnh | Toàn bộ phép kéo chỉ cập nhật trạng thái tạm trong `MoveCopyBodyTool` & `SolidFeaturePreviewOverlay`, chưa ghi vào `PartDocument`; bấm `Esc`/`✕` dọn sạch actor gizmo & khôi phục khối gốc tức thì | `StageB3MoveCopyMassTest` |
| **E14** | Toàn cục | Tương thích ngược `104/104` CTest hiện hữu & `FeatureRegistry::allDefinitions().size() == 17` | Không thêm `IFeature` mới vào `FeatureRegistry` (tái dùng 7 feature hiện có); mọi trường JSON mới đều có giá trị mặc định khớp v2 cũ | Full Release `ctest` (`110/110`+) |

---

## Phần 4 — Lộ trình 6 Lát cắt Dọc TDD (`B3-S1..B3-S6`) & Cổng Nghiệm thu `G-B3`

> Chia làm **2 Đợt rõ ràng**: **Đợt 1 (P0: `B3-S1..B3-S3`)** giải quyết trọn bộ 3 năng lực cốt lõi Multi-Body Combine, Universal Measure 3D và Pattern/Mirror 3D; **Đợt 2 (P1: `B3-S4..B3-S6`)** hoàn thiện bộ 3D Modify (Chamfer, Fillet, Shell, Offset Cylinder, Move/Copy Triad, Per-Body Mass) và khép Cổng nghiệm thu sống **`G-B3`**.
> Mỗi lát cắt đều tuân thủ **RED → GREEN → REFACTOR** với CTest độc lập + `check_guardrails.ps1` xanh 100%.

### ĐỢT 1 (P0 — Multi-Body Combine, Universal Measure 3D & Pattern/Mirror 3D): `B3-S1..B3-S3`

#### Lát cắt `B3-S1` (`B3-01` P0): `Combine Bodies` (`Add / Subtract / Common` + `Keep Tool Bodies` + `Tube Saddle Cut`)
- **Phạm vi file:**
  - Layer 2: `BooleanFeature.{h,cpp}`, `PartDocumentBodies.cpp`, `FeatureDefsEdgeAndHole.cpp`, `ProjectSerializerV2FeatureCodec.cpp` (`+8` dòng), `ProjectSerializerV2B3ExtCodec.{h,cpp}` [NEW].
  - Layer 3: `CombineBodiesTool.{h,cpp}` [NEW].
  - Layer 4: `ModernRibbonSpecs.cpp`, `StageB3SolidToolsRegistration.{h,cpp}` [NEW], `StageB3ModifyMeasureWiring.{h,cpp}` [NEW], `SolidDirectPickB3Ops.{h,cpp}` [NEW], `StageB2SolidDatumWiring.cpp` (`+2` dòng), `SolidToolController.cpp` (`+4` dòng), `ParametricFeatureEditOps.cpp`.
- **Unit Test mới (`StageB3CombineBodiesTest`):**
  1. `Add (Union)` 2 khối giao nhau → 1 khối thống nhất, thể tích `< V1 + V2`, `BRepCheck_Analyzer` pass.
  2. `Subtract (Cut)` 1 Main Body trừ 2 Tool Bodies đồng thời với `keepToolBodies = false` (chỉ còn 1 Active Body) vs `keepToolBodies = true` (còn `1 + 2 = 3` Active Bodies, Tool gốc nguyên vẹn).
  3. `Common (Intersection)` 2 khối giao nhau (trả đúng vùng giao) & 2 khối rời nhau (báo lỗi tường minh, không crash).
  4. `Tube Saddle Cut`: Main Bracket trừ ống trụ ngoài (`externalToolShapes` + `externalTubeMemberIds`) → tạo rãnh yên ngựa chính xác, thể tích giảm đúng thể tích giao ống, lưu/nạp `.tcproj` round-trip giữ nguyên hình học.
  5. `Undo/Redo` & `Edit Feature` chuyển `Subtract → Add` và bật/tắt `Keep Tool Bodies`.

#### Lát cắt `B3-S2` (`B3-02` P0): `Universal Measure 3D` (B-Rep ↔ Tube ↔ STL) + 3D `ΔX/ΔY/ΔZ` Overlay + `Onshape Instant Measure`
- **Phạm vi file:**
  - Layer 2: `UniversalMeasureEngine.{h,cpp}` [NEW].
  - Layer 4: `UniversalMeasureController.{h,cpp}` [NEW], `UniversalMeasureOverlay.{h,cpp}` [NEW], `StageB3ModifyMeasureWiring.cpp`, `MainWindowWorkbenchWiring.cpp` (`-3` dòng), `SolidFaceSketchCoordinator.cpp` (`+6` dòng).
- **Unit Test mới (`StageB3UniversalMeasureTest`):**
  1. Đo đơn thực thể trên B-Rep (không có STL!): chiều dài cạnh thẳng (`60.000 ± 1e-4 mm`), đường kính lỗ tròn (`Ø11.000 mm`), diện tích mặt phẳng (`2400.0 mm²`).
  2. Đo cặp B-Rep ↔ B-Rep: khoảng cách 2 mặt phẳng song song (độ dày tấm `6.000 mm`), góc 2 mặt phẳng (`90.00°`, `45.00°`), 2 lỗ trụ song song (`Center-to-Center`, `Min Clearance`, `Max Extent` khớp giải tích `<= 1e-3 mm`), `ΔX / ΔY / ΔZ` đúng dấu.
  3. Đo cặp B-Rep ↔ Tube Member (hình trụ nghiêng) & B-Rep ↔ điểm STL đã biến đổi `ScanTransform` (sai số `<= 1e-3 mm`).
  4. Kiểm chứng định dạng `formatStatusBarSummary()` không rỗng và cập nhật trực tiếp lên `EngineeringStatusBarV2::setInstantMeasureText()`.

#### Lát cắt `B3-S3` (`B3-03` P0): Sửa `Circular Pattern` Tâm Lệch + Pick Trục/Cạnh + `Direction 2` + `Skip` + Tách `Mirror 3D` + `Scope: [Bodies | Features]`
- **Phạm vi file:**
  - Layer 2: `Pattern3DFeature.{h,cpp}`, `FeaturePatternOps.{h,cpp}` [NEW], `PartDocumentBodies.cpp`, `FeatureDefsModifyAndBody.cpp`, `ProjectSerializerV2B3ExtCodec.cpp`.
  - Layer 3: `SolidPatternTransformTools.{h,cpp}` (tách gọn còn `Pattern3DTool`), `Mirror3DTool.{h,cpp}` [NEW].
  - Layer 4: `ModernRibbonSpecs.cpp`, `SolidDirectPickB3Ops.cpp`, `SolidFeaturePreviewOverlay.cpp`, `StageB3SolidToolsRegistration.cpp`, `StageB3ModifyMeasureWiring.cpp`.
- **Unit Test mới (`StageB3PatternMirrorTest`):**
  1. `Circular Pattern` với tâm trục lệch `(80, 40, 0)` (không còn `(0,0,0)`!): kiểm tọa độ trọng tâm 4 bản xoay quanh `(80, 40, 0)` chính xác `<= 1e-3 mm`, cả `Equal Spacing` (`360°/4 = 90°`) lẫn `Instance Spacing` (`30°`).
  2. `Linear Pattern` 2D (`Direction 1 × Direction 2 = 3 × 2`) kèm `Instances to Skip = {2, 4}` → ra đúng `4` bản (`6 - 2`), tọa độ đúng lưới.
  3. `Mirror 3D` (`Mirror3DTool` không chứa trường `Count` trong `PropertySchema`!): gương khối bất đối xứng qua mặt phẳng tùy chọn → kiểm `signedVolume > 0`, `BRepCheck_Analyzer` pass, cả `Merge=true` và `Merge=false`.
  4. `PatternScope::Features`: Pattern tròn 4 lỗ `HoleWizardFeature` và Linear Pattern 3 rãnh `CutExtrudeFeature` + Mirror 1 lỗ trên cùng 1 khối pát → 1 khối duy nhất, thể tích giảm đúng `N × V_hole`, lưu/nạp `.tcproj` round-trip giữ nguyên toàn bộ!

---

### ĐỢT 2 (P1 — Hoàn thiện 3D Modify & Cổng Nghiệm thu `G-B3`): `B3-S4..B3-S6`

#### Lát cắt `B3-S4` (`B3-04a/b` P1): `Chamfer` (`Angle × Dist` + Sửa `⇄ Flip`) & `Fillet` (`Full Round` + `Face Loop` + Selection Chips)
- **Phạm vi file:**
  - Layer 2: `ChamferFeature.{h,cpp}`, `FilletFeature.{h,cpp}`, `FeatureDefsEdgeAndHole.cpp`, `ProjectSerializerV2AdvancedCodec.cpp`.
  - Layer 3: `FilletChamferTool.{h,cpp}`.
  - Layer 4: `SolidPreviewAndFlipArrow.cpp`, `SolidDirectPickB3Ops.cpp`, `SolidDirectPickExtended.cpp` (`+6` dòng), `StageB3SolidToolsRegistration.cpp`.
- **Unit Test mới (`StageB3ChamferFilletTest`):**
  1. `Chamfer Angle × Distance` (`D = 4 mm, α = 30°`): kiểm thể tích mất đi khớp chính xác tam giác vát `0.5 * D * (D * tan(30°)) * L` (sai số `< 0.5%`), kiểm `Flip D1/D2` đảo đúng cạnh dài/ngắn & `computeSetbackArrow` chỉ vào đúng mặt D1 (không phải `(1,1,1)`!).
  2. `Fillet Face Loop`: chọn 1 mặt phẳng hộp → tự động thu đủ 4 cạnh biên và bo tròn hợp lệ.
  3. `Full Round Fillet` trên 3 mặt kề `(Side1, Center, Side2)` của tai pát dày `10 mm` → tạo cung bán nguyệt `R ≈ 5 mm`, `BRepCheck_Analyzer` pass, lưu/nạp `.tcproj` round-trip chuẩn.
  4. Selection Chips: xóa 1 cạnh khỏi danh sách 3 cạnh đã chọn → còn đúng 2 cạnh được bo/vát.

#### Lát cắt `B3-S5` (`B3-04c/d` P1): `Shell` (Dọn Card + `0 Mặt = Closed Hollow` + Tô Hồng) & `Offset Face` (Cylinder Radial + Multi-Face + Sửa `⇄ Flip`)
- **Phạm vi file:**
  - Layer 2: `OffsetFaceFeature.{h,cpp}`, `OffsetFaceCylinderOps.{h,cpp}` [NEW], `ShellFeature.{h,cpp}`, `FeatureDefsModifyAndBody.cpp`, `ProjectSerializerV2ModifyCodec.cpp`.
  - Layer 3: `SolidModifyTools.{h,cpp}` (dọn `ShellTool`), `OffsetFaceTool.{h,cpp}` [NEW — tách khỏi `SolidModifyTools.cpp`].
  - Layer 4: `SolidPreviewAndFlipArrow.cpp`, `SolidFeaturePreviewOverlay.cpp`, `SolidDirectPickB3Ops.cpp`, `StageB3SolidToolsRegistration.cpp`.
- **Unit Test mới (`StageB3ShellOffsetTest`):**
  1. `ShellTool` schema **không còn** `openFaceIndex` & `hollowCavity`; với `0` mặt được pick, commit ra khoang rỗng kín (`isHollowCavity() == true`, 6 mặt ngoài nguyên vẹn, thể tích giảm đúng `(L-2t)(W-2t)(H-2t)`); với `1` mặt trên được pick, mở đúng mặt trên.
  2. `Offset Face` mặt trụ **Lỗ xuyên suốt (`Ø10 → Ø14 mm`)** và **Lỗ mù (`Ø10 → Ø12 mm`, giữ nguyên độ sâu đáy)** và **Trụ lồi ngoài (`Ø20 → Ø24 mm`)**: kiểm đúng bán kính mới trên mặt trụ sau `recompute()` (`±1e-3 mm`), hoạt động trên cả `ImportedBodyFeature`!
  3. `Offset Face` **Multi-Face** (chọn 2 mặt phẳng vuông góc cùng lúc, offset `+3 mm`): thể tích tăng khớp giải tích `(L+3)(W+3)H`.
  4. Chặn biên `R_new < 0.1 mm` trả lỗi sạch; lưu/nạp `.tcproj` round-trip & tương thích ngược `.tcproj v2` cũ.

#### Lát cắt `B3-S6` (`B3-04e/f` P1 & Gate `G-B3`): `Move / Copy Body` (`3D Triad Gizmo` + `Copy N` + `Pt-to-Pt / Mate Align`) + Per-Body `Mass Properties` + Nghiệm thu Sống `G-B3`
- **Phạm vi file:**
  - Layer 2: `TransformBodyFeature.{h,cpp}`, `PartDocumentBodies.cpp`, `FeatureDefsModifyAndBody.cpp`, `ProjectSerializerV2B3ExtCodec.cpp`.
  - Layer 3: `MoveCopyBodyTool.{h,cpp}` [NEW — tách khỏi `SolidPatternTransformTools.cpp`].
  - Layer 4: `MoveBodyTriadGizmo.{h,cpp}` [NEW], `MassPropertiesSelectionOps.{h,cpp}` [NEW], `CadEvaluateAndSketchPlaneController.cpp` (giảm xuống `~505` dòng), `SolidDirectPickB3Ops.cpp`, `StageB3ModifyMeasureWiring.cpp`.
- **Unit Test mới (`StageB3MoveCopyMassTest`):**
  1. `Move / Copy Body` với `createCopy = true, copyCount = 3, dx = 40 mm` → `PartBodyRegistry` có đúng `1 + 3 = 4` Active Bodies độc lập tại tọa độ `X, X+40, X+80, X+120`, Undo trả về `1` body.
  2. `Point-to-Point` & `Face Mate Align` (`alignFlipNormal = true` vs `false`): kiểm vị trí và pháp tuyến mặt sau ghép khớp `<= 1e-4 mm`.
  3. `Per-Body Mass Properties`: trong document có 2 khối (khối A = 100×50×10, khối B = 40×40×10), chọn riêng khối A cho ra khối lượng & `COM` riêng của khối A (không cộng dồn khối B); bỏ chọn (rỗng) tính lại tổng A + B.
- **Xác minh toàn diện trước khi mở Gate `G-B3`:**
  - Build `Release` sạch 0 warning mới; chạy full `ctest -C Release --output-on-failure` (**`110/110` PASS**, 0 regression); chạy `check_guardrails.ps1` (**`0` violations, `MainWindow.cpp == 380`**).

#### Kịch bản Nghiệm thu Sống Cổng `G-B3` (Computer Use trên `TubeCAD.exe` — `1366×768`, cả `Photo Booth` & `Dark Sky`)
Lưu toàn bộ bằng chứng ảnh tại `debug_output/stage-b-3/g-b3-live/G-B3-01..12.png`:
1. **`G-B3-01` (Ribbon & `Combine Bodies` — Subtract + Keep Tool Bodies):** Mở `TubeCAD.exe` `1366×768` (`Photo Booth`), dựng 2 khối giao nhau, mở Tab `Features -> Combine Bodies`, chọn Main + Tool, bật `[✓] Keep Tool Bodies`, chụp preview & sau Commit (Browser hiển thị đủ cả khối bị cắt lẫn Tool giữ lại).
2. **`G-B3-02` (`Combine Bodies` — Tube Saddle Cut):** Dựng 1 ống trên Tab `Tube & Weldments` đi xuyên pát, dùng `Combine Bodies (Subtract)` chọn pát làm Main và ống làm Tool → pát có rãnh yên ngựa ôm khít ống, không vỡ mặt.
3. **`G-B3-03` (`Universal Measure 3D` — B-Rep không có STL):** Chuyển Tab `Evaluate & Export -> Measure 3D` (hoặc phím `M`), click 2 lỗ / 2 mặt phẳng B-Rep → hiện rõ đường đo + `ΔX (Đỏ) / ΔY (Xanh lá) / ΔZ (Xanh dương)` + nhãn nổi + `Center-to-Center / Min Clear / Angle` mà **không hề đòi nạp STL**!
4. **`G-B3-04` (`Onshape Instant Measure` trên Status Bar):** Đóng Measure Tool (về chế độ rảnh), click 1 cạnh / mặt trụ B-Rep → góc phải `EngineeringStatusBarV2` hiện tức thì `L = ... mm` / `Ø ... mm`; `Ctrl+Click` cạnh thứ 2 hiện `Dist + ΔXYZ`.
5. **`G-B3-05` (`Circular Pattern` tâm lệch + `Skip`):** Mở `Pattern 3D -> Circular`, pick mặt trụ lệch tâm `(≠ 0,0,0)` → preview xoay quanh đúng trục trụ đó, click 1 chấm skip trên 3D để bỏ qua bản đó.
6. **`G-B3-06` (`Mirror 3D` tách riêng + `Feature Pattern`):** Mở lệnh `Mirror 3D` riêng — xác nhận Card gọn đẹp, **không có trường `Count` thừa**; thử `Scope: Features` nhân bản lỗ `Hole Wizard` lên pát.
7. **`G-B3-07` (`Chamfer` `Angle × Dist` + `⇄ Flip` đúng chỗ):** Chọn cạnh hộp, chuyển sang `Dist × Angle (4 mm × 30°)` → mũi tên `⇄ Flip` nằm đúng trên mặt D1 của cạnh đang chọn; bấm `⇄` đổi chiều vát tức thì.
8. **`G-B3-08` (`Fillet` `Face Loop` & `Full Round` + Selection Chips):** Thử bấm Chip `✕` xóa 1 cạnh và thử `Full Round` 3 mặt kề nhau.
9. **`G-B3-09` (`Shell` 0-Face Closed Hollow + Tô mặt xóa màu hồng):** Mở `Shell` — xác nhận không còn ô `Open Face (-1 Auto)`; click mặt trên thấy mặt được tô **hồng/magenta** + Chip `Face #...`.
10. **`G-B3-10` (`Offset Face` Cylinder Radial Offset):** Click thành lỗ trụ trên pát, kéo/nhập `-2 mm` → đường kính lỗ phóng to trực quan (`Ø10 → Ø14 mm`), mũi tên `⇄ Flip` đặt đúng trên mặt đang chọn.
11. **`G-B3-11` (`Move / Copy Body` `3D Triad Gizmo` + `Copy = 2`):** Mở `Move / Copy Body` thấy rõ `3D Triad` RGB (3 mũi tên + 3 vòng xoay) tại tâm khối, kéo trục X trực tiếp trên canvas, bật `[✓] Copy Body (2)` → ra 3 khối độc lập.
12. **`G-B3-12` (Per-Body `Mass Properties` + `Dark Sky` theme + Save/Reopen `.tcproj`):** Mở `Mass Properties`, click chọn riêng 1 khối → COM nhảy về đúng khối đó và khối lượng chỉ tính riêng khối đó; đổi theme sang **`Dark Sky`** chụp kiểm tra tương phản 3D Measure Overlay / Triad / Card; lưu `.tcproj`, mở lại xác nhận toàn bộ kết quả bảo toàn, sau đó đóng `TubeCAD.exe` sạch sẽ!

---

## Phần 5 — 5 Quyết định Thiết kế Then chốt Cần Chốt Trước Khi Mở Khóa Triển khai Code

| ID | Vấn đề cần chốt | Phương án Khuyến nghị (`Recommended`) | Phương án thay thế |
|---|---|---|---|
| **D1** | **Persistence của `Combine Bodies` khi cắt ống (`Tube Saddle Cut`)** | **Lưu kép (`TubeMemberId` + `externalToolBrepsZ` fallback):** khi mở lại `.tcproj`, nếu `TubeFrameAssembly` có ống khớp ID thì tự động liên kết động theo hình ống mới nhất; nếu mở file phần Part độc lập thì dùng `externalToolBrepsZ` để hình rãnh yên ngựa không bao giờ bị mất. | Chỉ lưu snapshot tĩnh `externalToolBrepsZ` (đơn giản hơn nhưng đổi đường kính ống sau này sẽ không tự cập nhật rãnh saddle). |
| **D2** | **Định tuyến `Universal Measure 3D` & `Onshape Instant Measure`** | **Thống nhất ngay vào lệnh `scan.measure` (`Measure 3D`, phím `M`)** để Ribbon `Evaluate & Export` + nút HUD + phím tắt không bị nhân đôi 2 công cụ đo; đồng thời bật sẵn **Instant Measure** trên `EngineeringStatusBarV2` khi click thường / `Ctrl+Click` ở chế độ rảnh (không ảnh hưởng `Sketch` hay bất kỳ lệnh nào đang mở). | Giữ riêng `scan.measure` cũ cho STL và thêm nút thứ 2 `eval.measure_3d` (gây trùng lặp UX và tốn diện tích Ribbon ở `1366×768`). |
| **D3** | **Phạm vi loại Seed Feature hỗ trợ trong `Pattern / Mirror Scope: Features`** | **Hỗ trợ 6 feature cốt lõi tạo hình cơ khí:** `HoleWizardFeature`, `CutExtrudeFeature`, `CutRevolveFeature`, `ExtrudeFeature` (Boss), `RevolveFeature`, `RibFeature`, và `FilletFeature` / `ChamferFeature` (qua tái phân giải cạnh biến đổi); báo lỗi rõ ràng hướng dẫn dùng `Scope: Bodies` cho các feature toàn khối (`Shell`, `SplitBody`, `ImportedBody`). | Chỉ hỗ trợ `HoleWizard` & `CutExtrude` (nhanh hơn nhưng thiếu trường hợp phổ biến là pattern tai pát `Extrude` / gân `Rib`). |
| **D4** | **Quy ước `0 mặt chọn` trong `ShellTool`** | **Chuẩn SolidWorks/Fusion: `0` mặt được chọn = `Closed Hollow Cavity` (rỗng kín, KHÔNG tự xóa mặt trên)** kèm banner hướng dẫn *"Click faces to remove (0 = Closed Hollow)"*, gỡ bỏ hoàn toàn ô `Open Face (-1 Auto)` khỏi UI; vẫn giữ nhánh auto-top bên trong `ShellFeature::recompute()` **chỉ** khi nạp `.tcproj v2` cũ không có cờ `hollowCavity` để bảo toàn 100% tương thích ngược. | Giữ checkbox `Hollow Cavity` riêng biệt và bắt buộc người dùng phải tick thủ công khi không chọn mặt (như audit `W3-M06` đã chỉ ra là gây thừa và dễ nhầm). |
| **D5** | **Nhịp triển khai Đợt 1 (P0) & Đợt 2 (P1)** | **Chạy xuyên suốt cả Đợt 1 (`B3-S1..B3-S3`) + Đợt 2 (`B3-S4..B3-S6`) tới khi hoàn tất full Release CTest (`110+` tests), Guardrails `0` lỗi và nghiệm thu sống `G-B3` trên `TubeCAD.exe`** (giống nhịp Stage B-2 đã thành công trọn vẹn). | Tạm dừng báo cáo sau Đợt 1 (`B3-S1..B3-S3`) để kiểm tra trước khi sang Đợt 2 (`B3-S4..B3-S6`). |
