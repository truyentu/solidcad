# Kế hoạch Kỹ thuật Chi tiết — Chặng 3 (Stage B-2): Reference Geometry B-Rep & Core 3D Create / Cut / Hole

**Trạng thái:** `COMPLETED & VERIFIED` (`B2-S1..B2-S6` + Gate `G-B2` live verified trên `TubeCAD.exe`, `104/104` Release CTest PASS, `0` guardrail violations)
**Ngày lập:** 2026-12-03
**Phạm vi:** `B2-01` .. `B2-05` & Cổng nghiệm thu `G-B2` trong [SPEC_DESKTOP_UI_V2.md](../specs/SPEC_DESKTOP_UI_V2.md) (Mục 3.2 & Mục 4)
**Tài liệu nguồn đối chiếu:**
- [UPGRADE_STATUS.md](../UPGRADE_STATUS.md) — Baseline: Stage UI-1 & Stage B-1 `CLOSED & VERIFIED` (`98/98` Release CTest PASS, `746` file C++, `0` guardrail violations, `MainWindow.cpp = 380 <= 380`, `32` ratchets).
- [SPEC_DESKTOP_UI_V2.md](../specs/SPEC_DESKTOP_UI_V2.md) — Mục 3.2 (`B2-01..B2-05`) & Mục 4 (`G-B2`).
- [SW_WAVE2_DATUM_AND_3D_CREATE_AUDIT.md](../SW_WAVE2_DATUM_AND_3D_CREATE_AUDIT.md) — Kiểm toán thực tế 10 lệnh Wave 2 (`w2-01..w2-10`).
- Tham chiếu quy ước kiến trúc & an toàn: `tubecad-architecture-guard`, `tubecad-occt-vtk-handbook`, `tubecad-feature-slice`, `industrial-domain-safety`.

---

## Mục tiêu & Nguyên tắc An toàn Cứng

1. **Giữ nguyên 0 vi phạm kiến trúc (`ArchitectureGuardrailsTest`):**
   - `src/app/MainWindow.cpp` **giữ nguyên 380 dòng (KHÔNG sửa 1 dòng nào)**.
   - `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json` **KHÔNG sửa**.
   - `src/viewer/DatumVisualizer.{h,cpp}` đang khóa sát trần ratchet (`286/286` `.h`, `949/949` `.cpp`) -> **KHÔNG chạm**; mọi overlay mặt cắt/preview datum mới đặt trong file viewer mới độc lập.
   - Mọi file mới giữ mục tiêu `<= 450` dòng `.cpp` (trần cứng `550`) và `<= 200` dòng `.h` (trần cứng `220`).
   - **Ranh giới 4 tầng bất khả xâm phạm:** Layer 1 (`TubeCAD.Geometry`, `TubeCAD.Solver`, `TubeCAD.Scan`) và Layer 2 (`TubeCAD.Model`, `TubeCAD.TubeCore`, `TubeCAD.Workspace`) **tuyệt đối không `#include` VTK / `QtWidgets` / `QtGui`**.
2. **An toàn OCCT 7.9.0 & Tính tương thích ngược 100%:**
   - Bảo toàn `TopLoc_Location` khi trích mặt/cạnh/đỉnh từ B-Rep (`BRepAdaptor_Surface(face)`, `BRepAdaptor_Curve(edge)`, `BRep_Tool::Pnt(vertex)`).
   - Mọi solid sinh mới hoặc cắt/hợp đều qua chốt kiểm `BRepCheck_Analyzer` + thể tích dương (`GProp_GProps` > `1e-3 mm³`) + kiểm tra self-intersection / apex collapse (trả lỗi cấu trúc rõ ràng thay vì crash hoặc sinh hình học hỏng).
   - Đọc 100% file `.tcproj` v2 & v3 cũ không lỗi; mọi trường mới đều có giá trị mặc định khớp hệt hành vi cũ khi vắng mặt trong JSON.
   - **Bảo toàn nguyên vẹn `98/98` CTest hiện hữu**, đặc biệt:
     - `test_web_p2_kernel_bridge.cpp:111-112` (đang assert cứng `featureSchema.featureCount == 17` — xem thiết kế `FeatureRegistry` tách kênh Datum ở Mục 2.3!).
     - `VerifierLoop.cpp:276-305` (đang coi mọi `IFeature` không có `hasShape()` là lỗi cứng `ERR_FEATURE_REBUILD_FAILED` — xem cơ chế miễn trừ có kiểm soát `isDatumFeature()` ở Mục 2.3!).
     - `test_stage0_core_foundation.cpp:217-226` (kiểm `SweepTool` cut command `featureCount == 3`, Undo về `1`).

---

## Phần 1 — Kiểm toán Ngân sách Số dòng & Kiến trúc Module 4 Tầng

### 1.1. Bảng Kiểm toán Số dòng Thực tế (Đo bằng công thức `check_guardrails.ps1`)

> Ngưỡng cứng: `.cpp <= 550`, `.h <= 220` (trừ file nằm trong `guardrails_baseline.json` chỉ được giảm, không được vượt trần baseline). File sát trần (`còn <= 30 dòng`) **BẮT BUỘC tách module cộng tác trước khi thêm logic**.

| Tầng | File hiện tại | Dòng hiện tại / Trần | Dư địa | Chiến lược Stage B-2 |
|---|---|---:|---:|---|
| L4 App | `src/app/MainWindow.cpp` | `380 / 380` | `0` | **KHÔNG SỬA** |
| L4 View | `src/viewer/DatumVisualizer.cpp` / `.h` | `949/949` · `286/286` | `0` | **KHÔNG SỬA** (ratchet khóa cứng) |
| L4 App | `src/app/MainWindowWorkbenchWiring.cpp` | `548 / 550` | `2` | **KHÔNG SỬA** — nối qua `SolidWorksInspireWiring.cpp` (`+1` dòng gọi `wireStageB2SolidAndDatum`) |
| L4 App | `src/app/Instant3DManipulatorOps.cpp` | `548 / 550` | `2` | **KHÔNG TĂNG** — chỉ sửa đúng điều kiện open-sketch tại `Instant3DAndGestureEvents.cpp` (`499/550`) |
| L2 Model | `libs/TubeCAD.Model/src/Parametric/FeatureDefsSketchBased.cpp` | `548 / 550` | `2` | **TÁCH TRƯỚC:** tách phần `Sweep / Loft / Rib` sang `FeatureDefsSweepLoftRib.cpp` (`~220` dòng) -> file gốc giảm còn `~340` dòng |
| L3 App | `libs/TubeCAD.App/tools/scan/ScanToolState.h` | `216 / 220` | `4` | **TÁCH:** struct B-Rep pick/datum mới đặt ở `DatumBRepRefTypes.h` (`<= 140` dòng) |
| L4 App | `src/app/DatumSelectionCoordinator.cpp` | `546 / 550` | `4` | **TÁCH:** ủy quyền B-Rep hit & `Ctrl+Drag` sang `DatumBRepPickController.{h,cpp}` + `CtrlDragOffsetPlaneController.{h,cpp}` |
| L4 App | `src/app/CadEvaluateAndSketchPlaneController.cpp` | `545 / 550` | `5` | **TÁCH:** chuyển toàn bộ Section View Cap + Gizmo + Face Pick sang `SectionView3DCapAndGizmo.{h,cpp}` -> file gốc giảm còn `~460` dòng |
| L4 App | `src/app/SolidWorksInspireWiring.cpp` | `545 / 550` | `5` | Thêm tối đa `2` dòng (`#include` + gọi `wireStageB2SolidAndDatum(...)`) -> `547/550` |
| L4 App | `src/app/ScanDatumController.cpp` | `543 / 550` | `7` | **TÁCH:** chuyển raycast B-Rep/Tube & đồng bộ 3 Reference Chips sang `DatumBRepPickController.{h,cpp}` -> giảm còn `~465` dòng |
| L3 App | `libs/TubeCAD.App/tools/solid/SweepLoftTools.cpp` | `539 / 550` | `11` | **TÁCH ĐÔI:** tách `LoftTool` ra `LoftTool.cpp` (`~320` dòng), giữ `SweepTool` trong `SweepLoftTools.cpp` (`~330` dòng) |
| L2 Model | `libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp` | `538 / 550` | `12` | **TÁCH:** trích Draft Angle + Thin Feature builder sang `ExtrudeDraftAndThinOps.{h,cpp}` (`<= 420` dòng) -> `ExtrudeFeature.cpp` giảm còn `~460` dòng |
| L4 View | `src/viewer/DatumPointOverlay.cpp` | `538 / 550` | `12` | **KHÔNG TĂNG** — render Loft Connectors & Section Gizmo ở file viewer mới riêng |
| L3 UI | `libs/TubeCAD.UI/src/Widgets/FloatingCommandCard.cpp` | `533 / 550` | `17` | **KHÔNG TĂNG** — thêm Tab Bar 2-Tab (`Type | Positions & Wrench`) trong `FloatingCommandCardCompact.cpp` (`386/550`, dư `164` dòng) |
| L3 App | `libs/TubeCAD.App/tools/solid/HoleWizardTool.cpp` | `525 / 550` | `25` | **TÁCH:** chuyển 2-Edge Offset, Face-Host binding & Sketch Position sync sang `HoleWizardPositionOps.{h,cpp}` -> giảm còn `~430` dòng |
| L2 Model | `libs/TubeCAD.Model/src/Documents/PartDocument.cpp` | `521 / 550` | `29` | **TÁCH:** thêm `PartDocumentDatumOps.cpp` (`<= 280` dòng) cho `ReferencePlane/Axis/PointFeature` & đồng bộ `m_referencePlanes` |
| L2 Model | `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2FeatureCodec.cpp` | `493 / 550` | `57` | **TÁCH:** thêm `ProjectSerializerV2DatumAndSolidExtCodec.cpp` (`<= 380` dòng) cho các field mới của `CutExtrude`, `Extrude`, `Revolve`, `HoleWizard`, `Sweep`, `Loft`, `Rib`, `Reference*Feature` |
| L4 App | `src/app/SolidDirectPickExtended.cpp` | `495 / 550` | `55` | Chỉ thêm hook gọi helper mới (`+15` dòng -> `<= 510`) |
| L4 App | `src/app/ParametricFeatureEditOps.cpp` | `480 / 550` | `70` | Sửa Loft multi-section & Cut/Hole/Extrude edit; nếu chạm `> 510` tách `ParametricFeatureEditLoftAndHole.cpp` |
| L3 App | `libs/TubeCAD.App/tools/scan/ScanConstructPlaneTool.cpp` | `478 / 550` | `72` | Rút toán học giải Plane 3-Ref + Tangent Cylinder xuống L2 `ReferenceDatumSolver.{h,cpp}` -> tool gọn lại `~380` dòng |
| L4 App | `src/app/SolidDirectPickCoordinator.cpp` | `460 / 550` | `90` | Giữ `<= 500` dòng |
| L4 App | `src/app/SolidToolController.cpp` | `451 / 550` | `99` | Chỉ thêm hook camera Trimetric & hủy Instant3D khi đóng tool (`<= 485` dòng) |
| L3 App | `libs/TubeCAD.App/tools/solid/ExtrudeCutTool.cpp` | `449 / 550` | `101` | Tách `ExtrudeCutSchemaBuilder.cpp` (`~220` dòng) nếu thêm Thin/Draft/FlipSide vượt `480` dòng |
| L2 Model | `libs/TubeCAD.Model/src/Features/HoleWizardFeature.cpp` | `437 / 550` | `113` | Xóa `~33` dòng dead pre-loop cũ (`285-317`) + tách host/ISO273 resolver sang `HoleWizardHostOps.{h,cpp}` -> giữ `<= 440` dòng |
| L3 App | `libs/TubeCAD.App/tools/scan/ScanDatumPointLineTools.cpp` | `418 / 550` | `132` | Rút toán học Axis 5-mode & Point 6-mode xuống L2 `ReferenceDatumSolver.{h,cpp}` -> gọn còn `~360` dòng |
| L2 Model | `libs/TubeCAD.Model/src/Features/RevolveFeature.cpp` | `382 / 550` | `168` | Dùng chung `ExtrudeDraftAndThinOps::buildThinProfileFaces`, thêm `mergeResult` + `angle2` -> `~440` dòng |
| L2 Model | `libs/TubeCAD.Model/src/Features/RibFeature.cpp` | `381 / 550` | `169` | Hỗ trợ `SketchArc`, `draftAngle`, `buildPreviewWebShape()` -> `~460` dòng |
| L2 Model | `libs/TubeCAD.Model/src/Features/SweepFeature.cpp` | `280 / 550` | `270` | Thêm `CircularProfile`, `thinWallThickness`, `pathEdgeRefs`, `mergeResult` -> `~430` dòng |
| L2 Model | `libs/TubeCAD.Model/src/Features/CutExtrudeFeature.cpp` | `275 / 550` | `275` | Đa đảo `m_selectedContours`, `m_fromOffsetMm`, 1-dir vs 2-dir `ThroughAll`, `m_flipSideToCut`, `Draft`/`Thin` -> `~430` dòng |
| L2 Model | `libs/TubeCAD.Model/src/Features/LoftFeature.cpp` | `223 / 550` | `327` | `LoftConnectors`, `NormalToProfile`, `GuideCurves`, `mergeResult` -> tách helper sang `LoftGuideAndConnectorOps.{h,cpp}` giữ `<= 360` dòng |
| L4 App | `src/app/SolidRaycastHelper.cpp` | `65 / 550` | `485` | Thêm `raycastSolidBodyDetailed` (trả `TopoDS_Face`, `GeomAbs_SurfaceType`, trục trụ/nón) + `raycastTubeAssembly` -> `~280` dòng |

### 1.2. Sơ đồ Kiến trúc Module 4 Tầng (Acyclic — Layer 1–2 sạch VTK/QtGui)

```mermaid
flowchart TB
    subgraph L4["Layer 4: Application Shell & VTK Viewers (src/app, src/viewer)"]
        W["StageB2SolidDatumWiring.{h,cpp}<br/>(<=220L, nối 1 dòng từ SolidWorksInspireWiring)"]
        SR["SolidRaycastHelper.{h,cpp}<br/>(B-Rep Face/Cyl/Cone + TubeFrame raycast)"]
        DBP["DatumBRepPickController.{h,cpp}<br/>(<=380L, thống nhất hitT B-Rep/Tube/Datum/STL)"]
        CDP["CtrlDragOffsetPlaneController.{h,cpp}<br/>(<=260L, Ctrl+Drag mặt chuẩn -> Offset Plane)"]
        CAM["SketchTo3DCameraTransition.{h,cpp}<br/>(<=180L, xoay mượt Normal To -> Trimetric)"]
        SEC["SectionView3DCapAndGizmo.{h,cpp}<br/>(<=420L, vtkCutter+vtkContourTriangulator Cap,<br/>drag/rotate gizmo, pick mặt B-Rep/Datum)"]
        LOFTOV["LoftConnectorOverlay.{h,cpp}<br/>(<=220L, chấm xanh kéo gỡ xoắn trên viewport)"]
    end

    subgraph L3["Layer 3: Interactive Tools & UI Widgets (libs/TubeCAD.App, libs/TubeCAD.UI)"]
        CARD["FloatingCommandCardCompact.cpp<br/>(Thêm 2-Tab Bar: Type | Positions & Wrench)"]
        HWOPS["HoleWizardPositionOps.{h,cpp}<br/>(<=340L, 2-Edge Offset + Edit Positions Sketch)"]
        EXTSCH["ExtrudeCutSchemaBuilder.{h,cpp}<br/>(<=240L, Cut/Draft/Thin/FlipSide schema)"]
        LOFTT["LoftTool.cpp (tách từ SweepLoftTools.cpp)<br/>(<=340L, N sections, Guides, Connectors, Normal)"]
        DATREF["DatumBRepRefTypes.h<br/>(<=140L, struct B-Rep ref chip & pick payload)"]
    end

    subgraph L2["Layer 2: Pure Parametric CAD Kernel (libs/TubeCAD.Model, 0% VTK/QtGui)"]
        RDS["ReferenceDatumSolver.{h,cpp}<br/>(<=380L, giải Plane 3-Ref/Tangent, Axis 5-mode, Point 6-mode)"]
        RDF["ReferenceDatumFeatures.{h,cpp}<br/>(<=420L, ReferencePlane/Axis/PointFeature : IFeature)"]
        PDD["PartDocumentDatumOps.cpp<br/>(<=260L, đồng bộ ReferencePlane/Axis/Point & deps)"]
        EDT["ExtrudeDraftAndThinOps.{h,cpp}<br/>(<=420L, DraftAngle + Thin 2D/3D open/closed)"]
        HWH["HoleWizardHostOps.{h,cpp}<br/>(<=340L, ISO 273 table + TopoRef v2 Face+2-Edge UV)"]
        LGC["LoftGuideAndConnectorOps.{h,cpp}<br/>(<=380L, seam untwist + NormalToProfile + Guide fit)"]
        FDS["FeatureDefsSweepLoftRib.cpp + FeatureDefsDatum.cpp<br/>(<=320L mỗi file, tách từ FeatureDefsSketchBased)"]
        CODEC["ProjectSerializerV2DatumAndSolidExtCodec.cpp<br/>(<=380L, .tcproj v2/v3 backward-compatible)"]
    end

    subgraph L1["Layer 1: Geometry / Solver / Scan (Không đổi cấu trúc)"]
        GEO["Geometry::Plane · SketchHostSupport · ScanBvh"]
    end

    L4 --> L3
    L4 --> L2
    L3 --> L2
    L2 --> L1
```

> **Kiểm chứng phụ thuộc acyclic:** Không có mũi tên ngược từ L2 -> L3/L4 hay L3 -> L4. `ReferenceDatumSolver` nằm ở L2 để cả `ScanConstructPlaneTool` (L3 preview sống) lẫn `ReferencePlaneFeature::execute()` (L2 recompute tham số) dùng **cùng một hàm toán học duy nhất**, triệt tiêu vĩnh viễn lệch `Preview ≠ Commit`.

---

## Phần 2 — Thiết kế Chi tiết Dữ liệu, Persistence, Thuật toán OCCT & FSM (`B2-01..B2-05`)

### 2.1. B2-01 (P0) — Sửa dứt điểm `Preview ≠ Commit` & Nâng cấp `Extruded Cut`

#### Hiện trạng lỗi đã xác minh trong mã nguồn
1. `CutExtrudeFeature.cpp:111-118` chỉ lấy `builtProfs.front()`, bỏ qua hoàn toàn danh sách đảo chọn `m_selectedContourIndices` (`ExtrudeCutTool.cpp:366-371` cũng không truyền danh sách đảo vào `CutExtrudeFeature`).
2. `CutExtrudeFeature.cpp:165-186` luôn dịch `-span` và đùn `3 * span` khi `m_throughAll == true` -> biến `Through All` thành cắt 2 chiều mặc định, không phân biệt `Through All` (1 chiều theo mũi tên) với `Through All - Both` (2 chiều).
3. Thiếu hoàn toàn `m_fromOffsetMm` (From Offset / Surface), `m_directionMode` (`Normal` / `Symmetric` / `TwoSides`, `m_depth2`), `m_flipSideToCut`, `m_draftAngleDeg` / `m_draftOutward`, và `ThinFeatureSpec` cho Cut.

#### Mô hình Dữ liệu & Persistence (`.tcproj v2/v3` & `FeatureRegistry`)
Mở rộng `CutExtrudeFeature` (`libs/TubeCAD.Model/include/TubeCAD/Model/Features/CutExtrudeFeature.h`):
```cpp
enum class CutEndCondition { Blind = 0, ThroughAll = 1, ThroughAllBoth = 2, UpToSurface = 3, UpToBody = 4 };
// Giữ tương thích API cũ: isThroughAll() trả true khi endCondition == ThroughAll || ThroughAllBoth
```
Các field mới (tất cả đều có giá trị mặc định bảo toàn hành vi v2 cũ):
- `std::vector<int> m_selectedProfileIndices;` (rỗng = cắt mọi profile đóng ngoài cùng hoặc theo quy tắc chọn tất cả đảo hợp lệ, **không** chỉ `front()`).
- `double m_fromOffsetMm = 0.0;` + `std::optional<TopoRef> m_fromFaceRef;` (cho phép bắt đầu từ mặt phẳng offset hoặc mặt B-Rep).
- `CutEndCondition m_endCondition = CutEndCondition::Blind;` (khi nạp `.tcproj` v2 cũ có `"throughAll": true` mà không có key `"endCondition"`, mặc định map sang `ThroughAllBoth` để bảo toàn 100% hình học file cũ — xem Quyết định D1 ở Phần 5; còn lệnh UI mới ghi rõ `"Blind" | "ThroughAll" | "ThroughAllBoth"`).
- `ExtrudeDirection m_directionMode = ExtrudeDirection::Normal;` + `double m_depth2 = 0.0;`
- `bool m_flipSideToCut = false;`
- `double m_draftAngleDeg = 0.0;` + `bool m_draftOutward = false;`
- `ThinFeatureSpec m_thinSpec;` (dùng chung với `ExtrudeFeature`, mặc định `enabled = false`).

Persistence & `FeatureRegistry`:
- `CutExtrudeFeatureDef` (`solid.cut_extrude`) bổ sung `ParamSpec` dùng đúng các `ParamKind` có sẵn trong `ParamTypes.h` (không đổi ABI): `selectedProfileIndices` (`ParamKind::ObjectIdList`), `fromOffsetMm` (`ParamKind::LengthMm`), `fromFaceRef` (`ParamKind::TopoRefSlot`), `endCondition` (`ParamKind::EnumChoice`: `"Blind"|"ThroughAll"|"ThroughAllBoth"`), `directionMode` (`ParamKind::EnumChoice`), `depth2Mm` (`ParamKind::LengthMm`), `flipSideToCut` (`ParamKind::Boolean`), `draftAngleDeg` (`ParamKind::AngleDeg`), `draftOutward` (`ParamKind::Boolean`), `thinEnabled` (`ParamKind::Boolean`), `thinMode` (`ParamKind::EnumChoice`), `thinThicknessMm` (`ParamKind::LengthMm`), `thinThickness2Mm` (`ParamKind::LengthMm`).
- `ProjectSerializerV2DatumAndSolidExtCodec.cpp` đọc/ghi toàn bộ các key mới này vào object JSON của `CutExtrude` dưới dạng optional key (nếu file v2 cũ không có -> dùng default an toàn).

#### Thuật toán OCCT 7.9.0 (`CutExtrudeFeature::execute()`)
1. **Xây tập mặt cắt (Multi-Island & Thin):**
   - Nếu `m_thinSpec.enabled`: gọi `ExtrudeDraftAndThinOps::buildThinProfileFaces(*m_sketch, m_thinSpec, err)` (hỗ trợ cả sketch nét hở và nét kín).
   - Ngược lại: gọi `m_sketch->closedProfiles()`. Nếu `!m_selectedProfileIndices.empty()`, lọc đúng các index hợp lệ `0 <= idx < builtProfs.size()`; nếu rỗng, lấy **toàn bộ** `builtProfs` (gộp các profile độc lập thành từng `TopoDS_Face` hợp lệ, xử lý quan hệ lỗ-đảo lồng nhau theo `BRepAlgoAPI_Cut` / inner wire chuẩn OCCT thay vì bỏ sót đảo thứ 2 trở đi).
2. **Tính đoạn cắt theo `unitDir` & `fromOffset`:**
   - Gọi `BRepBndLib::Add(m_targetBody->shape(), targetBox)` lấy đường chéo `span = max(targetDiag, 10.0) + 5.0`.
   - `startOffset = m_fromOffsetMm` (nếu có `m_fromFaceRef` phân giải thành công qua `TopoRefResolver::resolveFace` -> chiếu tâm mặt lên `unitDir` lấy `fromOffset`).
   - `Blind`:
     - `Normal`: từ `startOffset - 0.5 mm` (overshoot chống đồng phẳng mặt nhập) đi `+ (m_depth + 0.5)` dọc `unitDir`. (Cẩn thận: chỉ overshoot `-0.5 mm` khi `startOffset == 0` và mặt sketch nằm trên biên ngoài body; nếu `m_fromOffsetMm != 0` bắt đầu chính xác tại `m_fromOffsetMm` để giữ đúng chiều sâu cắt thực tế!).
     - `Symmetric`: `[startOffset - m_depth/2, startOffset + m_depth/2]`.
     - `TwoSides`: `[startOffset - m_depth2, startOffset + m_depth]`.
   - `ThroughAll` **(1 chiều duy nhất theo mũi tên `unitDir`)**:
     - Bắt đầu tại `startOffset - (m_fromOffsetMm == 0.0 ? 0.5 : 0.0)` và đùn duy nhất theo `+unitDir` đoạn `span + 2.0 mm`. **Tuyệt đối không dịch lùi `-span` phía sau mặt phẳng sketch!**
   - `ThroughAllBoth` **(2 chiều)**:
     - Bắt đầu tại `startOffset - span` và đùn `+ (2 * span + 2.0 mm)` xuyên qua cả hai phía.
3. **Tạo `profileCutter` (hỗ trợ Draft & Multi-Island):**
   - Mỗi profile face tạo 1 prism (có áp dụng `ExtrudeDraftAndThinOps::applyDraftIfNeeded` nếu `|m_draftAngleDeg| > 1e-4`), gộp thành `TopoDS_Compound` (`BRep_Builder`) hoặc `BRepAlgoAPI_Fuse` nếu các đảo giao nhau.
4. **Thuật toán `Flip Side to Cut` (cắt phần ngoài biên dạng, giữ phần trong):**
   - Không dùng `BRepAlgoAPI_Common(targetBody, profileCutter)` thô cho `Blind` / `ThroughAll` 1 chiều vì sẽ xóa nhầm phần khối nằm *ngoài* khoảng chiều sâu `[zStart, zEnd]`!
   - Thuật toán chính xác cho mọi chế độ:
     1. Dựng khối hộp bao `slabBox` trong hệ tọa độ cục bộ `(u, v, unitDir)` của sketch: phủ rộng hơn `targetBox` ít nhất `+20 mm` theo phương `u, v`, và có giới hạn chính xác `[zStart, zEnd]` theo phương `unitDir` (với `ThroughAllBoth`, `[zStart, zEnd]` bao trùm toàn bộ `targetBox` theo mọi hướng).
     2. Tạo dao cắt ngoài: `outerCutter = BRepAlgoAPI_Cut(slabBox, profileCutter)` (fuzzy tolerance `1e-4`).
     3. Cắt khối mục tiêu: `result = BRepAlgoAPI_Cut(m_targetBody->shape(), outerCutter)` với `SetFuzzyValue(1e-4)`, `SetRunParallel(true)`.
   - Kiểm tra hậu điều kiện: `BRepCheck_Analyzer(result).IsValid()`, `volume(result) > 1e-3`, và `volume(result) < volume(target) - 1e-4` (chặn trường hợp dao không chạm khối và báo thông điệp rõ `"Cut tool does not intersect target body"`).
5. **Thống nhất Preview == Commit:**
   - `ExtrudeCutTool::buildPreviewShape` (khi `m_isCut == true`) tạo một `CutExtrudeFeature` tạm (không gắn `PartDocument`), gán nguyên bộ thuộc tính đang có trên Card và gọi đúng `CutExtrudeFeature::buildCutterShape()` (cho bóng mờ đỏ trong suốt) hoặc `execute()` (cho preview in-place). Không còn đường code song song dễ lệch!

---

### 2.2. B2-02 (P0) — Nâng cấp `Hole Wizard` Tham số hóa theo Mặt chủ (Face-Hosted TopoRef v2)

#### Hiện trạng lỗi đã xác minh trong mã nguồn
- `HoleWizardFeature.h:140-142` lưu tĩnh `m_entryPointWorld`, `m_extraEntryPointsWorld`, `m_holeAxisIntoBody` -> khi đổi chiều dày pát hoặc đẩy mặt bằng `Extrude`/`OffsetFace`, lỗ đứng yên trong không gian 3D (trôi khỏi mặt hoặc xuyên hụt).
- `HoleWizardTool.cpp:521` ép trục pháp tuyến về 6 trục chính `±X/±Y/±Z`, hỏng trên mặt nghiêng `45°`.
- `MetricBoltSpec` chỉ có 1 đường kính `clearanceDiaMm` (thiếu chuẩn ISO 273 `Close / Normal / Loose`).
- Card dài 14+ dòng, không chia Tab.

#### Mô hình Dữ liệu mới (`HoleWizardFeature` & `HoleWizardHostOps`)
1. **Chuẩn ISO 273 Clearance Fit (`enum class HoleClearanceFit { Close = 0, Normal = 1, Loose = 2 }`):**
   Bảng chuẩn ISO 273 chính xác (đơn vị `mm`, xác minh trong unit test):

   | Bolt | `Close` (Fine) | `Normal` (Medium) | `Loose` (Coarse) | Counterbore Ø | Counterbore Depth | Countersink Ø (90°) |
   |---|---:|---:|---:|---:|---:|---:|
   | `M5` | `5.3` | `5.5` | `5.8` | `10.0` | `5.4` | `10.4` |
   | `M6` | `6.4` | `6.6` | `7.0` | `11.0` | `6.4` | `12.6` |
   | `M8` | `8.4` | `9.0` | `10.0` | `15.0` | `8.6` | `17.3` |
   | `M10` | `10.5` | `11.0` | `12.0` | `18.0` | `10.6` | `20.0` |
   | `M12` | `13.0` | `13.5` | `14.5` | `20.0` | `12.6` | `24.4` |
   | `M16` | `17.0` | `17.5` | `18.5` | `26.0` | `16.6` | `31.0` |
   | `M20` | `21.0` | `22.0` | `24.0` | `33.0` | `20.6` | `39.0` |

2. **Face-Hosted Support (`HoleHostSupport` — tái sử dụng cơ chế `SketchHostSupport` + `TopoRef v2`):**
   ```cpp
   enum class HolePositionMode {
       LegacyWorldPoints = 0,  // Bảo toàn 100% file .tcproj v2 cũ
       FaceUV = 1,             // hostFaceRef + danh sách tâm 2D (u, v) trên mặt chủ
       FaceTwoEdgeOffset = 2,  // hostFaceRef + 2 cạnh biên TopoRef + dist1Mm / dist2Mm
       PositionSketch2D = 3    // Sketch 2D gắn mặt chủ -> mọi SketchPoint không phải construction là tâm lỗ
   };

   struct HoleEdgeOffsetConstraint {
       TopoRef edge1Ref;
       TopoRef edge2Ref;
       double dist1Mm = 15.0;
       double dist2Mm = 15.0;
       int sign1 = +1; // hướng dịch từ cạnh 1 vào trong mặt chủ
       int sign2 = +1; // hướng dịch từ cạnh 2 vào trong mặt chủ
   };

   struct HoleHostSupport {
       TopoRef hostFaceRef;               // TopoRef v2 (bodyId, sourceFeatureId, faceTag, geometricFallback)
       Geometry::Vector3 refNormalWorld;  // pháp tuyến hướng RA NGOÀI tại lúc gán
       Geometry::Vector3 refUAxisWorld;   // trục U tại lúc gán (vận chuyển bằng Rodrigues shortest-arc)
       bool valid = false;
   };
   ```
   - `HoleWizardFeature` lưu thêm:
     - `HoleClearanceFit m_clearanceFit = HoleClearanceFit::Normal;`
     - `HolePositionMode m_positionMode = HolePositionMode::LegacyWorldPoints;`
     - `HoleHostSupport m_hostSupport;`
     - `std::vector<Eigen::Vector2d> m_localUVPositions;` (dùng cho `FaceUV`)
     - `std::optional<HoleEdgeOffsetConstraint> m_twoEdgeOffset;` (dùng cho `FaceTwoEdgeOffset`)
     - `Sketch* m_positionSketch = nullptr;` (dùng cho `PositionSketch2D`; `dependencies()` sẽ báo phụ thuộc cả `m_targetBody` và `m_positionSketch`!).

#### Thuật toán Định vị & Tái tính khi Mặt chủ Di chuyển (`HoleWizardHostOps::resolveLiveHoleEntries`)
1. **Phân giải Mặt chủ (`hostFaceRef`) qua `TopoRefResolver::resolveFace`:**
   - Gọi `SketchHostSupportOps::evaluateHostPlane(hostSupport, *m_targetBody)` lấy khung mặt phẳng sống `(O_face, U_face, V_face, N_outward)` với `N_outward` luôn hướng ra ngoài vật liệu (tính bằng `BRepAdaptor_Surface(face)` xét `face.Orientation() == TopAbs_REVERSED`, **giữ nguyên độ chính xác máy tính double trên mặt nghiêng bất kỳ, không lượng tử hóa 6 trục!**).
   - Hướng mũi khoan đi vào khối: `holeAxisIntoBody = -N_outward`.
   - Nếu `TopoRef` bị đứt (mặt bị xóa): báo lỗi cấu trúc `ERR_HOLE_HOST_TOPOREF_BROKEN` kèm `WARN_DANGLING_TOPOREF` cho `VerifierLoop`, không âm thầm khoan sai vị trí!
2. **Tính tọa độ thế giới 3D `(entryPoint_k, holeAxisIntoBody)` theo 3 mode tham số:**
   - **`FaceUV`:** `P_k = O_face + u_k * U_face + v_k * V_face`.
     - **Bất biến độ chính xác:** Khi mặt chủ dịch tịnh tiến `Δd` dọc theo pháp tuyến `N_outward` (do sửa chiều dày `Extrude` từ `10 mm` -> `22 mm` hay sửa `OffsetFace`), `O_face` dịch đúng `Δd * N_outward`, còn `(u_k, v_k)` bất biến -> vị trí lỗ và pháp tuyến tự bám theo mặt mới với **sai số `0.000 mm` (< `1e-9 mm`)**!
   - **`FaceTwoEdgeOffset`:**
     - Phân giải `edge1Ref` & `edge2Ref` trên `m_targetBody->shape()` qua `SolidEdgeSelector::resolveEdgeRef`.
     - Chiếu 2 cạnh thẳng thành 2 đường thẳng 2D `(p1, d1)` và `(p2, d2)` trong hệ tọa độ `(U_face, V_face)` của mặt chủ.
     - Kiểm tra `|det(d1, d2)| > 1e-4` (hai cạnh không song song; nếu song song -> báo lỗi `"Two reference edges must not be parallel"`).
     - Tính 2 vector pháp tuyến nội mặt `n1_in` (vuông góc `d1`, hướng về tâm mặt chủ theo `sign1`) và `n2_in` (vuông góc `d2`, theo `sign2`).
     - Giải hệ tuyến tính 2×2 giao điểm của 2 đường offset `(p1 + sign1 * dist1Mm * n1_in) + s * d1 = (p2 + sign2 * dist2Mm * n2_in) + t * d2` -> nghiệm `(u*, v*)` chính xác tuyệt đối, tự cập nhật cả khi đổi chiều dày lẫn khi đổi bề rộng/chiều dài pát!
   - **`PositionSketch2D`:**
     - Thu thập mọi `SketchPoint*` trong `m_positionSketch` không phải construction point và không phải tâm/mút của đoạn xây dựng riêng (quy tắc SOLIDWORKS: mọi điểm đơn lẻ không thuộc entity non-construction, hoặc cờ `isHoleCenter` + mọi `SketchPoint` độc lập).
     - Chuyển tọa độ `(x, y)` qua `m_positionSketch->plane().toWorld3D(x, y)` (vì `m_positionSketch` đã gắn `SketchHostSupport` lên mặt chủ nên `plane()` tự cập nhật trước khi `HoleWizardFeature::recompute()` chạy nhờ `DependencyGraph`!).
     - Xử lý xóa dead pre-loop `HoleWizardFeature.cpp:285-317` để code gọn sạch và tăng tốc execute.

#### Thiết kế UI 2-Tab Compact Card & FSM Tương tác (`HoleWizardTool` + `FloatingCommandCardCompact.cpp`)
- **Mở rộng `FloatingCommandCard` (tại `FloatingCommandCardCompact.cpp`):**
  - Thêm thuộc tính tùy chọn `QString tabGroup` vào các Field struct trong `PropertySchema.h` (mặc định rỗng = hành vi 1-trang cũ, không ảnh hưởng bất kỳ tool nào khác!).
  - Nếu schema có `>= 2` `tabGroup` khác nhau, `FloatingCommandCard` tự dựng thanh Segmented Tab Bar gọn `26px` ngay dưới header (ví dụ **`Type` | `Positions & Wrench`**), tự ẩn/hiện hàng thuộc tính theo Tab đang chọn -> chiều cao Card Hole Wizard giảm từ `~580px` xuống `<= 320px` (rất thoáng trên `1366×768`).
- **Nội dung 2 Tab của `Hole Wizard`:**
  - **Tab 1 (`Type`):**
    1. `Hole Type`: `Simple / Counterbore / Countersink`
    2. `Bolt Size`: `M5 .. M20`
    3. `Fit (ISO 273)`: `Close / Normal / Loose` (hiển thị live `Ø = 9.0 mm` ngay trong live badge)
    4. `End Condition`: `Through All / Blind` + `Depth (mm)` (progressive disclosure: chỉ hiện khi `Blind`)
    5. `Target Body` chip (tự động khóa vào body chứa mặt chủ khi click mặt)
  - **Tab 2 (`Positions & Wrench`):**
    1. `Host Face` Pick Slot Chip (màu xanh ngọc khi đã khóa: `Face #3 · Extrude1 (N=[0,0,1])`)
    2. `Position Mode`: `Face Click (UV) | 2-Edge Offset | 2D Position Sketch`
    3. Nếu `2-Edge Offset`: hiện 2 Pick Slot (`Edge 1`, `Edge 2`) + 2 ô số `Dist 1 (mm)` / `Dist 2 (mm)` + nút `Flip Side 1 / 2`; trên 3D vẽ 2 đường kích thước live từ 2 cạnh đến tâm lỗ.
    4. Nếu `2D Position Sketch` hoặc nút **`[Edit Positions in 2D Sketch]`**: tạm ẩn Card Hole, mở `SketchSessionController` gắn lên chính `hostFaceRef` với công cụ `Point` bật sẵn để dùng Smart Dimension / Linear Pattern / Circular Pattern; khi bấm `Exit Sketch`, tự quay lại `HoleWizardTool` đã liên kết `positionSketchId` với đủ `N` lỗ!
    5. **DIN 3124 Virtual Wrench Clearance** (bảo toàn 100%): checkbox `Check Wrench Clearance` + live metric banner xanh/đỏ (`DIN 3124 Socket Ø24 × L65mm: CLEAR` / `COLLISION 3.2mm`) + cylinder overlay đỏ/xanh trong suốt trên 3D!

---

### 2.3. B2-03 (P0) — Raycast Khối 3D B-Rep & Tham số hóa Bộ 3 Reference Plane / Axis / Point

#### Nguyên nhân gốc lỗi xuyên thấu (`w2-03`) đã xác minh
`ScanDatumController.cpp:414-482` và `DatumConstructPickBridge.h` chỉ raycast qua 4 lớp: `DatumPointOverlay`, `DatumManager` axes, `ReferencePlaneVisualizer` và `ScanBvh` (STL). Nó **hoàn toàn không kiểm tra `PartDocument` B-Rep solids hay `TubeFrameAssembly` tubes**, dẫn đến click lên mặt khối `Extrude5` xuyên thẳng xuống `Top Plane (XZ)` phía sau.

#### Kiến trúc 1 — Unified Depth-Sorted B-Rep / Tube / Datum / STL Raycast (`SolidRaycastHelper` + `DatumBRepPickController`)
1. Mở rộng `SolidRaycastHelper` (`src/app/SolidRaycastHelper.{h,cpp}`):
   ```cpp
   struct BRepFaceRayHit {
       bool hit = false;
       double rayT = std::numeric_limits<double>::max();
       int domainKind = 0; // 0 = PartDocument Solid, 1 = TubeFrameAssembly Member
       int bodyId = -1;
       int featureOrMemberId = -1;
       int faceIndex = -1;
       TopoDS_Face face;
       GeomAbs_SurfaceType surfaceType = GeomAbs_OtherSurface;
       Eigen::Vector3d hitPointWorld = Eigen::Vector3d::Zero();
       Eigen::Vector3d normalOutwardWorld = Eigen::Vector3d::UnitZ();
       Eigen::Vector3d axisOriginWorld = Eigen::Vector3d::Zero();    // cho Cylinder / Cone
       Eigen::Vector3d axisDirWorld = Eigen::Vector3d::UnitZ();      // cho Cylinder / Cone
       double radiusMm = 0.0;                                        // cho Cylinder / Sphere
       TopoRef faceRef;                                              // TopoRef v2 bền vững
   };

   struct BRepEdgeOrVertexRayHit {
       bool hit = false;
       double rayT = std::numeric_limits<double>::max();
       double screenDistPx = 1e9;
       enum Kind { None, Vertex, LinearEdge, CircularEdgeCenter, CurveEdge } kind = None;
       int domainKind = 0;
       int bodyId = -1;
       int featureOrMemberId = -1;
       Eigen::Vector3d pointWorld = Eigen::Vector3d::Zero();         // tọa độ đỉnh, tâm cung tròn, hoặc điểm trên cạnh
       Eigen::Vector3d dirWorld = Eigen::Vector3d::UnitZ();          // hướng cạnh thẳng hoặc pháp tuyến mặt phẳng cung tròn
       double curveParamNormalized = 0.5;                            // cho Along Curve %
       double radiusMm = 0.0;
       TopoRef topoRef;
   };
   ```
   - `raycastPartDocumentAndTubes(rayOrigin, rayDir, partDoc, tubeAssembly, hiddenBodyIds, hiddenTubeIds, wantMask)`:
     - Kiểm tra bounding box (`Bnd_Box` nhanh) từng active solid trong `PartDocument::bodyRegistry().activeBodies()` VÀ từng ống hiển thị trong `TubeFrameAssembly::members()` (`member.activeShape()`).
     - Dùng `BRepIntCurveSurface_Inter` (như `SolidRaycastHelper.cpp` hiện tại) hoặc `IntCurvesFace_ShapeIntersector` (lọc `TopAbs_IN`/`TopAbs_ON`, chọn `rayT > 1e-4` nhỏ nhất) giữ nguyên `TopoDS_Face` đã có `TopLoc_Location`, xác định chính xác `BRepAdaptor_Surface(face).GetType()` (`GeomAbs_Plane`, `GeomAbs_Cylinder`, `GeomAbs_Cone`, `GeomAbs_Sphere`, `GeomAbs_Torus`), hướng pháp tuyến ngoài có xét `face.Orientation() == TopAbs_REVERSED`, và chụp `TopoRefResolver::captureFaceRef(...)`.
     - Với Edges & Vertices (khi lệnh cần cạnh/đỉnh/tâm cung tròn): duyệt `TopExp_IndexedMapOfShape(TopAbs_EDGE / TopAbs_VERTEX)`, lọc theo khoảng cách tia `< pickToleranceMm` (tỷ lệ theo khoảng cách camera, tương đương `10px`) và kiểm tra occlusion theo `rayT <= closestFaceHitT + 1.5 mm` để không bắt nhầm đỉnh/cạnh khuất phía sau mặt đặc!
2. **Thứ tự ưu tiên depth-sorted trong `DatumBRepPickController`:**
   - Khi một Reference Geometry tool (`datum.construct_plane`, `datum.create_axis`, `datum.create_point`) đang active:
     1. Nếu tia trúng Vertex / Arc Center / Linear Edge (trong ngưỡng `10px` và không bị che khuất bởi mặt gần hơn > `1.5 mm`) và tool chấp nhận loại đối tượng đó -> ưu tiên chọn đối tượng sắc nét (Vertex/Edge/ArcCenter).
     2. So sánh `rayT` nhỏ nhất giữa: **B-Rep Face (Solid/Tube)** vs **Reference Plane** vs **Datum Axis/Point** vs **STL BVH**. Bề mặt gần camera nhất thắng -> **chấm dứt triệt để lỗi xuyên khối B-Rep xuống mặt chuẩn nền!**
     3. Hover highlight trực quan trên mặt/cạnh/đỉnh/tâm cung tròn B-Rep trước khi click.

#### Kiến trúc 2 — Bộ 3 Feature Tham số (`ReferencePlaneFeature`, `ReferenceAxisFeature`, `ReferencePointFeature`) & Bảo toàn `98/98` CTest
Đây là thiết kế cốt lõi giải quyết đồng thời yêu cầu tham số của `B2-03` VÀ 2 ràng buộc ẩn đã phát hiện trong mã nguồn (`VerifierLoop.cpp:276-305` và `test_web_p2_kernel_bridge.cpp:111-112`):

1. **Tầng L2 `IFeature` (`libs/TubeCAD.Model/include/TubeCAD/Model/Features/ReferenceDatumFeatures.h`):**
   - Thêm phương thức ảo vào `IFeature`:
     ```cpp
     virtual bool isDatumFeature() const { return false; }
     ```
   - Ba lớp con kế thừa `IFeature` (`isDatumFeature() == true`):
     - `ReferencePlaneFeature`: liên kết với `int m_linkedPlaneId` trong `PartDocument::m_referencePlanes`. Lưu tới 3 `DatumReferenceInput` (`ref1`, `ref2`, `ref3`), `PlaneConstraintMode` (`Auto`, `Offset`, `Angle`, `MidPlane`, `Parallel`, `Perpendicular`, `TangentToCylinder`, `ThreePoints`, `LineAndPoint`, `NormalToCurve`), `offsetMm`, `angleDeg`, `flipNormal`, `secondRefPlane/Axis/Point`.
     - `ReferenceAxisFeature`: liên kết với `int m_linkedAxisId` trong `PartDocument::m_referenceAxes` (mới thêm nhẹ vào `PartDocument`). Hỗ trợ đủ **5 mode**:
       1. `CylindricalOrConicalFace` (trích trục chính xác của mặt trụ/nón B-Rep hoặc ống TubeFrame).
       2. `TwoPlanes` (giao tuyến 2 mặt phẳng B-Rep / Reference Plane; kiểm tra `|n1 × n2| > 1e-5` chống song song).
       3. `LinearEdge` (trục dọc cạnh thẳng B-Rep).
       4. `TwoPoints` (đi qua 2 điểm: B-Rep Vertex / Arc Center / Datum Point).
       5. `PointAndFace` (đi qua 1 điểm và vuông góc 1 mặt phẳng B-Rep / Reference Plane).
     - `ReferencePointFeature`: liên kết với `int m_linkedPointId` trong `PartDocument::m_referencePoints`. Hỗ trợ đủ **6 mode** (2 mode cũ + 4 mode mới):
       1. `CoordinatesXYZ` (cũ) / `ProjectOnScan` (cũ)
       2. `ArcOrCircleCenter` (tâm cung tròn / đường tròn từ cạnh B-Rep `GeomAbs_Circle`)
       3. `CenterOfFace` (tâm hình học `BRepGProp::SurfaceProperties` chiếu lên mặt hoặc centroid mặt phẳng/trụ)
       4. `Intersection` (giao điểm Cạnh/Trục × Mặt phẳng, hoặc giao 2 Cạnh thẳng đồng phẳng, hoặc giao 3 Mặt phẳng)
       5. `AlongCurvePercent` (điểm dọc theo cạnh/đường cong B-Rep tại tỷ lệ `0%..100%` theo chiều dài cung `GCPnts_AbscissaPoint` hoặc khoảng cách `mm`).
2. **Tham gia đầy đủ `DependencyGraph` & `PartDocument::recompute()`:**
   - `Reference*Feature::dependencies()` tự thu thập các `IFeature*` chủ từ `TopoRef::sourceFeatureId` và các `Reference*Feature*` cha từ `refDatumFeatureId`.
   - Khi `Extrude1` đổi chiều dày từ `10 mm -> 25 mm`, `PartDocument::recompute()` tự động:
     1. Tái tính `Extrude1`.
     2. Tái tính `ReferencePlaneFeature` phụ thuộc mặt đỉnh `Extrude1` (qua `ReferenceDatumSolver::solvePlane(...)`) và ghi cập nhật ngay vào `PartDocument::m_referencePlanes[m_linkedPlaneId]`.
     3. Tái tính mọi `Sketch` & `Extrude2` dựng trên `ReferencePlane` đó!
3. **Bảo toàn 100% `BodyRegistry`, `VerifierLoop` & `test_web_p2_kernel_bridge.cpp`:**
   - `PartDocumentBodies.cpp`: bỏ qua `if (feat->isDatumFeature()) continue;` (không sinh solid body giả).
   - `VerifierLoop.cpp:276`:
     - Chỉ cộng `++activeSolidFeatureCount` khi `!feat->isDatumFeature()`.
     - Với `feat->isDatumFeature()`: **không** yêu cầu `feat->hasShape()`, chỉ kiểm tra `!feat->isValid()` (hoặc `TOPOREF` cảnh báo `WARN_DANGLING_TOPOREF`). Nhờ vậy workspace có `ReferencePlaneFeature` luôn được `VerifierLoop` chấm hợp lệ, còn nếu mặt chủ bị xóa làm vỡ `TopoRef` thì `VerifierLoop` bắt được ngay!
   - `FeatureRegistry` (`libs/TubeCAD.Model/src/Parametric/FeatureRegistry.cpp`):
     - Đăng ký `datum.plane`, `datum.axis`, `datum.point` vào danh sách riêng `m_datumDefs` (`datumDefinitions()`), giữ nguyên `allDefinitions()` trả đúng `17` solid feature definitions.
     - `findByTypeId(id)` và `findByFeature(feat)` tra cứu cả `m_defs` lẫn `m_datumDefs` -> `.tcproj v3` `canonicalTypeId`/`canonicalParams` và `CadTransactionExecutor` hỗ trợ đầy đủ 3 Datum Feature, trong khi `test_web_p2_kernel_bridge.cpp:111-112` (`featureCount == 17`) **PASS 100% không cần sửa test cũ**!
4. **3 Reference Chips + `Tangent to Cylinder` + `Ctrl+Drag` tạo nhanh Offset Plane:**
   - `ScanConstructPlaneTool` dùng sẵn `PickSlotField` + `FloatingCommandCard::setSelectionChips(slotIdx, labels)` & `selectionChipRemoved(slotIdx, chipIdx)` (`FloatingCommandCardCompact.cpp:216-269`) để hiển thị 3 ô rõ ràng: **`First Reference`**, **`Second Reference`**, **`Third Reference`** (mỗi ô có nút `×` xóa riêng và trạng thái tự động báo `Fully Defined` màu xanh / `Under Defined` màu vàng hệt SOLIDWORKS).
   - Mode **`Tangent to Cylinder`**:
     - Ref 1 = Cylindrical Face B-Rep/Tube `(axisO, axisD, R)`.
     - Nếu chỉ có Ref 1: tiếp tuyến tại điểm click `P_hit` -> pháp tuyến `n = normalize((P_hit - proj_axis(P_hit)))`, điểm mặt phẳng `O = proj_axis(P_hit) + R * n`.
     - Nếu Ref 2 = Planar Face/Plane (`n2`) với quan hệ `Parallel` -> `n = ±n2_perp_axis`, `O = axisO + R * n` (nút `Flip` chuyển sang phía đối diện `-n`); với quan hệ `Perpendicular` -> `n = ±(axisD × n2)`!
     - Nếu Ref 2 = Point/Vertex `Q` ngoài trụ -> giải 2 tiếp tuyến hình học từ `Q` tới đường tròn bán kính `R` vuông góc `axisD` (nút `Flip` chọn nhánh tiếp tuyến 1 hoặc 2).
   - **`Ctrl + Drag` trên Reference Plane (`CtrlDragOffsetPlaneController`):**
     - Cài `eventFilter` gọn nhẹ trên `VTKViewerWidget` (chỉ kích hoạt khi idle, không có tool nào đang mở và không ở Sketch mode).
     - **FSM:**
       - `Idle` + `Ctrl + LMB Press` trúng `ReferencePlaneVisualizer` (Front/Top/Right hoặc Plane tự tạo) -> `DraggingOffset`: khóa xoay camera tạm thời, lưu mặt gốc `(planeId, origin, normal)`, hiện bóng mặt phẳng preview xanh dương + nhãn số `Offset: 25.0 mm` (snap bước `5 mm`, giữ thêm `Shift` snap `1 mm`).
       - `MouseMove` -> chiếu tia chuột lên đường thẳng `(origin, normal)` tính `offsetMm`, cập nhật bóng mặt phẳng + nhãn sống.
       - `MouseRelease`: nếu `|offsetMm| >= 0.5 mm`, tạo `ReferencePlaneFeature` (`Offset`, gắn cha vào `planeId` gốc) qua `QUndoStack` (`AddReferencePlaneCommand`) -> hoàn tác sạch bằng `Ctrl+Z`! Nếu `|offsetMm| < 0.5 mm`, hủy im lặng không sinh plane rác.
       - `Esc` khi đang kéo -> hủy về `Idle`.

---

### 2.4. B2-04 (P1) — Hoàn thiện `Extruded Boss` & `Revolve`

#### 4 hạng mục chi tiết
1. **(a) Sửa lỗi `ExtrudeFeature` bỏ qua `Flip Direction` ở chế độ `UpToBody`:**
   - Vị trí lỗi đã xác minh: `libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp:207`:
     ```cpp
     // HIỆN TẠI (LỖI):
     if (m_flipDirection && m_directionMode == ExtrudeDirection::Normal) unitDir = -unitDir;
     // SỬA THÀNH:
     if (m_flipDirection &&
         (m_directionMode == ExtrudeDirection::Normal ||
          m_directionMode == ExtrudeDirection::UpToBody ||
          m_directionMode == ExtrudeDirection::UpToStl)) {
         unitDir = -unitDir;
     }
     ```
   - Đồng thời kiểm tra `ExtrudeUpToBody` ray-march & `BRepAlgoAPI_Cut` hộp nửa không gian đều dùng đúng `unitDir` đã đảo chiều, và `TwoSides` đảo đúng `(Dir1 <-> Dir2)` khi `m_flipDirection == true` nhất quán với Instant3D arrow.
2. **(b) Hiện thực thật `Draft Angle` (`ExtrudeDraftAndThinOps::applyDraft`):**
   - `ExtrudeFeature` đã có `m_draftAngle` (độ) lưu/nạp sẵn; bổ sung `bool m_draftOutward = false;` + `double m_draftAngle2 = 0.0;` (cho `TwoSides`).
   - **Thuật toán 2 tầng an toàn OCCT 7.9.0:**
     - Giới hạn góc đầu vào hợp lệ `|draftDeg| ∈ [0.0, 85.0]`; nếu `|draftDeg| < 1e-4` bỏ qua nhanh.
     - **Tầng 1 (Analytic Side Faces — Planar/Cylindrical/Conical):**
       - Tạo prism thẳng `BRepPrimAPI_MakePrism(baseFace, unitDir * depth)`.
       - Khởi tạo `BRepOffsetAPI_DraftAngle draft(prism)`.
       - Duyệt mọi `TopoDS_Face` của `prism`: nhận diện mặt bên (`SideWall`) bằng `BRepAdaptor_Surface`: mặt không phải `FirstShape()`/`LastShape()` của prism và vuông góc mặt sketch (`|dot(n_face, unitDir)| < 1e-3`).
       - Chỉ gọi `draft.Add(face, gp_Dir(unitDir), signedRad, neutralPln, Standard_True)` với `neutralPln = gp_Pln(startOrigin, unitDir)` cho các mặt thuộc kiểu `GeomAbs_Plane`, `GeomAbs_Cylinder`, `GeomAbs_Cone`, kiểm `draft.AddDone()` ngay sau mỗi lần `Add()`.
       - Nếu mọi mặt bên đều được `AddDone() == true`, gọi `draft.Build()` -> kiểm `draft.IsDone()`, `BRepCheck_Analyzer`, `volume > 1e-3`, và tỷ lệ thể tích hợp lý so với lăng trụ (với draft thu vào: `vol < prismVol`, draft mở ra: `vol > prismVol`).
     - **Tầng 2 (Fallback cho Spline/Ellipse hoặc khi `BRepOffsetAPI_DraftAngle` từ chối):**
       - Tính biên dạng mặt đỉnh tại `z = depth` bằng offset 2D (`BRepOffsetAPI_MakeOffset` với `GeomAbs_Intersection` hoặc `GeomAbs_Arc`, lượng dịch `offset = (draftOutward ? +1 : -1) * depth * tan(|draftRad|)`).
       - Nếu dây offset rỗng hoặc tự cắt (`apex collapse` — ví dụ hộp `20×20`, sâu `50 mm`, draft thu vào `30°` -> `50 * tan(30°) = 28.87 mm > 10 mm`): **trả về lỗi rõ ràng** `"Draft angle (30.0°) collapses profile before depth 50.0 mm"` (`ERR_DRAFT_APEX_COLLAPSE`), không sinh hình học hỏng.
       - Nếu dây đỉnh hợp lệ, dựng khối vát bằng `BRepOffsetAPI_ThruSections(Standard_True, Standard_True)` giữa dây đáy và dây đỉnh đã tịnh tiến `+depth * unitDir`.
     - Với `Symmetric` / `TwoSides`: dựng độc lập 2 nửa từ mặt trung hòa (neutral plane = sketch plane) rồi `BRepAlgoAPI_Fuse` + `ShapeUpgrade_UnifySameDomain` (hoặc đặt neutral plane chính giữa) để không bị lệch mặt chuẩn.
3. **(c) Bổ sung `Thin Feature` cho cả `Extrude` & `Revolve` + Dọn sạch Instant3D handle:**
   - Struct dùng chung ở L2 (`ExtrudeDraftAndThinOps.h`):
     ```cpp
     enum class ThinDirectionMode { OneDirection = 0, MidPlane = 1, TwoDirection = 2 };
     struct ThinFeatureSpec {
         bool enabled = false;
         ThinDirectionMode mode = ThinDirectionMode::OneDirection;
         double thickness1Mm = 2.0;
         double thickness2Mm = 2.0; // chỉ dùng khi TwoDirection
         bool reverseDirection = false;
         bool capEnds = false;      // tùy chọn bịt 2 đầu tạo hộp kín (chỉ cho closed loop)
         double capThicknessMm = 2.0;
     };
     ```
   - **Tự động kích hoạt thông minh (SOLIDWORKS UX):** Khi mở `Extrude` / `Cut` / `Revolve` trên một Sketch **chỉ có chuỗi nét hở** (`closedProfiles().empty()` nhưng có ít nhất 1 `SketchLine` / `SketchArc` non-construction), Tool tự động bật `thinEnabled = true` (`thickness1Mm = 2.0 mm`, `MidPlane` mặc định) -> Sketch hở chữ L/U/C tạo vách mỏng mượt mà ngay lập tức thay vì báo lỗi đỏ như `w2-01`!
   - **Thuật toán tạo mặt vách mỏng 2D (`buildThinProfileFaces`):**
     - Phân rã tất cả entity non-construction (`SketchLine`, `SketchArc`, `SketchCircle`) thành các chuỗi liên thông (open chains & closed loops).
     - Với **Open Chain** (ví dụ chữ L, chữ U, cung tròn hở):
       - Tính 2 offset biên song song ở khoảng `(dLeft, dRight)`:
         - `OneDirection`: `(0, +t1)` (hoặc `(-t1, 0)` khi `reverseDirection`).
         - `MidPlane`: `(-t1/2, +t1/2)`.
         - `TwoDirection`: `(-t2, +t1)`.
       - Tại các góc nối giữa 2 đoạn (Line-Line, Line-Arc, Arc-Arc): nối góc ngoài bằng **arc tròn bán kính `R_offset`** (hoặc miter cắt đỉnh khi góc nhọn `< 25°` tránh mũi nhọn vô hạn), cắt tỉa góc trong tại giao điểm thật (kiểm tra tự giao khi `t > R_arc_inner` -> báo lỗi rõ `"Thin wall thickness exceeds inner arc radius"`).
       - Đóng 2 đầu mút hở bằng 2 đoạn thẳng vuông góc tiếp tuyến tại đầu & cuối chuỗi -> thu được dây kín phẳng `TopoDS_Wire` -> `BRepBuilderAPI_MakeFace` -> `ShapeFix_Face` đảm bảo chuẩn orientation!
     - Với **Closed Loop** (ví dụ ống vuông / vành khuyên từ 1 hình chữ nhật kín hoặc vòng tròn kín):
       - Xây 2 dây biên ngoài `W_outer` và trong `W_inner` bằng `BRepOffsetAPI_MakeOffset` (`GeomAbs_Intersection` cho đa giác vuông góc sắc nét, fallback `GeomAbs_Arc`) -> tạo mặt có lỗ `BRepBuilderAPI_MakeFace(W_outer)` + `Add(W_inner.Reversed())`!
       - Kiểm tra `W_inner` không bị sụp về 0 (khi `t_inward >= inscribedRadius` -> báo lỗi rõ).
   - **Bổ sung cho `RevolveFeature`:**
     - Dùng chính `buildThinProfileFaces` khi `m_thinSpec.enabled` (kiểm tra mọi điểm mặt vách mỏng nằm cùng một phía trục quay `Revolve`, chặn trường hợp cắt ngang trục quay gây self-intersection!).
     - Thêm `m_mergeResult` (mặc định `true` khi có body mục tiêu, giữ `false` mặc định khi đọc file v2 cũ không có key này!), `m_mergeTargetBodyId`, và `m_angle2Deg` (Direction 2).
   - **Dọn sạch tay nắm Instant3D khi đóng lệnh / sketch hở (`w2-01`):**
     - Sửa `SelectOtherAndGestureController::refreshInstant3DHandle()` (`Instant3DAndGestureEvents.cpp:104-115`):
       - Chỉ vẽ Instant3D handle khi `ext->canBuildPreview()` (nghĩa là đã có closed profile hoặc `thinEnabled == true`), tránh hiện mũi tên kéo "ma" trên sketch đang lỗi!
     - Nối signal `SolidToolController::activeToolChanged` (khi chuyển về rỗng / cancel / commit) -> gọi `SelectOtherAndGestureController::refreshInstant3DHandle()` để xóa lập tức mọi tay nắm thừa khi bấm `✕` hoặc `Esc`.
4. **(d) Tự xoay camera mượt từ `Normal To` (2D Sketch) -> `Trimetric` khi sang 3D (`SketchTo3DCameraTransition`):**
   - Kích hoạt trong `SolidToolController::activateTool` / `activateToolForSketch` cho 3 lệnh: `part.extrude`, `part.cut_extrude`, `part.revolve` (và từ `PlaneContextToolbar` / `ToolFirstWorkflowCoordinator`).
   - Điều kiện kích hoạt (không gây chóng mặt nếu người dùng đã tự xoay 3D sẵn):
     - Tính vector hướng nhìn hiện tại `camViewDir = normalize(focalPoint - cameraPos)`.
     - Chỉ tự xoay khi camera đang gần vuông góc với mặt phẳng Sketch đang chọn (`|dot(camViewDir, sketchNormal)| > 0.94`, tức lệch `< 20°` so với `Normal To`).
   - Thuật toán xoay mượt (không giật frame, an toàn trong headless test):
     - Tính góc đích Trimetric tiêu chuẩn xoay từ `sketchNormal` (góc phương vị ~`35°`, góc ngẩng ~`28°` trong khung `(sketchU, sketchV, sketchNormal)`), giữ nguyên `focalPoint` và khoảng cách camera `dist` hiện tại.
     - Nội suy SLERP hướng camera bằng `QTimer` `16 ms` trong `220 ms` (14 bước cubic ease-out); tự hủy nếu người dùng chạm chuột xoay camera hoặc đóng lệnh; bỏ qua animation trong chế độ headless/offscreen.

---

### 2.5. B2-05 (P1) — Nâng cấp `Sweep`, `Loft`, `Rib` & `Section View 3D`

#### (a) Sweep — 1-Click `Circular Profile (Ø / Pipe Wall)` + Cạnh 3D làm Path + `Merge Result`
- **Mô hình Dữ liệu mới (`SweepFeature.h`):**
  - `enum class SweepProfileMode { SketchProfile = 0, CircularProfile = 1 };`
  - `SweepProfileMode m_profileMode = SweepProfileMode::SketchProfile;`
  - `double m_circularDiameterMm = 20.0;`
  - `double m_thinWallThicknessMm = 0.0;` (`> 0` tạo ống rỗng thành dày `t`, yêu cầu `2 * t < diameter - 0.2 mm`).
  - `std::vector<TopoRef> m_pathEdgeRefs;` + `IFeature* m_pathSourceBody = nullptr;` (cho phép chọn trực tiếp 1 hoặc nhiều cạnh 3D B-Rep nối tiếp làm đường dẫn `Path` mà không cần vẽ Sketch Path!).
  - `bool m_mergeResult = false;` + `IFeature* m_mergeTarget = nullptr;` (mặc định `false` cho v2 compat; trên UI `SweepTool` mặc định `true` khi Boss và có sẵn active body).
  - **Bất biến bảo toàn `test_stage0_core_foundation.cpp:217-226`:** Khi `SweepTool` ở mode `Cut`, giữ nguyên chuỗi lệnh tạo `SweepFeature` + `BooleanFeature(Cut)` qua `QUndoStack` để `sweepDoc.featureCount() == 3` và Undo về `1` không bị vỡ!
- **Thuật toán OCCT 7.9.0 (`SweepFeature::execute()`):**
  - **Dựng Spine Wire (`pathWire`):**
    - Nếu `!m_pathEdgeRefs.empty()` và `m_pathSourceBody`: phân giải từng `TopoRef` bằng `SolidEdgeSelector::resolveEdgeRef`, nối dây bằng `BRepBuilderAPI_MakeWire` + `ShapeFix_Wire` (tự sắp xếp nối đầu-đuôi cho chuỗi cạnh chọn bất kỳ thứ tự).
    - Nếu không: lấy từ `m_pathSketch` như cũ (hỗ trợ chuỗi `SketchLine` + `SketchArc` liên thông).
  - **Dựng Circular Profile tự động (1-Click):**
    - Lấy điểm đầu `P0` và tiếp tuyến đơn vị `T0` trên `pathWire` bằng `BRepAdaptor_CompCurve` tại `FirstParameter()`.
    - Xây đường tròn `gp_Circ(gp_Ax2(P0, gp_Dir(T0)), R_out)` -> `TopoDS_Wire outerCircWire`.
    - Gọi `BRepOffsetAPI_MakePipeShell pipe(pathWire)`:
      - `pipe.SetMode(Standard_False)` (Corrected Frenet — ổn định trên đường thẳng + cung phẳng).
      - `pipe.SetTransitionMode(BRepBuilderAPI_RoundCorner)` (nếu dây có góc gãy gắt giữa 2 đoạn thẳng -> ưu tiên bo tròn đều; nếu `Build()` thất bại -> tự fallback sang `BRepBuilderAPI_RightCorner` rồi `BRepBuilderAPI_Transformed`).
      - `pipe.Add(outerCircWire, Standard_False, Standard_True)` (`WithCorrection = true`).
      - `pipe.Build()` -> `pipe.MakeSolid()`.
    - **Nếu `m_thinWallThicknessMm > 0` (Hollow Pipe Sweep):**
      - Kéo dài tuyến tính hai đầu `pathWire` thêm `+1.0 mm` theo tiếp tuyến `-T0` và `+T1` để tạo `extendedInnerPathWire`, quét đường tròn bán kính `R_in = R_out - t` -> `innerSolid`.
      - Cắt lõi: `result = BRepAlgoAPI_Cut(outerSolid, innerSolid)` (`FuzzyValue = 1e-4`). Đảm bảo 2 đầu ống mở sạch, không coplanar Z-fighting!
  - **Pre-check góc gắt & bán kính cong (`ERR_SWEEP_SELF_INTERSECT`):**
    - Trước khi chạy sweep, kiểm tra mọi cung tròn (`GeomAbs_Circle`) trên `pathWire`: nếu `arcRadius <= R_out + 0.05 mm`, báo lỗi rõ `"Sweep radius exceeds path bend radius (R_pipe >= R_bend) — would self-intersect"`.
    - Kiểm tra `BRepCheck_Analyzer` + `volume > 1e-3`.

#### (b) Loft — Sửa rơi tiết diện giữa `>= 3` mặt + `Loft Connectors` + `Normal to Profile` + `Guide Curves`
1. **Sửa lỗi rơi tiết diện giữa trong `ParametricFeatureEditOps.cpp:198-210 & 333-344`:**
   - Hiện tại chỉ tạo 2 combo `__loftStartIdx` & `__loftEndIdx`, khi bấm Apply ghi đè `sections = {s0, s1}` làm mất sạch tiết diện thứ 3, 4...
   - Sửa bằng cách hiển thị đủ `N` hàng/chip tiết diện (`__loftSectionCount` + `__loftSection_0 .. __loftSection_{N-1}` hoặc danh sách Selection Chips giữ nguyên toàn bộ `sections.size()`, kèm nút `+ Add Section` / xóa chip riêng và lên/xuống thứ tự).
2. **Mô hình Dữ liệu mới (`LoftFeature.h`):**
   - `enum class LoftEndConstraint { None = 0, NormalToProfile = 1 };`
   - `LoftEndConstraint m_startConstraint = LoftEndConstraint::None;`
   - `LoftEndConstraint m_endConstraint = LoftEndConstraint::None;`
   - `double m_startTangentWeight = 1.0;` · `double m_endTangentWeight = 1.0;` (range `[0.2, 2.5]`)
   - `std::vector<double> m_connectorPhaseOffsets;` (tỷ lệ `[0.0, 1.0)` ứng với mỗi tiết diện `i`, mặc định `0.0` = auto min-twist alignment)
   - `std::vector<Sketch*> m_guideSketches;` (các đường dẫn hướng mở) + `std::vector<TopoRef> m_guideEdgeRefs;`
   - `bool m_mergeResult = false;` + `IFeature* m_mergeTarget = nullptr;`
3. **Thuật toán OCCT 7.9.0 (`LoftGuideAndConnectorOps.{h,cpp}`):**
   - **Auto-Untwist & Loft Connectors:**
     - Với mỗi tiết diện kín `i = 0 .. N-1`: tính pháp tuyến mặt phẳng tiết diện sao cho thuận chiều spine (`dot(normal_i, centroid_{i+1} - centroid_i) > 0`), đảo hướng wire nếu ngược.
     - Với `i = 0`: chọn điểm bắt đầu gốc tại đỉnh đầu tiên (hoặc tham số `u0`) cộng độ lệch `m_connectorPhaseOffsets[0]`.
     - Với `i >= 1`: tự tìm tham số `u_auto` trên wire `i` có khoảng cách Euclid nhỏ nhất tới điểm nối của wire `i-1` (giải bài toán gỡ xoắn tự động), sau đó dịch pha thêm `m_connectorPhaseOffsets[i]`.
     - Tái cấu trúc wire tại đúng điểm nối `(u_auto + phase_i) mod 1.0` (tách edge tại điểm cắt nội suy bằng `BRepBuilderAPI_MakeEdge(curve, uSplit, uEnd)` + `BRepBuilderAPI_MakeEdge(curve, uStart, uSplit)` hoặc xoay `gp_Ax2` cho đường tròn).
     - Xuất danh sách `std::vector<Eigen::Vector3d> resolvedConnectorPoints3D()` cho `LoftConnectorOverlay` hiển thị các chấm xanh nối đường đứt nét trên viewport — kéo chấm xanh dọc chu vi tiết diện sẽ cập nhật live `m_connectorPhaseOffsets[i]`!
   - **Start / End `Normal to Profile`:**
     - Bật `thru.SetSmoothing(Standard_True)`, `thru.SetParType(Approx_Centripetal)`, `thru.SetContinuity(GeomAbs_C2)`.
     - Nếu `m_startConstraint == NormalToProfile`: chèn thêm 1 wire phụ bản sao của Section `0` tịnh tiến dọc pháp tuyến tiết diện `0` về phía Section `1` một đoạn `eps = clamp(0.025 * dist(c0, c1) * m_startTangentWeight, 0.25, 3.0) mm`. Tương tự chèn wire phụ trước Section `N-1` khi `m_endConstraint == NormalToProfile`.
   - **Guide Curves:**
     - **1 Guide Curve (Centerline / Spine):** dùng `BRepOffsetAPI_MakePipeShell(guideWire)` (`SetMode(Standard_False)`) + `Add(wire_i)` dọc theo guide + `MakeSolid()`.
     - **2+ Guide Curves (Boundary Rails):** nội suy `K = 5` tiết diện trung gian mỗi khoảng `[i, i+1]`, khớp phép biến đổi phẳng (tịnh tiến + tỷ lệ + xoay 2D) sao cho mỗi tiết diện trung gian đi qua chính xác các điểm cắt `G_j(t)` của tất cả các đường dẫn hướng, rồi dựng khối qua `BRepOffsetAPI_ThruSections(Standard_True, Standard_False)` + `SetSmoothing(Standard_True)`. Nếu khoảng cách tối đa từ guide tới bề mặt vượt quá dung sai hoặc `BRepCheck_Analyzer` fail -> báo lỗi tường minh `ERR_LOFT_GUIDE_MISMATCH`.

#### (c) Rib — Hỗ trợ `SketchArc` + Pick UI + Preview nhẹ + Sửa triệt để Race sau khi bấm `✕`
1. **Hỗ trợ `SketchArc` lẫn `SketchLine` (`RibFeature.cpp`):**
   - Hiện tại `RibFeature.cpp:143-148` chỉ duyệt `m_sketch->lines()`.
   - Mở rộng thu thập chuỗi liên thông gồm cả `SketchLine` và `SketchArc` (non-construction).
   - Giữ đường biên trên là hình học chính xác (`GC_MakeArcOfCircle` cho cung tròn, đoạn thẳng cho `SketchLine`) thay vì xấp xỉ đa giác thô; phần đáy đùn hướng vào thân (`downDir`) kéo tới chạm thân `m_targetBody` (dùng hộp bao + cắt bởi mặt ngoài body hoặc đùn quá biên body rồi `Common` với bao kín vật thể trước khi `Fuse` theo hướng `materialDirection`), tránh rò chân gân ra ngoài tường vỏ!
   - Bổ sung `double m_draftAngleDeg = 0.0;` (áp dụng `ExtrudeDraftAndThinOps::applyDraft` lên 2 mặt hông của `webPrism` trước khi `Fuse`).
2. **Preview siêu nhẹ (tách `buildPreviewWebShape()` khỏi `Fuse`):**
   - `RibFeature::buildPreviewWebShape()` chỉ tạo riêng tấm gân `webPrism` (tốc độ `< 5 ms`), **không** chạy `BRepAlgoAPI_Fuse` + `ShapeUpgrade_UnifySameDomain` ở mỗi nhịp thay đổi thickness/flip! Chỉ khi Commit mới chạy `Fuse` vào `m_targetBody`.
3. **UI `RibTool`:**
   - Thêm Pick Slot / Dropdown `Sketch` (cho phép click chọn Sketch trực tiếp trên 3D hoặc Feature Tree) và `Target Body` + trường `Draft Angle (°)`.
4. **Sửa triệt để lỗi Race không mở lại được `Rib` sau khi bấm `✕` (`w2-09` / `w2-09b`):**
   - Nguyên nhân gốc đã phân tích từ chuỗi `SolidToolController::cancelActiveTool` + `onActiveToolChanged`:
     1. Trong `SolidToolController::onActiveToolChanged` (`SolidToolController.cpp:321-325`), `syncWrenchPreview()` (gọi `RibTool::buildPreviewShape()` nặng) bị gọi **TRƯỚC** `m_fusionShell->showFloatingCommandCard()`, nên nếu preview chậm/exception hoặc kích hoạt re-entrant event khi click nút ribbon ngay sau `cancelRequested`, Card không được hiển thị.
     2. Khi bấm nút `✕` trên `FloatingCommandCard`, `cancelRequested` đang phát đồng bộ trong `QPushButton::clicked` và có 5 controller cùng lắng nghe; đồng thời `SolidToolController::cancelActiveTool()` gọi `hideFloatingCommandCard()` lặp 2 lần (một lần trong `onActiveToolChanged("")`, một lần ở dòng 146) và chưa reset `m_inPlacePreviewActive` trước khi xóa preview.
   - **Khắc phục triệt để:**
     - Trong `SolidToolController::onActiveToolChanged`: gọi `m_fusionShell->showFloatingCommandCard()` **ngay sau `bindSchema` + `setValidationSummary`**, trước `syncWrenchPreview()` (và `RibTool` dùng preview nhẹ `webPrism`).
     - Dùng `Qt::QueuedConnection` hoặc guard `if (m_cancellingTool) return;` trong `cancelActiveTool()` để chống re-entrancy khi đóng card; chỉ ẩn card nếu `card->commandId() == cancelledCmdId` (không xóa nhầm card của tool mới vừa mở).
     - Khi hủy tool luôn gọi `refreshInstant3DHandle()` để dọn tay nắm và đảm bảo trạng thái Ribbon button không bị kẹt checked.
     - Viết unit test hồi quy riêng `testRibCancelReopenCycle()` xác minh: `activate(part.rib) -> cancel -> activate(part.rib) -> change thickness -> commit` qua 5 chu kỳ liên tiếp không mất Card hay treo trạng thái!

#### (d) Section View 3D — `Show Section Cap` + Direct Drag/Rotate Gizmo + Pick bất kỳ Mặt phẳng B-Rep / Datum
Toàn bộ triển khai trong module mới `src/app/SectionView3DCapAndGizmo.{h,cpp}` (`<= 420` dòng) được gọi từ `CadEvaluateAndSketchPlaneController.cpp` (giảm kích thước controller gốc xuống `~460` dòng):

1. **Tô đặc mặt cắt (`Show Section Cap` — checkbox mặc định `true`):**
   - **Thuật toán chống rò mặt cắt giả (CRITICAL):**
     - Chỉ cắt tạo nắp đặc trên các **khối đặc kín (watertight B-Rep solids)** trong `PartDocument::bodyRegistry().activeBodies()` và các **ống kín** trong `TubeFrameAssembly::members()` (từng body một độc lập!).
     - **TUYỆT ĐỐI KHÔNG** chạy `vtkContourTriangulator` lên STL scan thô (mesh hở/nhiều lỗ dễ tạo tam giác màng giả tràn khắp màn hình!).
     - Pipeline cho từng closed body `b`:
       1. Lấy `vtkPolyData` đã tessellate của body `b` (hoặc tessellate nhẹ bằng `BRepMesh_IncrementalMesh` nếu chưa cache).
       2. Chạy `vtkCutter` với đúng `vtkPlane` hiện tại -> thu tập đoạn giao cắt kín.
       3. Qua `vtkCleanPolyData` (tolerance `1e-4`) -> `vtkContourTriangulator` (đã xác nhận có sẵn trong VTK 9.3.1!) -> tạo `vtkPolyData` nắp mặt cắt kín sạch có lỗ (cắt qua lỗ Hole Wizard sẽ **tự chừa đúng lỗ trống** trên mặt cắt!).
       4. Render bằng `vtkActor` riêng với màu mặt cắt đặc trưng (ví dụ xanh lam nhạt/xám kim loại khác màu thân ngoài, tắt backface culling, bật `vtkMapper::SetResolveCoincidentTopologyToPolygonOffset()` + dịch vi lượng `+0.02 mm` dọc pháp tuyến mặt cắt để **triệt tiêu 100% Z-fighting**).
       5. Thêm viền đậm (`vtkActor` polyline từ output `vtkCutter`, line width `1.8px`) bao quanh mặt cắt cho độ tương phản CAD chuyên nghiệp cả trên `Photo Booth` lẫn `Dark Sky`.
2. **Tay kéo & Xoay trực tiếp trên 3D (On-Canvas Drag & Rotate Gizmo):**
   - Vẽ gizmo nhỏ gọn ngay tâm mặt cắt trên viewport:
     - **Mũi tên kéo tịnh tiến** dọc pháp tuyến mặt cắt -> kéo bằng LMB cập nhật `offsetMm` real-time (đồng bộ 2 chiều với SpinBox/Slider trên Card).
     - **2 vòng cung nhỏ (Pitch / Yaw)** quanh 2 trục `(U, V)` của mặt cắt -> kéo xoay nghiêng mặt cắt (`rotXDeg`, `rotYDeg`) theo góc tùy ý; nút `Reset Rotation` đưa về `0°`.
   - Khóa camera orbit trong lúc đang kéo tay nắm gizmo (giống cơ chế `Instant3D`), nhả chuột tự trả lại camera bình thường.
3. **Chọn bất kỳ Mặt phẳng B-Rep hoặc Datum Plane (`Pick Plane / Face`):**
   - Nâng cấp tùy chọn `Plane` trên Card Section View: `XY (Front)` | `XZ (Top)` | `YZ (Right)` | `Pick Face / Datum Plane`.
   - Khi bấm Pick Slot và click vào bất kỳ mặt phẳng B-Rep nào của khối rắn hoặc bất kỳ `ReferencePlane` nào (kể cả mặt nghiêng `45°` mới tạo ở `B2-03`): dùng `SolidRaycastHelper::raycastSolidBodyDetailed` + `ReferencePlaneVisualizer` lấy `(origin, normal)`, xoay mặt cắt khớp tức thì và hiển thị tên chip (ví dụ `Face @ Extrude1` hoặc `Plane1`).

---

## Phần 3 — Ma trận Edge-Cases OCCT / B-Rep & Tương thích Ngược

| # | Hạng mục | Edge Case nguy hiểm | Cách xử lý kỹ thuật bắt buộc | Tiêu chí kiểm chứng (TDD) |
|---|---|---|---|---|
| E1 | **B2-01 Cut** | Sketch có `2` đảo tách biệt (hoặc `1` chữ nhật có `1` lỗ tròn lồng trong) | Chọn 1 đảo -> chỉ cắt đúng đảo đó; chọn cả 2 đảo -> cắt cả 2; chọn rỗng -> cắt mọi đảo hợp lệ; hình lồng giữ nguyên lõi đảo | Thể tích còn lại khớp công thức lý thuyết sai số `< 1e-2 mm³` |
| E2 | **B2-01 Cut** | `Through All` (1 chiều) trên khối chữ U có 2 vách đối diện nhau, sketch nằm trên vách 1 | `Through All` chỉ đùn theo `+unitDir`, **không** cắt ngược về phía sau `-unitDir`; `Through All - Both` mới cắt cả 2 phía | Với vách sau ở `-Z`, `ThroughAll(+Z)` giữ nguyên vách sau (`vol` giảm đúng 1 vách), `ThroughAllBoth` cắt cả 2 vách |
| E3 | **B2-01 Cut** | `Flip Side to Cut` ở chế độ `Blind` (depth < chiều dày khối) | Dùng `slabBox` giới hạn đúng `[zStart, zEnd]` trừ `profileCutter` -> chỉ cắt phần ngoài biên dạng trong độ sâu `depth`, phần đế dưới `depth` vẫn nguyên vẹn! | Tạo bậc trụ nổi trên tấm đế; `BRepCheck_Analyzer == true`, `vol == vol_base_below + vol_boss_inside` |
| E4 | **B2-02 Hole** | Đổi chiều dày pát từ `10 mm -> 24 mm` hoặc sửa mặt nghiêng `37°` với Hole Wizard face-hosted | `HoleHostSupport` giải `TopoRef v2` + vận chuyển khung `(U, V, N)` bằng Rodrigues; lỗ & pháp tuyến tự chạy theo mặt mới | Tâm lỗ nằm trên mặt mới với khoảng cách `|dot(P - O_face, N)| < 1e-9 mm` (`0.000 mm`), góc trục `< 1e-6°` |
| E5 | **B2-02 Hole** | 2-Edge Offset trên pát đổi kích thước dài/rộng (`80×50 -> 120×70`), hoặc người dùng chọn nhầm 2 cạnh song song | 2 cạnh cắt nhau -> giải hệ 2×2 tự giữ nguyên `Dist1 = 15 mm, Dist2 = 12 mm` từ mép mới; 2 cạnh song song -> trả lỗi rõ, không chia `0` | Khoảng cách từ tâm lỗ tới cạnh 1 & cạnh 2 sau khi resize vẫn đúng `15.000 mm` & `12.000 mm` |
| E6 | **B2-02 Hole** | `DIN 3124 Wrench Clearance` trên lỗ đặt sát tường đứng / ống `TubeFrame` | Kiểm tra giao giữa hình trụ đầu tuýp DIN 3124 (theo `holeAxisOutward`) với cả B-Rep khác, thành vách chính nó và scan BVH -> báo đỏ `COLLISION` + khoảng va chạm `mm` | Test có tường chắn cách tâm lỗ `8 mm` với M10 (`R_socket = 12 mm`) -> phát hiện `collision == true` |
| E7 | **B2-03 Datum** | Click mặt khối `Extrude` nằm trước `Top Plane (XZ)` nền | Depth-sort `hitT`: B-Rep face (`t = 120`) < Backdrop plane (`t = 240`) -> chọn B-Rep face, chấm dứt xuyên thấu | Raycast test đặt khối trước `Top Plane` -> kết quả trả `Extrude` face, không trả `Top Plane` |
| E8 | **B2-03 Datum** | `Tangent to Cylinder` với mặt trụ nằm xiên 3D + `ReferencePlaneFeature` khi thân trụ đổi đường kính `R: 20 -> 35 mm` | Giải vector hướng kính vuông góc `axisD`, cập nhật vị trí tiếp tuyến khi `R` đổi | Khoảng cách từ mặt phẳng tới trục trụ luôn đúng `R` (`35.000 mm`), sai số `< 1e-6 mm` |
| E9 | **B2-03 Datum** | `Two Planes` song song khi tạo Axis, hoặc `Three Points` thẳng hàng khi tạo Plane | Kiểm `|n1 × n2| < 1e-5` và `|(p1-p0) × (p2-p0)| < 1e-5` -> trả lỗi cấu trúc, không tạo datum `NaN` | Validation `valid == false`, không crash, không thêm datum vào document |
| E10 | **B2-04 Draft** | Góc Draft lớn làm thu hẹp về đỉnh (`apex collapse`: tấm `20×20`, sâu `50 mm`, draft thu vào `30°`) | Kiểm `AddDone()` + kiểm dây offset không rỗng + `BRepCheck_Analyzer` + `vol > 0` -> trả `ERR_DRAFT_APEX_COLLAPSE` gọn gàng | `feature.isValid() == false`, thông báo lỗi rõ, không crash OCCT, `Undo` sạch |
| E11 | **B2-04 Thin** | Sketch hở chữ `L` hoặc chữ `U` có góc gãy `90°` hoặc có `SketchArc` bán kính nhỏ `R = 3 mm` nhưng `thickness = 8 mm` | Góc `90°` nối arc/miter sạch tạo 1 solid kín duy nhất; khi `t_inward >= R_arc` báo lỗi tường minh thay vì tạo mặt tự cắt | L-bracket `50×50`, dày `4 mm`, cao `20 mm` -> `BRepCheck == true`, thể tích đúng `±0.5%`; `t > R` trả lỗi an toàn |
| E12 | **B2-05 Sweep** | `Circular Profile Ø20` (hoặc ống rỗng `Ø20, t=2`) quét qua đường dẫn chữ L có góc gắt `90°` hoặc cung bo `R = 8 mm < R_pipe = 10 mm` | Góc `90°`: `RoundCorner` / `RightCorner` tạo khối hợp lệ; cung bo `R_bend <= R_out`: pre-check chặn ngay `ERR_SWEEP_SELF_INTERSECT`; ống rỗng dùng `extendedInnerPathWire` chống coplanar | Ống rỗng chữ L `BRepCheck == true`, thể tích khớp `π(R_out² - R_in²) * L`; cung `R < R_out` báo lỗi |
| E13 | **B2-05 Loft** | Loft 3 mặt phẳng (vuông -> tròn -> vuông xoay `45°`) + mở Edit Feature lại | Auto-untwist align pha seam + `Edit Feature` giữ nguyên đủ 3 tiết diện (không rớt mặt giữa!) | `sections.size() == 3` sau Edit, `BRepCheck == true`, không tự cắt, thay đổi `connectorPhase` không sập |
| E14 | **B2-05 Section** | Bật `Show Section Cap` khi trong scene có đồng thời: khối B-Rep đặc có lỗ khoan + ống `TubeFrame` + lưới scan STL hở có lỗ rách | Chỉ tạo nắp cho B-Rep solid & TubeFrame (bỏ qua STL hở); lỗ khoan trong B-Rep giữ rỗng trên nắp cắt; offset `+0.02 mm` chống Z-fighting | Cap polydata của khối có lỗ có diện tích `Area_box - Area_hole` (`±1%`), STL hở tạo `0` cap triangles |
| E15 | **Compat** | Mở lại file `.tcproj` v2 & v3 đã lưu từ Stage B-1 trở về trước + chạy toàn bộ `98/98` CTest | Mọi trường JSON mới optional với default khớp v2 cũ; `FeatureRegistry::allDefinitions().size() == 17` giữ nguyên; `VerifierLoop` miễn trừ `isDatumFeature()` khỏi `hasShape()` | `test_project_roundtrip_v2`, `test_stage2b_canonical_core_and_solver`, `test_web_p2_kernel_bridge`, `test_stage0_core_foundation` PASS nguyên vẹn không cần sửa test cũ |

---

## Phần 4 — Lộ trình 6 Lát cắt Dọc TDD (`B2-S1..B2-S6`) & Cổng Nghiệm thu `G-B2`

Chia làm **2 Đợt triển khai gọn an toàn** (mỗi lát cắt đều thực thi đủ chu kỳ `RED -> GREEN -> REFACTOR -> Guardrails -> Full Release CTest`):

- **Lệnh build & test chuẩn máy cục bộ (`C:/Users/PC/Documents/stl_CAD`):**
  - Build: `cmake --build out/vscode-build --config Release --target <Target> -j`
  - Unit Test đơn lẻ: `ctest --test-dir out/vscode-build -C Release -R <TestName> --output-on-failure`
  - Guardrails: `ctest --test-dir out/vscode-build -C Release -R ArchitectureGuardrailsTest --output-on-failure`
  - Hồi quy đầy đủ cuối mỗi đợt: `ctest --test-dir out/vscode-build -C Release --output-on-failure`

---

### ĐỢT 1 (P0 — Chốt lỗi cốt lõi & Nền tảng Datum B-Rep): `B2-S1` .. `B2-S3`

#### Lát cắt `B2-S1` (`B2-01` P0): `Extruded Cut` Multi-Island, `From Offset`, `Through All` 1/2 Chiều & `Flip Side to Cut`
- **Phạm vi file:**
  - Tách trước: `FeatureDefsSweepLoftRib.cpp` (tách từ `FeatureDefsSketchBased.cpp`), tạo `ProjectSerializerV2DatumAndSolidExtCodec.cpp` + `ExtrudeCutSchemaBuilder.{h,cpp}`.
  - Sửa: `CutExtrudeFeature.{h,cpp}`, `ExtrudeCutTool.{h,cpp}`, `FeatureDefsSketchBased.cpp`, `ProjectSerializerV2FeatureCodec.cpp`, `ParametricFeatureEditOps.cpp`, `SolidToolController.cpp`.
- **RED (viết test mới `tests/Unit/test_b2_s1_cut_extrude_parity.cpp` -> đăng ký `B2CutExtrudeParityTest`):**
  1. Multi-island: sketch 2 hình chữ nhật rời + 1 cặp lồng nhau -> chọn riêng đảo `[1]`, chọn cả `[0, 1]`, chọn rỗng -> kiểm thể tích & số face khớp chính xác, và `buildPreviewShape` khớp 100% với shape Commit.
  2. `Through All` (1 chiều `+Z`) vs `Through All - Both` (2 chiều `±Z`) trên khối chữ U có 2 vách.
  3. `From Offset = 4.0 mm` + `Blind Depth = 6.0 mm` -> kiểm hộp bao vùng khoét nằm đúng `[4, 10] mm`.
  4. `Flip Side to Cut` ở cả `Blind` (giữ đế dưới) lẫn `Through All` (cắt vành ngoài, giữ lõi trong).
  5. Round-trip `.tcproj` v2 cũ (không có key mới) + `.tcproj` v3 mới + `FeatureRegistry` (`solid.cut_extrude`) + `Undo/Redo`.
- **GREEN & REFACTOR:** Hiện thực mã sạch, đảm bảo mọi file `<= 500` dòng `.cpp`, chạy `B2CutExtrudeParityTest` + `test_project_roundtrip_v2` + `test_stage2b_canonical_core_and_solver` + `ArchitectureGuardrailsTest`.

#### Lát cắt `B2-S2` (`B2-02` P0): `Hole Wizard` Face-Hosted TopoRef v2, 2-Edge Offset, 2D Position Sketch, ISO 273 & 2-Tab Card
- **Phạm vi file:**
  - Tạo mới: `HoleWizardHostOps.{h,cpp}` (L2), `HoleWizardPositionOps.{h,cpp}` (L3).
  - Sửa: `HoleWizardFeature.{h,cpp}` (xóa dead code dòng 285-317), `FeatureDefsEdgeAndHole.cpp`, `ProjectSerializerV2DatumAndSolidExtCodec.cpp`, `PropertySchema.h`, `FloatingCommandCardCompact.cpp` (2-Tab Bar), `HoleWizardTool.{h,cpp}`, `SolidRaycastHelper.{h,cpp}` (`raycastSolidBodyDetailed`), `SolidToolController.cpp`, `SolidDirectPickExtended.cpp`.
- **RED (viết test mới `tests/Unit/test_b2_s2_hole_wizard_face_hosted.cpp` -> `B2HoleWizardFaceHostedTest`):**
  1. Bảng ISO 273 `Close / Normal / Loose` cho đủ `M5..M20` (kiểm chính xác đường kính lỗ khoan được đo từ mặt trụ kết quả B-Rep!).
  2. Face-hosted UV trên tấm phẳng & trên mặt nghiêng `37°`: đổi chiều dày `Extrude` `10 mm -> 26 mm` -> `PartDocument::recompute()` -> tâm lỗ & trục lỗ bám mặt mới với sai số `< 1e-6 mm` (`0.000 mm`), `BRepCheck_Analyzer == true`.
  3. `2-Edge Offset`: chọn mặt đỉnh + 2 cạnh vuông góc (`Dist1 = 15 mm`, `Dist2 = 12 mm`), đổi kích thước tấm `80×50 -> 120×70` -> lỗ tự dời giữ đúng `15.000 mm` & `12.000 mm` từ 2 mép mới; chọn 2 cạnh song song -> reject sạch.
  4. `PositionSketch2D` (`[Edit Positions in 2D Sketch]`): sketch chứa mảng `2×3 = 6` điểm gắn lên mặt chủ -> tạo đủ 6 lỗ đồng bộ; đổi chiều dày pát -> cả 6 lỗ chạy theo mặt chủ.
  5. Bảo toàn `DIN 3124 Virtual Wrench Clearance` (clear vs collision với thành vách) + tương thích ngược file `.tcproj` v2 cũ (static world coords) + round-trip `.tcproj` v3 mới.
- **GREEN & REFACTOR:** Kiểm tra `FloatingCommandCard` 2-Tab chiều cao `<= 330px`, chạy `B2HoleWizardFaceHostedTest` + `test_sweep_loft_and_hole_wizard` + `ArchitectureGuardrailsTest`.

#### Lát cắt `B2-S3` (`B2-03` P0): Raycast Khối 3D B-Rep/Tube & Tham số hóa Bộ 3 Reference Plane / Axis / Point + `Ctrl+Drag`
- **Phạm vi file:**
  - Tạo mới: `ReferenceDatumSolver.{h,cpp}` (L2), `ReferenceDatumFeatures.{h,cpp}` (L2), `PartDocumentDatumOps.cpp` (L2), `FeatureDefsDatum.cpp` (L2), `DatumBRepRefTypes.h` (L3), `DatumBRepPickController.{h,cpp}` (L4), `CtrlDragOffsetPlaneController.{h,cpp}` (L4), `StageB2SolidDatumWiring.{h,cpp}` (L4).
  - Sửa: `IFeature.h` (`isDatumFeature()`), `PartDocument.{h,cpp}`, `PartDocumentBodies.cpp`, `FeatureRegistry.{h,cpp}` (kênh `datumDefinitions()` giữ `allDefinitions() == 17`), `VerifierLoop.cpp` (miễn `hasShape()` cho datum feature), `ProjectSerializerV2DatumAndSolidExtCodec.cpp`, `SolidRaycastHelper.{h,cpp}`, `ScanConstructPlaneTool.{h,cpp}`, `ScanDatumPointLineTools.{h,cpp}`, `ScanDatumController.{h,cpp}`, `DatumSelectionCoordinator.cpp`, `SolidWorksInspireWiring.cpp` (`+2` dòng).
- **RED (viết test mới `tests/Unit/test_b2_s3_datum_brep_parametric.cpp` -> `B2DatumBRepParametricTest`):**
  1. Depth-sorted Raycast: khối `Extrude` đứng trước `Top Plane (XZ)` -> tia trúng mặt `Extrude` (không xuyên xuống `Top Plane`); ống `TubeFrameMember` -> tia trả đúng mặt trụ ống (`axisOrigin`, `axisDir`, `radiusMm`).
  2. `ReferencePlaneFeature`: 3-Ref chip solver (`Offset`, `MidPlane`, `Angle`, `ThreePoints`, `Tangent to Cylinder` song song/vuông góc/đi qua điểm). Sửa chiều dày `Extrude` hoặc đường kính trụ -> `ReferencePlaneFeature` tự dịch theo đúng `0.000 mm` sai số, kéo theo `Sketch` gắn trên Plane đó tự dịch theo!
  3. `ReferenceAxisFeature`: đủ 5 mode (`Cylindrical/Conical Face`, `Two Planes`, `Linear Edge`, `Two Points`, `Point & Face`) + negative test 2 mặt song song.
  4. `ReferencePointFeature`: đủ 4 mode mới (`Arc/Circle Center`, `Center of Face`, `Intersection`, `Along Curve %` tại `0%`, `25%`, `50%`, `100%`).
  5. `Ctrl+Drag` offset math & `QUndoStack` commit/undo; xác nhận `VerifierLoop` chấm `PASS` trên workspace có `ReferencePlaneFeature`, `test_web_p2_kernel_bridge` (`featureCount == 17`) vẫn PASS 100%, và `.tcproj` v3 round-trip giữ nguyên liên kết tham số.
- **Cột mốc cuối Đợt 1:** Chạy toàn bộ Release CTest (`101/101` PASS), `ArchitectureGuardrailsTest` (`0` vi phạm), sẵn sàng bàn giao/kiểm tra trung gian Đợt 1 (P0) trước khi sang Đợt 2 (P1).

---

### ĐỢT 2 (P1 — Hoàn thiện 3D Create & Section View 3D): `B2-S4` .. `B2-S6`

#### Lát cắt `B2-S4` (`B2-04` P1): `Extrude` UpToBody Flip + `Draft Angle` + `Thin Feature` (`Extrude` & `Revolve`) + Instant3D Clean + Camera Trimetric
- **Phạm vi file:**
  - Tạo mới: `ExtrudeDraftAndThinOps.{h,cpp}` (L2), `SketchTo3DCameraTransition.{h,cpp}` (L4).
  - Sửa: `ExtrudeFeature.{h,cpp}`, `RevolveFeature.{h,cpp}`, `CutRevolveFeature.{h,cpp}`, `ExtrudeCutTool.{h,cpp}`, `RevolveTool.{h,cpp}`, `FeatureDefsSketchBased.cpp`, `ProjectSerializerV2DatumAndSolidExtCodec.cpp`, `Instant3DAndGestureEvents.cpp`, `SolidToolController.cpp`, `StageB2SolidDatumWiring.cpp`.
- **RED (viết test mới `tests/Unit/test_b2_s4_extrude_draft_thin_revolve.cpp` -> `B2ExtrudeDraftThinRevolveTest`):**
  1. `Extrude` chế độ `UpToBody` với `flipDirection = false` chạm thân bên `+Z`, đổi `flipDirection = true` chạm thân bên `-Z` (khẳng định sửa dứt điểm `ExtrudeFeature.cpp:207`).
  2. `Draft Angle` (`5°` thu vào & `5°` mở ra trên khối vuông `40×40×30`): kiểm thể tích khớp công thức hình chóp cụt `h/3 * (A1 + A2 + sqrt(A1*A2))` sai số `< 0.5%`, `BRepCheck == true`; kiểm `Draft = 45°` sâu `30 mm` trên khối `20×20` -> trả lỗi `ERR_DRAFT_APEX_COLLAPSE` an toàn.
  3. `Thin Feature` (`OneDirection`, `MidPlane`, `TwoDirection`) cho `Extrude` trên: (i) sketch hở chữ `L`, (ii) sketch hở chữ `U` có `SketchArc`, (iii) sketch kín chữ nhật tạo ống vuông; và cho `Revolve` trên sketch nét hở tạo phễu/ống côn thành mỏng!
  4. `Revolve` thêm `mergeResult` + `angle2Deg` + `.tcproj v2/v3` round-trip.
  5. Camera transition helper: kiểm toán điều kiện `|dot(camDir, sketchNormal)| > 0.94` -> đích Trimetric giữ nguyên `focalPoint` & `distance`; kiểm Instant3D không phát handle trên sketch hở chưa bật Thin.

#### Lát cắt `B2-S5` (`B2-05a/b/c` P1): `Circular Sweep` + `Loft` 3+/Connectors/Normal/Guides + `Rib` Arc/Preview/Cancel-Race
- **Phạm vi file:**
  - Tạo mới: `LoftGuideAndConnectorOps.{h,cpp}` (L2), `LoftTool.cpp` (L3, tách từ `SweepLoftTools.cpp`), `LoftConnectorOverlay.{h,cpp}` (L4).
  - Sửa: `SweepFeature.{h,cpp}`, `LoftFeature.{h,cpp}`, `RibFeature.{h,cpp}`, `SweepLoftTools.{h,cpp}`, `RibTool.{h,cpp}`, `FeatureDefsSweepLoftRib.cpp`, `ProjectSerializerV2DatumAndSolidExtCodec.cpp`, `ParametricFeatureEditOps.cpp`, `SolidToolController.cpp`, `SolidToolPreviewAndViews.cpp`, `SolidDirectPickExtended.cpp`.
- **RED (viết test mới `tests/Unit/test_b2_s5_sweep_loft_rib.cpp` -> `B2SweepLoftRibTest`):**
  1. `Sweep` 1-Click `CircularProfile` (`Ø20` đặc & `Ø20, wall=2.0 mm` ống rỗng) trên path sketch chữ L + trên chuỗi cạnh 3D B-Rep (`pathEdgeRefs`) + `mergeResult = true`; negative test `R_bend < R_out` trả `ERR_SWEEP_SELF_INTERSECT`. Kiểm tra `test_stage0_core_foundation` (`SweepCut`) vẫn xanh!
  2. `Loft` 3 tiết diện (`Square -> Circle -> Rotated Square`):
     - Auto-untwist + thay đổi `connectorPhaseOffsets` -> `BRepCheck == true`, thể tích hợp lệ.
     - `Start/End Normal to Profile` -> góc tiếp tuyến bề mặt tại hai đầu lệch pháp tuyến `< 5°`.
     - `Guide Curve` (1 spine & 2 boundary rails) -> khoảng cách từ guide tới bề mặt loft `< 0.25 mm`.
     - Sửa lại tham số qua đường edit của `ParametricFeatureEditOps` -> giữ nguyên đủ `3` tiết diện (không rơi tiết diện giữa!).
  3. `Rib` trên `SketchArc` (gân cong) + `SketchLine` + `draftAngle = 2°` -> `buildPreviewWebShape()` chạy `< 50 ms` trả web tách biệt; Commit `Fuse` hợp lệ.
  4. Hồi quy `Rib` cancel/reopen race: `activate("part.rib") -> cancel -> activate("part.rib") -> propertyChange -> commit` lặp `5` chu kỳ -> luôn active Card hợp lệ và commit thành công.

#### Lát cắt `B2-S6` (`B2-05d` P1 & Gate `G-B2`): `Section View 3D` (Cap Fill + Gizmo + Face Pick) & Nghiệm thu Sống Cổng `G-B2`
- **Phạm vi file:**
  - Tạo mới: `SectionView3DCapAndGizmo.{h,cpp}` (L4), `tests/Unit/test_b2_s6_section_cap_and_e2e.cpp` (`B2SectionCapAndE2ETest`).
  - Sửa: `CadEvaluateAndSketchPlaneController.{h,cpp}` (tách phần Section ra file mới, hạ controller xuống `~460` dòng), `StageB2SolidDatumWiring.cpp`.
- **RED (`B2SectionCapAndE2ETest`):**
  1. `SectionCapBuilder` (pure VTK polydata test không cần cửa sổ GUI): cắt hộp đặc `60×40×30` có 1 lỗ trụ `Ø12` xuyên suốt -> `Show Section Cap` sinh nắp có diện tích `60*40 - π*6² ± 1%` (chừa đúng lỗ trống!).
  2. Truyền vào lưới STL hở (open sheet có lỗ) -> `SectionCapBuilder` tạo `0` tam giác nắp (chống màng giả!).
  3. Pick mặt nghiêng `45°` -> `SectionPlane` khớp chính xác `(origin, normal)`, drag offset `+10 mm` & xoay `Rotate X = 15°` cập nhật ma trận mặt cắt chính xác.
  4. Kịch bản E2E headless tổng hợp Stage B-2: tạo pát `Extrude` có `Draft 3°` -> tạo `ReferencePlane` offset `15 mm` từ mặt đỉnh -> tạo lỗ `Hole Wizard` face-hosted + 2-Edge Offset -> đổi chiều dày pát từ `12 -> 24 mm` -> xác nhận cả `ReferencePlane` lẫn `Hole Wizard` tự chạy theo với sai số `0.000 mm` -> lưu `.tcproj v3` -> nạp lại -> `VerifierLoop` PASS!
- **GREEN & REFACTOR + Cổng nghiệm thu sống `G-B2` (Windows Computer Use trên `TubeCAD.exe`):**

#### Kịch bản Nghiệm thu Sống Cổng `G-B2` (Computer Use trên `TubeCAD.exe` — `1366×768`, cả `Photo Booth` & `Dark Sky`)
Thực hiện đầy đủ 8 kịch bản kiểm chứng thật trên binary Release mới biên dịch, chụp ảnh lưu dưới `debug_output/stage-b-2/g-b2-live/`:
1. **G-B2.1 (`B2-01` Extruded Cut):** Vẽ tấm `80×60×20` + sketch có 2 đảo hình chữ nhật -> chọn 1 đảo, `From Offset = 3 mm`, `Through All` (1 chiều) -> kiểm bóng Preview trùng khít khối Commit; lặp lại bật `Flip Side to Cut` -> kiểm cắt phần ngoài đúng.
2. **G-B2.2 (`B2-02` Hole Wizard Face-Hosted):** Mở `Hole Wizard` -> xác nhận Card gọn 2 Tab (`Type | Positions & Wrench`), không tràn màn `1366×768`; chọn `M8`, ISO 273 `Close / Normal / Loose` -> click mặt đỉnh pát + 2 cạnh biên (`15 mm / 15 mm`), xác nhận hình trụ `DIN 3124 Virtual Wrench Clearance` hiển thị -> Commit -> sửa `Extrude1` chiều dày `20 -> 35 mm` -> **xác nhận lỗ tự bám mặt đỉnh mới ở `Z = 35 mm`, không trôi lơ lửng**; thử `[Edit Positions in 2D Sketch]` đặt 4 lỗ mảng -> Commit thành công.
3. **G-B2.3 (`B2-03` B-Rep Raycast & Reference Plane/Axis/Point):** Mở `Reference Plane`, click trực tiếp lên mặt khối `Extrude` nằm phía trước `Top Plane (XZ)` -> xác nhận Chip `First Ref` khóa đúng mặt khối (không xuyên xuống `Top Plane`); kiểm `Tangent to Cylinder` trên ống/trụ; giữ **`Ctrl + Drag`** trên `Top Plane` kéo lên `+30 mm` -> xác nhận tạo nhanh `Offset Plane` + `Ctrl+Z` hoàn tác sạch; kiểm `Reference Axis` (5 mode) & `Reference Point` (`Arc Center`, `Center of Face`, `Along Curve 50%`).
4. **G-B2.4 (`B2-04` Extrude Draft + Thin + Revolve + Camera):** Vẽ sketch nét hở chữ `L` trên `Front Plane` (`Normal To`) -> bấm `Extrude` -> xác nhận **camera tự xoay mượt sang Trimetric**, `Thin Feature` tự kích hoạt tạo pát chữ L không lỗi đỏ, nhập `Draft 5°` -> Commit thành công; kiểm `Extrude UpToBody` đảo `Flip Direction`; kiểm đóng lệnh `✕` không còn tay nắm Instant3D thừa.
5. **G-B2.5 (`B2-05a` Circular Sweep):** Chọn `Sweep` -> bật 1-Click `Circular Profile (Ø16, Wall 2 mm)` -> click cạnh 3D của khối hoặc path chữ L -> Commit ống rỗng sạch không cần vẽ sketch tròn phụ.
6. **G-B2.6 (`B2-05b/c` Loft 3+ & Rib):** Dựng `Loft` 3 tiết diện, kéo chấm xanh `Loft Connector` gỡ xoắn, bật `Normal to Profile`, Commit -> bấm `Edit Feature` xác nhận giữ nguyên đủ 3 tiết diện; mở `Rib` trên `SketchArc`, bấm `✕` rồi mở lại `Rib` ngay lập tức -> xác nhận Card mở ngay không treo race, Commit gân cong sạch.
7. **G-B2.7 (`B2-05d` Section View 3D):** Bật `Section View 3D` cắt ngang qua khối có lỗ khoan -> xác nhận **`Show Section Cap`** tô đặc sạch, chừa đúng lỗ khoan, không Z-fighting; kéo mũi tên gizmo trực tiếp trên 3D và xoay góc mặt cắt; bấm `Pick Face` chọn mặt nghiêng/Datum Plane mới tạo.
8. **G-B2.8 (Theme Parity & Non-Regression):** Chuyển qua lại giữa **`Photo Booth`** và **`Dark Sky`** ở `1366×768` kiểm tra độ tương phản Card 2-Tab, Reference Chips, Section Cap, Wrench Clearance và Loft Connectors; xác nhận toàn bộ Release CTest (`104/104` PASS) & `ArchitectureGuardrailsTest` (`0` vi phạm, `MainWindow.cpp == 380`).

---

## Phần 5 — Các Quyết định Thiết kế Then chốt Cần Chốt Trước Khi Mở Khóa Triển khai Code

Để việc triển khai Đợt 1 (`B2-S1..B2-S3`) và Đợt 2 (`B2-S4..B2-S6`) chạy xuyên suốt không phải dừng hỏi giữa chừng, kính mời anh chốt **5 quyết định thiết kế** sau (mỗi mục đều có đề xuất khuyến nghị):

1. **D1 — Hành vi đọc file `.tcproj` v2 cũ cho `CutExtrudeFeature` (`throughAll: true`):**
   - **Khuyến nghị:** Khi nạp file `.tcproj` v2 cũ có `"throughAll": true` nhưng **chưa có** key `"endCondition"`, tự map sang `ThroughAllBoth` để bảo toàn 100% hình học của các dự án cũ đã lưu; còn khi tạo mới hoặc chỉnh trong UI từ Stage B-2 trở đi, mặc định `"Through All"` ghi `"endCondition": "ThroughAll"` (1 chiều theo hướng mũi tên) và `"Through All - Both"` ghi `"ThroughAllBoth"` (2 chiều).
2. **D2 — Kênh đăng ký `ReferencePlaneFeature / ReferenceAxisFeature / ReferencePointFeature` trong `FeatureRegistry` & `VerifierLoop`:**
   - **Khuyến nghị:** Cho 3 Datum Feature kế thừa `IFeature` (`isDatumFeature() == true`) để tham gia trọn vẹn `DependencyGraph`, Rollback, Suppress, Undo/Redo và `.tcproj v3` `canonicalParams`; đồng thời lưu chúng trong `FeatureRegistry::datumDefinitions()` riêng (giữ `allDefinitions().size() == 17` để `test_web_p2_kernel_bridge.cpp` PASS nguyên vẹn không sửa test cũ) và miễn trừ điều kiện `hasShape()` trong `VerifierLoop` (vẫn kiểm `isValid()` và `WARN_DANGLING_TOPOREF`).
   - *Phương án thay thế:* Gộp thẳng vào `allDefinitions()` thành `20` feature và cập nhật assertion `== 17` -> `== 20` trong `test_web_p2_kernel_bridge.cpp`.
3. **D3 — Cơ chế `Show Section Cap` (Section View 3D):**
   - **Khuyến nghị:** Dùng `vtkCutter` + `vtkCleanPolyData` + `vtkContourTriangulator` (đã xác minh có sẵn trong VTK 9.3.1) chạy độc lập trên từng closed B-Rep body & TubeFrame member (bỏ qua STL mesh hở) để đạt tốc độ tương tác mượt `60 FPS` khi kéo gizmo mà vẫn chừa chính xác các lỗ khoan bên trong mặt cắt.
   - *Phương án thay thế:* Dùng OCCT `BRepAlgoAPI_Section` cắt B-Rep trực tiếp (chính xác hình học cao hơn nhưng chậm `50–200 ms/frame` khi kéo tay nắm trực tiếp).
4. **D4 — Ngưỡng tự động bật `Thin Feature` cho `Extrude` / `Revolve`:**
   - **Khuyến nghị:** Tự động bật `Thin Feature` (`MidPlane`, mặc định `2.0 mm`) khi người dùng gọi `Extrude` / `Revolve` trên Sketch **chỉ có nét hở** (giống SOLIDWORKS); với Sketch đã có biên dạng kín, `Thin Feature` mặc định `OFF` (người dùng chủ động tick bật khi muốn tạo ống/vách rỗng).
5. **D5 — Nhịp triển khai & Kiểm duyệt giữa 2 Đợt:**
   - **Khuyến nghị:** Triển khai liên tục **Đợt 1 (P0: `B2-S1..B2-S3`)**, chạy full CTest + guardrails báo cáo checkpoint ngắn; sau đó nối tiếp **Đợt 2 (P1: `B2-S4..B2-S6` + nghiệm thu sống Computer Use Cổng `G-B2`)** để khép kín trọn bộ Stage B-2.
