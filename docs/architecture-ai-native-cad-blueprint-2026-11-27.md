# Kiến Trúc TubeCAD Dual-Native: Hệ Thống CAD Cơ Khí Chuẩn SOLIDWORKS & Lõi Native AI Tiến Hóa Liên Tục

- **Ngày lập:** `2026-11-27`
- **Phiên bản:** `1.0 — Deep Architectural Audit & Strategic Design Blueprint`
- **Chế độ thực hiện:** **100% READ-ONLY đối với mã nguồn/CMake** (đối chiếu trực tiếp `572` file C++ first-party, `32` ratchets, `73/73` bài `CTest`, Private SDK `OCCT 7.9.0 + VTK 9.3.1 + Qt 6.8.3 + Eigen 3.4.0`, bộ đặc tả `docs/scan-cad-ecosystem-spec/00..11`, và `13` bài báo khoa học AI-Native CAD `2021–2026` trong `docs/AI_native_cade_paper/`).
- **Trạng thái nền đối chiếu:** [UPGRADE_STATUS.md](upgrades/mini-cad/UPGRADE_STATUS.md) (`P4_GATE_G3_COMPLETE_AWAITING_P5_APPROVAL` — đã đóng Gates `G0..G3`, `INS-SW-01..08`, `A1..A5`, `UX Wave 1 & 2`, `MainWindow.cpp = 380 < 400`).

---

## Tóm Tắt Điều Hành (Executive Summary)

**TubeCAD** đang sở hữu một vị thế kỹ thuật hiếm gặp so với cả các phần mềm CAD thương mại lâu đời lẫn các dự án AI-CAD học thuật mới nổi:
1. Nhờ kỷ luật phân tầng 1 chiều được khóa cứng bằng CMake và [check_guardrails.ps1](../.agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1) (`legacyCoreVtkAllowlist = []`, `0` vi phạm), toàn bộ 6 thư viện Tầng 1–2 (`TubeCAD.Geometry`, `TubeCAD.Scan`, `TubeCAD.Solver`, `TubeCAD.Parametric`, `TubeCAD.Model`, `TubeCAD.TubeCore`) **đã tách sạch 100% khỏi `VTK` và `QtWidgets`**.
2. Quan trọng hơn, TubeCAD đã có sẵn một dàn **Oracle toán học giải tích & kiểm định chế tạo (Shop-Floor DFM)** chạy headless ở tốc độ mili-giây (`ScanBvh` `0.0049 ms/ray`, `fitPlaneIrls`, `fitCylinderRansacLm`, `extractStudBolt`, `SolveSpace`, `TubeNotchEngine` Laser 4 trục bù thành trong `ID` `pen = 0.000 mm`, `BentTubeValidator`, `VirtualWrenchClearanceChecker` DIN 3124, `StlCollisionClearanceMap`, `TigTorchClearanceChecker` 24 điểm, `FlatPlateDxfExporter` R12). Trong kỷ nguyên AI hậu `cadrille` (ICLR 2026) và `CADCodeVerify` (ICLR 2025), **chính bộ Verifier vật lý/chế tạo tất định này là tài sản quý giá nhất** để dẫn đường và kiểm soát mọi mô hình LLM/VLM.

Tuy nhiên, khảo sát sâu mã nguồn C++ thực tế cho thấy **8 điểm nghẽn kiến trúc cụ thể (`G-01..G-08`)** — nổi bật là tình trạng *Split-Brain 4 ốc đảo dữ liệu* (khiến khung ống Tab 4 và trạng thái chuẩn hóa Scan chưa được lưu vào `.tcproj`), lỗi thứ tự tô-pô bất định do `std::unordered_map` trong `DependencyGraph`, lỗi `AddSolidFeatureCommand` lạm dụng cờ `isSuppressed` gây nguy cơ xóa mất feature người dùng đang Suppress, biến tĩnh toàn cục không an toàn luồng cộng lệnh `abort()` trong `SolveSpace`, và giới hạn của `TopoRef` v1 khi người và AI cùng chỉnh sửa cây lịch sử.

Bản thiết kế này định hình kiến trúc **Dual-Native ("Một Hạt Nhân — Hai Giao Diện Đẳng Cấp")** qua **4 trụ cột**:
1. **Hợp nhất trạng thái về `CadWorkspaceDocument` (Tầng 2) & Tất định hóa DAG:** Đưa dữ liệu Scan Reference, Datum, Sketch bám mặt khối 3D (`hostSupport`), Solid Features và Tube/Notch/Gusset/Tab&Slot vào chung một đồ thị phụ thuộc tất định (`std::priority_queue`), lưu trọn vẹn trong `.tcproj` v3.
2. **Eo thắt Giao dịch Chuẩn ("Write Once, Dual-Native"):** Mọi thao tác chuột (`FloatingCommandCard`), kéo trực tiếp (`Instant3D`, `Sketch`) và tác tử AI (`Stepwise MCP Tools` + `TubeScript` Pythonic Macro DSL) đều biên dịch qua **`IFeatureDefinition` + `ParamSpecSchema`** về cùng một **`CadTransaction` AST** và hội tụ vào **1 `QUndoStack` duy nhất**. Tắt AI đi (`L0`), TubeCAD vận hành như một CAD cơ khí offline chuẩn SOLIDWORKS nhanh, nhẹ, chính xác `0.01 mm`.
3. **Giác quan Không gian Chuẩn hóa (`CadContextSnapshot` v1) & Hộp cát Đa Tiến Trình (`tubecad_worker`):** Đóng gói đồ thị tô-pô có hướng kiểu `BRepNet` (`Convex/Concave/Smooth`), ảnh chiếu trực giao đa chế độ (`VTK Offscreen FBO` trên Desktop + `CpuOrthoIdShader` & `OCCT TKHLR` SVG trên Headless Worker/CI), truy vấn giải tích `Point2CAD` trên STL và chẩn đoán `SolveSpace`/OCCT/DFM qua giao thức `NamedPipe / MCP JSON-RPC`. Nhờ đó, **mỗi khi thế hệ LLM/VLM mới ra đời, chỉ cần nâng cấp tiến trình `tubecad-ai-sidecar` bên ngoài với `0` dòng sửa nhân C++**.
4. **Vòng lặp Tiến hóa Hàng ngày (`FlightRecorder` `.tctrace` + `AI-CAD Eval Suite`):** Tự động thu thập *Golden Traces* và cặp đối chiếu *DPO* tự nhiên từ thao tác `Commit / Undo / Edit` hàng ngày mà không làm trễ khung hình `60 FPS`, đồng thời vận hành `40` bài benchmark `L1..L4` song hành cùng `73+` bài `CTest` với cam kết **`0` regression cho CAD truyền thống**.

---

## Phần 1. Audit Thực Trạng Core Hiện Tại (Code-Grounded Gap Analysis)

### 1.1. Năm lợi thế kiến trúc sẵn có trong mã nguồn TubeCAD

1. **Ranh giới 4 tầng một chiều đã được kiểm chứng tự động bằng máy:**
   - [07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md](scan-cad-ecosystem-spec/07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md) và [guardrails_baseline.json](../.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json) khóa cứng `strictNoGuiOrVtkPrefixes` trên toàn bộ `Geometry`, `Solver`, `Parametric`, `Model`, `Scan`, `Kernel`, `TubeCore` (trần file mới `.cpp <= 550`, `.h <= 220` dòng; `MainWindow.cpp` đã rút từ `3,866` xuống `380` dòng).
2. **Nền tảng Scan-to-CAD giải tích khớp triết lý `Point2CAD` (CVPR 2024):**
   - Trong [Point2CAD](AI_native_cade_paper/05_2024_CVPR_Point2CAD_Reverse_Engineering_PointClouds_2312.04962.pdf) (tr. 3–4, Bảng 5 tr. 8), nhóm tác giả ETH Zürich chứng minh kiến trúc **Hybrid Analytic–Neural** (chỉ dùng AI gợi ý phân vùng, còn khâu khớp mặt cơ bản và cắt giao tuyến giữ nguyên toán giải tích chính xác) vượt xa mạng End-to-End thuần học sâu (`F-score = 0.641..0.836` so với `0.379`).
   - Tầng 1 `libs/TubeCAD.Scan/` đã hiện thực hoàn chỉnh lớp toán giải tích này trên lưới gốc bất biến [ImmutableRawMesh.h](../libs/TubeCAD.Scan/include/TubeCAD/Scan/ImmutableRawMesh.h): cây [ScanBvh.h](../libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanBvh.h) (`0.0049 ms/ray` trên `PG1_aligned.stl` `7.33M` tam giác), [LiveSectionSlicer.h](../libs/TubeCAD.Scan/include/TubeCAD/Scan/LiveSectionSlicer.h) (`0.69 ms/slice`), [ScanRegionGrowing.h](../libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanRegionGrowing.h) (chống xuyên vách tôn `Anti-Bleed`), và [ScanPrimitiveFitter.h](../libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanPrimitiveFitter.h) (`fitPlaneIrls` Huber IRLS, `fitCylinderRansacLm` 5-DOF Levenberg–Marquardt, `extractStudBolt`, `fitSphereIrls`).
3. **Dàn Oracle Kiểm định Gia công & Lắp ráp (Shop-Floor DFM) hiếm có ở Tầng 2:**
   - **Uốn ống CNC:** [BentTubeValidator](../libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeFrameModel.h#L98-L101) kiểm tra tức thì `ERR_MIN_CLAMP_VIOLATION`, `ERR_BEND_OVERLAP` theo thư viện khuôn `TubeDieCatalog` và xuất bảng `YBC/LRA`.
   - **Ngàm cắt Laser 4 trục:** [TubeNotchEngine.h](../libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeNotchEngine.h) đảm bảo bù thành trong `ID` không lẹm (`minInnerWallPenetrationMm == 0.000 mm`, sai số lắp ghép `<= 0.032 mm`) cùng [AutoNotchSolver.h](../libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/AutoNotchSolver.h) phân cấp 3 tầng.
   - **Không gian dụng cụ & Va chạm thực địa:** [VirtualWrenchClearanceChecker](../libs/TubeCAD.Model/include/TubeCAD/Model/Features/HoleWizardFeature.h#L54-L63) (khẩu tuýp DIN 3124), [StlCollisionClearanceMap](../libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeDfmClearance.h#L65-L72) (bắt giao cắt cạnh CAD–BVH chính xác), [TigTorchClearanceChecker](../libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeDfmClearance.h#L107-L116) (quét 24 điểm góc $15^\circ$, góc nghiêng mỏ $\beta \in [45^\circ, 75^\circ]$), và [FlatPlateDxfExporter.h](../libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/FlatPlateDxfExporter.h) (`ERR_NOT_A_FLAT_PLATE`).
4. **Hạ tầng Schema, Biểu thức Có Đơn vị & Phân xử Bắt điểm 5 Tầng:**
   - [PropertySchema.h](../libs/TubeCAD.App/include/TubeCAD/App/Commands/PropertySchema.h) đã có `NumericExprParser` tính biểu thức kèm quy đổi đơn vị (`mm`, `inch`, `deg`), [InteractionCoordinator.h](../libs/TubeCAD.App/include/TubeCAD/App/Commands/InteractionCoordinator.h) quản lý máy trạng thái lệnh, và [SelectionArbitrator.h](../libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionArbitrator.h) tách rõ 5 tầng ưu tiên cùng `selectOtherByRayDepth` (`INS-SW-05`).
5. **Private SDK đã biên dịch sẵn các thư viện cần thiết cho Giác quan AI:**
   - Kiểm tra trực tiếp `out/mini-cad-sdk/20261108_p1_01/` xác nhận đã có sẵn `vtkIOImage-9.3.lib` (`vtkPNGWriter.h`, `vtkWindowToImageFilter.h`), `TKHLR.lib` (chiếu nét khuất B-Rep chính xác) và `TKXCAF.lib` (STEP Assembly giữ tên & màu sắc) — không cần biên dịch lại SDK.

---

### 1.2. Tám điểm nghẽn kiến trúc ở mức Class/Interface C++ (`G-01 .. G-08`)

#### `G-01` — Split-Brain 4 ốc đảo trạng thái & rơi dữ liệu khi lưu dự án `.tcproj`
- **Dẫn chứng mã nguồn:**
  - [ProjectPersistenceController.cpp](../src/app/ProjectPersistenceController.cpp#L174-L206): Hàm `saveV2Project()` chỉ truyền `*m_deps.partDocument` và nhánh legacy `m_deps.rollCageProject` vào `ProjectSerializerV2::saveToFile()`.
  - Toàn bộ khung ống thế hệ mới của Tab `4. Tube Frame` nằm trong `TubeFrameController` / [TubeToolSession.h](../libs/TubeCAD.App/tools/tube/TubeToolSession.h#L48) (`TubeCore::TubeFrameAssembly`) và toàn bộ trạng thái chuẩn hóa lưới quét của Tab `1–2` nằm trong [ScanToolState.h](../libs/TubeCAD.App/tools/scan/ScanToolState.h#L69-L95) (`ScanTransform`, `cropBox`, `hiddenTriangleFlags`, `ScanSessionDatum`) **đang nằm ở bộ nhớ phiên Tầng 4 và KHÔNG được lưu vào `.tcproj`**.
  - [TubeFabTools.cpp](../libs/TubeCAD.App/tools/tube/TubeFabTools.cpp#L299-L301): `CornerGussetTool` nướng bản mã thành `ImportedBodyFeature` tĩnh (mất liên kết tham số khi dời ống), còn `TabAndSlotTool` ghi đè trực tiếp `member.notchedShape` ngoài đồ thị DAG.
  - [ExtrudeFeature.h](../libs/TubeCAD.Model/include/TubeCAD/Model/Features/ExtrudeFeature.h#L109): Chế độ `UpToBody` tới ống Roll Cage lưu bản sao chết `TopoDS_Shape m_upToBodyShape` thay vì ID đối tượng tham số.
- **Hệ quả:** Mở lại file `.tcproj` làm mất khung ống Tab 4 và mất phép căn `3-2-1` của lưới STL; đồng thời AI không thể chụp hay fork toàn bộ thiết kế từ một đối tượng Document duy nhất.

#### `G-02` — Lỗ hổng tuần tự hóa tham số trong `ProjectSerializerV2`
- **Dẫn chứng mã nguồn:**
  - [ProjectSerializerV2.cpp](../libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2.cpp#L177-L181): Vòng lặp lưu feature viết `if (feat && !feat->isSuppressed())` $\rightarrow$ **mọi feature người dùng đang chủ động Suppress bị xóa vĩnh viễn khi bấm Save!** Đồng thời vị trí thanh `m_rollbackIndex` ([PartDocument.h](../libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h#L162)) không được lưu, và mảng `ProjectMetadataV2::topoRefs` ở root JSON ([ProjectSerializerV2.cpp](../libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2.cpp#L196-L208)) là mã chết không được nối dữ liệu.
  - [ProjectSerializerV2FeatureCodec.cpp](../libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2FeatureCodec.cpp#L150-L169): `FilletFeature` và `ChamferFeature` không lưu `m_edgeRefs`, `m_tangentPropagation`, `m_chamferMode`, `m_distance2`, `m_flipFaces` (khi đọc lại tự bật `All Solid Edges = true` làm biến dạng chi tiết!).
  - Cùng file codec: `ExtrudeFeature` thiếu chế độ `UpToBody`, `m_selectedProfileIndices`, `m_fromOffsetMm`, `m_mergeResult` (và tại [ExtrudeFeature.cpp](../libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp#L131-L139), nhánh `UpToStl` có lệnh `break` sớm ở mặt đầu tiên làm rơi các contour thứ $2 \dots N$); `RevolveFeature` / `CutRevolveFeature` rơi `m_selectedProfileIndices` và nướng cứng `Picked Axis` thành `gp_Ax1` tĩnh; `HoleWizardFeature` ([ProjectSerializerV2AdvancedCodec.cpp](../libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2AdvancedCodec.cpp#L101-L114)) rơi `m_extraEntryPointsWorld`.

#### `G-03` — Thứ tự `recomputeOrder()` và `bodyId` bất định theo bảng băm (`Non-Deterministic DAG`)
- **Dẫn chứng mã nguồn:**
  - [DependencyGraph.h](../libs/TubeCAD.Parametric/include/TubeCAD/Parametric/DependencyGraph.h#L94-L95) dùng `std::unordered_map<int, IParametricObject*> m_objects` và `std::unordered_map<int, std::unordered_set<int>> m_dependents`.
  - [DependencyGraph.cpp](../libs/TubeCAD.Parametric/src/DependencyGraph.cpp#L93-L134) nạp các nút `inDegree == 0` vào `std::queue<int>` theo thứ tự bucket băm bộ nhớ; sau đó [PartDocumentBodies.cpp](../libs/TubeCAD.Model/src/Documents/PartDocumentBodies.cpp#L263-L342) duyệt `recomputeOrder()` để cấp tuần tự `bodyId = m_nextBodyId++` (`1, 2, 3...`).
- **Hệ quả:** Với dự án có từ 2 khối độc lập trở lên, thứ tự cấp phát `SolidBody #1`, `SolidBody #2` có thể tráo đổi giữa các lần nạp lại hoặc giữa tiến trình chính với tiến trình Sandbox của AI, làm lệch toàn bộ `TopoRef.bodyId` và nhãn `"B1"`, `"B2"`.

#### `G-04` — Giới hạn của `TopoRef` v1 & gãy liên kết mặt/cạnh khi người và AI cùng sửa mô hình
- **Dẫn chứng mã nguồn:**
  - [TopoRef.h](../libs/TubeCAD.Model/include/TubeCAD/Model/Core/TopoRef.h#L31-L76) & [TopoRef.cpp](../libs/TubeCAD.Model/src/Core/TopoRef.cpp#L172-L243): Dù struct `TopoRef` có khai báo `creatorFeatureId` và `sketchEntityId`, hàm `TopoRefResolver::resolveFace()` hiện chỉ chấm điểm theo khoảng cách trọng tâm, tích vô hướng pháp tuyến và tỉ số diện tích trên khối hiện hành mà chưa có đồ thị lịch sử `BRepTools_History` (`Modified / Generated`). (Riêng `FilletFeature.cpp:158-175` đã gọi `fillet.Generated(e)` để tô sáng mặt preview ở Wave 2, nhưng chưa lưu thành lịch sử tô-pô dùng chung).
  - [SolidEdgeSelector.cpp](../libs/TubeCAD.Model/src/Core/SolidEdgeSelector.cpp#L50-L60): Hàm `computeEdgeSignature()` lấy đạo hàm bậc nhất `crv.D1(uMid, pMid, d1)` tại điểm giữa tham số. Đối với **cạnh đường tròn kín (`GeomAbs_Circle` — miệng lỗ khoan, đầu ống/trụ)**, tiếp tuyến tại $u = \pi$ phụ thuộc vào hướng trục phụ `XDirection` tùy ý của OCCT; chỉ cần OCCT xoay seam đi $90^\circ$ sau một phép Boolean ở thượng nguồn (dù tâm và bán kính lỗ giữ nguyên tuyệt đối), tích vô hướng bằng $0 < 0.85$ khiến `Fillet/Chamfer` báo mất cạnh! Ngoài ra ngưỡng dịch chuyển cạnh đang gán cứng `max(15.0 mm, 0.75 * refLen)` khiến việc đổi chiều dài bản mã từ `60 mm` lên `150 mm` cũng làm rớt cạnh bo ở đầu tấm.
  - [OffsetFaceFeature.h](../libs/TubeCAD.Model/include/TubeCAD/Model/Features/OffsetFaceFeature.h#L70) và [ShellFeature.h](../libs/TubeCAD.Model/include/TubeCAD/Model/Features/ShellFeature.h#L67) vẫn lưu chỉ số mảng thô `int m_faceIndex` (`TopExp::MapShapes`), còn [SketchSessionController.cpp](../src/app/SketchSessionController.cpp#L373-L394) khi tạo Sketch trên mặt phẳng khối 3D chỉ chép tĩnh tọa độ `Geometry::Plane` mà không lưu `TopoRef` mặt đỡ.

#### `G-05` — Biến toàn cục không an toàn luồng & lệnh `abort()` trong `SolveSpace`, `OCCT STEP` và `qDebug()`
- **Dẫn chứng mã nguồn:**
  - [lib.cpp](../libs/TubeCAD.Solver/thirdparty/solvespace/src/slvs/lib.cpp#L14-L31) & [dòng 1115–1122](../libs/TubeCAD.Solver/thirdparty/solvespace/src/slvs/lib.cpp#L1115-L1122): Bộ giải `libslvs` ghi trực tiếp vào **3 biến toàn cục tĩnh cấp tiến trình (`SolveSpace::SK`, `static System SYS`, `static ParamSet dragged`)** và dọn vùng nhớ tạm toàn cục `Platform::FreeAllTemporary()`. Chạy song song 2 `Sketch::solve()` trên `QThreadPool` sẽ gây **data race và hỏng heap tức thì**.
  - Đặc biệt nguy hiểm: tại [lib.cpp](../libs/TubeCAD.Solver/thirdparty/solvespace/src/slvs/lib.cpp#L16-L19), `Platform::FatalError()` gọi thẳng **`abort()`**! Nếu AI thử nghiệm một tổ hợp ràng buộc dị thường trên luồng nền trong cùng tiến trình, toàn bộ cửa sổ `TubeCAD.exe` của kỹ sư sẽ sập ngay lập tức.
  - [StepPartExporter.cpp](../libs/TubeCAD.Model/src/Persistence/StepPartExporter.cpp#L58-L68): `Interface_Static::SetCVal("write.step.unit", ...)` sửa bảng tĩnh toàn cục của OCCT; còn [DependencyGraph.cpp](../libs/TubeCAD.Parametric/src/DependencyGraph.cpp#L21-L136) bắn `qDebug()` dày đặc trong mỗi lần `recompute()`.

#### `G-06` — Phân mảnh 5 `CommandRegistry`, 3 giao diện `Metrics` & các đường vòng ngoài Schema
- **Dẫn chứng mã nguồn:**
  - [MainWindowWorkbenchWiring.cpp](../src/app/MainWindowWorkbenchWiring.cpp#L188-L222): 5 Controller (`Solid`, `ScanPrep`, `ScanDatum`, `SketchFab`, `TubeFrame`) khởi tạo **5 `CommandRegistry` và 5 `InteractionCoordinator` tách biệt**, nối với nhau bằng hàm đóng `cancelOthers` thủ công.
  - 3 giao diện preview/metrics không tương thích: [ISolidToolMetrics](../libs/TubeCAD.App/tools/solid/SolidToolHelpers.h#L28-L41), [IScanToolMetrics / ISketchToolMetrics](../libs/TubeCAD.App/tools/scan/ScanToolState.h#L38-L47), và [ITubeToolMetrics](../libs/TubeCAD.App/tools/tube/TubeToolSession.h#L38-L45).
  - [ParametricFeatureEditOps.cpp](../src/app/ParametricFeatureEditOps.cpp#L69-L525) phải viết lại `525` dòng `dynamic_cast` cho 15 loại feature để mở thẻ `Edit Feature`; trong khi [Instant3DManipulatorCommit.cpp](../src/app/Instant3DManipulatorCommit.cpp#L371-L455) và [SketchConstraintController.cpp](../src/app/SketchConstraintController.cpp#L93-L250) (vẫn còn dùng hộp thoại modal và chưa đưa hết thao tác gán ràng buộc vào `QUndoStack`) biến đổi mô hình trực tiếp mà không đi qua bộ mô tả tham số chung.

#### `G-07` — Xung đột chí mạng giữa `Undo` và `User Suppress` trong `AddSolidFeatureCommand`
- **Dẫn chứng mã nguồn:**
  - Khác với `Instant3DAddFeatureUndoCommand` ([Instant3DManipulatorCommit.cpp](../src/app/Instant3DManipulatorCommit.cpp#L305-L310)) dùng `detachFeatureForUndo()`, lớp [AddSolidFeatureCommand](../libs/TubeCAD.App/tools/solid/SolidToolHelpers.h#L177-L207) (được dùng bởi toàn bộ 14 công cụ Solid) và `CommitCornerGussetCommand` cài đặt `undo()` bằng cách gán `existing->setSuppressed(true)` (để lại "feature bóng ma" trên cây lịch sử), rồi trong destructor viết:
    ```cpp
    ~AddSolidFeatureCommand() override {
        if (m_doc && m_featureId >= 0) {
            if (auto* existing = m_doc->feature(m_featureId);
                existing && existing->isSuppressed()) {
                m_doc->removeFeature(m_featureId);
            }
        }
    }
    ```
  - Vì `QUndoStack` giới hạn `setUndoLimit(100)` ([MainWindowWorkbenchWiring.cpp](../src/app/MainWindowWorkbenchWiring.cpp#L167)), nếu kỹ sư tạo `Extrude1`, sau đó chủ động bấm chuột phải chọn `Suppress` lên `Extrude1`, rồi thực hiện tiếp 100 thao tác khiến lệnh tạo ban đầu trôi khỏi đáy `QUndoStack`, **destructor `~AddSolidFeatureCommand()` sẽ âm thầm xóa vĩnh viễn `Extrude1` khỏi tài liệu!**

#### `G-08` — Thiếu chẩn đoán ràng buộc hỏng hạt mịn từ `SolveSpace` & hạn chế của `tubecad_worker`
- **Dẫn chứng mã nguồn:**
  - [SketchSolver.cpp](../libs/TubeCAD.Solver/src/Sketch/SketchSolver.cpp#L439-L472) mới chỉ đọc mã tổng `sys.result` (`SLVS_RESULT_INCONSISTENT`) mà chưa bật `sys.calculateFaileds = 1` ([lib.cpp](../libs/TubeCAD.Solver/thirdparty/solvespace/src/slvs/lib.cpp#L1075)) kèm bộ đệm `sys.failed[]` ([lib.cpp](../libs/TubeCAD.Solver/thirdparty/solvespace/src/slvs/lib.cpp#L1107-L1113)) và bảng ánh xạ ngược 2 chặng (`Slvs_hConstraint -> solverConstraintId -> SketchConstraintRecord::id`, do các ràng buộc phức hợp như `Tangent(Circle, Circle)` ở dòng 428–430 sinh tới 3 handle phụ trợ).
  - [tubecad_worker_main.cpp](../src/cli/tubecad_worker_main.cpp) mới chỉ liên kết `TubeCAD.LegacyCore` cho luồng xử lý payload SolidWorks cũ, chưa nối với `TubeCAD.Scan`, `TubeCAD.Model` và `TubeCAD.TubeCore`.

---

## Phần 2. Thiết Kế "Eo Thắt Chuẩn" (Canonical Parametric IR & "Write Once, Dual-Native")

### 2.1. Hợp nhất Trạng thái về `CadWorkspaceDocument` (Tầng 2 — Chấm dứt Split-Brain)

Xây dựng module mỏng `libs/TubeCAD.Workspace/` ở **Tầng 2** (thuần C++17 + `Qt6::Core` + `Eigen3` + `OCCT`, phụ thuộc `TubeCAD.Scan`, `TubeCAD.Model`, `TubeCAD.TubeCore`; **`0` `VTK`, `0` `QtGui`, `0` `QtWidgets`**, tuân thủ chặt trần `.h <= 220` / `.cpp <= 550` dòng của `ArchitectureGuardrailsTest`), gom mọi thực thể thiết kế về **một đồ thị phụ thuộc tất định duy nhất**:

```mermaid
flowchart TB
    subgraph L4["Tầng 4 — Giao diện Chuột/Phím SOLIDWORKS (Offline 100% ở L0)"]
        MouseUI["FloatingCommandCard & Ribbon<br/>(SchemaDrivenInteractiveTool)"]
        DirectManip["Instant3D & 2D Sketch Drag<br/>(60 FPS Live -> Release Coalescer)"]
    end

    subgraph Sidecar["Tiến trình Ngoài — tubecad-ai-sidecar (Thay đổi hàng ngày)"]
        StepAgent["Stepwise MCP Agent<br/>(Cho L2-L4 Boolean/Fillet/Notch)"]
        MacroDSL["TubeScript Restricted AST<br/>(Cho cụm Sketch 2D / BentTube / Pattern)"]
    end

    MouseUI --> TxEngine
    DirectManip --> TxEngine
    StepAgent -->|"NamedPipe / JSON-RPC"| TxEngine
    MacroDSL -->|"Transpile 1-1"| TxEngine

    subgraph L2["Tầng 2 — Eo Thắt Chuẩn (Canonical Parametric Core)"]
        TxEngine["CadTransaction Engine + FeatureRegistry<br/>(IFeatureDefinition + ParamSpecSchema)"]
        Doc["CadWorkspaceDocument (Deterministic Priority-Queue DAG)<br/>ScanRef -> Datums -> Sketches(hostSupport) -> Solids & Tubes/Notches/Gussets"]
        TxEngine --> Doc
    end

    TxEngine --> Undo["Unified QUndoStack (L4)<br/>(Real Detach/Patch — 0 Ghost)"]
    TxEngine --> Trace["FlightRecorder (.tctrace)<br/>(Lock-free Ring Buffer — 0 ms UI overhead)"]
    Doc --> Export[".tcproj v3 | STEP (TKXCAF) | Flat DXF 1:1 | YBC / .tcjob"]
```

1. **`ScanReferenceNode`:** Lưu đường dẫn/SHA-256 lưới STL, `ScanTransform` (`Eigen::Isometry3d` + caliper scale), `cropBox`, mặt nạ tam giác ẩn nén RLE (`hiddenTriangleMask`), cùng con trỏ chia sẻ bất biến `std::shared_ptr<const ImmutableRawMesh>` và `std::shared_ptr<const ScanBvh>`. Khi kỹ sư hoặc AI cập nhật phép căn `3-2-1`, toàn bộ Datum trích từ Scan và các khối `Extrude Up-to-STL` tự động được đánh dấu `dirty` và tái tính đồng bộ.
2. **`DatumNode` (`DatumPlane`, `DatumAxis`, `DatumPoint`):** Lưu tường minh công thức tạo (`FixedStandard | AnalyticScanPlaneFit | AnalyticCylinderAxis | StudBoltExtract | ConstructByRefs`) kèm sai số khớp `rmsErrorMm`.
3. **`Sketch` có neo mặt đỡ tham số (`m_hostSupport`):** Mở rộng `Sketch` lưu `std::variant<int /*datumPlaneId*/, TopoRef /*solidFaceRef*/>`. Khi mặt phẳng khối cha dịch chuyển hoặc nghiêng đi sau một phép sửa kích thước, `Sketch::recompute()` phân giải lại `TopoRef` mặt đỡ (giữ ổn định trục chiếu `U` chống lật hình 180°) trước khi chạy `SolveSpace`.
4. **Nâng Khung Ống & Đồ Gá lên thành First-Class Parametric Nodes:**
   - Bọc các bộ dựng thuần toán sẵn có của `TubeCAD.TubeCore` thành các lớp thực thi `IParametricObject`: `BentTubeFeature`, `CutWeldMemberFeature` (giữ bất biến tách biệt `DEC-SC-004`), `TubeNotchFeature` (`branchId`, `headerIds[]`, `NotchType`, `LaserWallMode::InnerDiameter/OuterDiameter`, `weldGapMm`, `flipKeepSide`), `CornerGussetFeature`, `TabAndSlotFeature`, `TubeEndCapFeature`.
   - Thay `ExtrudeFeature::m_upToBodyShape` bằng `m_upToTargetObjectId` trỏ thẳng tới `SolidBody` hoặc `TubeMemberFeature`.
5. **Tất định hóa 100% `DependencyGraph`:**
   - Trong [DependencyGraph.cpp](../libs/TubeCAD.Parametric/src/DependencyGraph.cpp#L108-L134), thay `std::queue<int>` và việc duyệt trực tiếp `unordered_set` bằng `std::priority_queue` sắp xếp tăng dần theo khóa tất định `(timelineInsertionRank, objectId)`, đồng thời chuyển `qDebug()` sang `qCDebug(lcCadDag)` mặc định tắt. Thứ tự `recomputeOrder()` và `BodyRegistry::bodyId` trở nên bất biến tuyệt đối trên mọi máy và mọi bản fork.

---

### 2.2. Thiết kế IR Kép: Stepwise `CadTransaction` AST $\leftrightarrow$ `TubeScript` Macro DSL

Đối chiếu thực nghiệm từ kho bài báo `2021–2026` chỉ ra một bài học sống còn:
- Các mô hình chuỗi lệnh lượng tử hóa tọa độ (`DeepCAD`, `SkexGen`, `Text2CAD`) mất hoàn toàn ràng buộc hình học và sụp đổ khi gặp mô tả ý định tự nhiên (`CADFusion` tr. 17).
- Các mô hình sinh mã Python thực thi kiểu `CadQuery` (`CAD-Coder`, `cadrille`) đạt độ chính xác số thực vượt trội ở bài toán cơ bản (`L1–L2`), **nhưng theo kết quả thực nghiệm của [Text2CAD-Bench](AI_native_cade_paper/12_2026_Text2CAD-Bench_Parametric_CAD_Benchmark_2605.18430.pdf) (Bảng 1, tr. 7), ngay cả `GPT-5.2` và `Claude-4.5-Sonnet` khi viết script `CadQuery` nguyên khối (one-shot) cho cấp độ `L3` (`Fillet, Chamfer, Sweep, Loft, Shell`) vẫn chịu tỷ lệ lỗi thực thi `IR = 68.0% – 70.0%` và `IoU` tụt xuống `0.23 – 0.25`**! Nguyên nhân gốc rễ: khi viết một script dài một mạch, LLM phải *đoán mù bộ chọn mặt/cạnh trung gian* (`.faces(">Z").edges("|X")`) qua nhiều phép cắt Boolean mà không nhìn thấy trạng thái tô-pô thực tế sau từng bước.

Do đó, TubeCAD thiết kế **Canonical IR Kép (Dual-View IR)** kết hợp điểm mạnh của cả hai hướng:

1. ** Biểu diễn Hạt nhân Chuẩn (`CadTransaction` C++ Structs / Canonical JSON):**
   - Mọi thay đổi lên `CadWorkspaceDocument` đều là một `CadTransaction` nguyên tử chứa:
     - Metadata: `txId`, `schemaVersion`, `actor` (`UserCard | Instant3D | SketchInteractive | AiCoPilot`), `intentSummary`.
     - Danh sách `CadOp`: `CreateFeatureOp`, `UpdateFeatureParamsOp`, `DeleteFeatureOp`, `SetSuppressedOp`, `SetRollbackIndexOp`, `PatchSketchOp` (`AddEntity`, `AddConstraint`, `UpdateDimension`, `DeleteEntities`, `TrimStroke`), `UpdateScanPrepOp`.
   - Mọi tham số số học đều lưu kép **`double value` (chuẩn IEEE-754 tính bằng `mm` / `deg`, không bao giờ lượng tử hóa!) + `std::optional<QString> expression`** (ví dụ `"48.3 / 2 + 1.5"` để bảo toàn ý định thiết kế tham số).
2. **Hai chế độ giao tiếp cho AI Agent & Kỹ sư Tự động hóa:**
   - **Chế độ 1 — Giao dịch Từng Bước Có Phản Hồi Tô-pô (`Stepwise Stateful MCP Tools` — Chủ lực cho `L2–L4`):** Sau mỗi bước tạo khối chính hoặc cắt Boolean, nhân C++ trả về ngay đồ thị `BRepNet` mới với mã định danh tường minh (`"B1.F4"`, `"B1.E11"`). Ở bước `Fillet`, `Shell`, `HoleWizard` hay `TabAndSlot` kế tiếp, Agent chỉ định trực tiếp `"B1.E11"` (ánh xạ 1–1 sang `TopoRef v2`) $\rightarrow$ **triệt tiêu hoàn toàn lỗi đoán mù tô-pô ở cấp độ `L3–L4`**.
   - **Chế độ 2 — `TubeScript` (Restricted Pythonic Macro DSL — Tối ưu token cho cụm `Sketch 2D` & `BentTube`):** Cho phép AI hoặc kỹ sư viết một đoạn cú pháp Python con định kiểu tĩnh (chỉ gồm builder khai báo, biểu thức toán học và vòng lặp hữu hạn có chặn trần, không `import` hệ thống) để dựng nhanh một Sketch nhiều thực thể hoặc tuyến ống:
     ```python
     with ws.sketch(support="Datum_Flange_A") as sk:
         outer = sk.center_rect((0.0, 0.0), w="120 mm", h="80 mm", fillet_r=8.0)
         for sx in (-1, 1):
             sk.circle((sx * 42.0, 0.0), dia=10.5, construction=False)
     boss = ws.extrude(sk, mode="UpToStl", weld_gap=1.5)
     ```
     Bộ biên dịch AST nhẹ chuyển đoạn `TubeScript` trên thành đúng **1 `CadTransaction` gộp**, sinh ra `Sketch` có ràng buộc `SolveSpace` sống và `ExtrudeFeature` thật trên cây lịch sử. Kỹ sư có thể nháy đúp vào `Sketch` để kéo bằng chuột hoặc nhấn `Ctrl+Z` hoàn tác trong 1 nhịp.

---

### 2.3. Hợp đồng C++ "Write Once, Dual-Native" tuân thủ Guardrails 4 tầng

Để mỗi khi thêm 1 feature CAD mới ở C++, **cả UI chuột lẫn AI Agent đều dùng được ngay mà không viết lặp 2 nơi**, đồng thời không vi phạm luật cấm `QtGui`/`QtWidgets` ở Tầng 2:

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Parametric/IFeatureDefinition.h (Layer 2, <= 220 lines)
namespace TubeCAD::Model {

enum class ParamKind {
    LengthMm, AngleDeg, Integer, Boolean, EnumChoice,
    ObjectIdRef, ObjectIdList, TopoRefSlot, Vec3Mm
};

struct ParamSpec {
    QString key;               // VD: "depthMm", "chamferMode", "edgeRefs"
    QString displayLabel;      // VD: "Depth", "Chamfer Mode", "Edges"
    ParamKind kind;
    ParamValue defaultValue;
    double minVal = -1e9;
    double maxVal = +1e9;
    double stepVal = 1.0;
    QStringList enumOptions;   // Cho EnumChoice
    uint32_t topoMask = 0;     // Bitmask loại thực thể được phép chọn (Face/Edge/Sketch/Tube)
    int minPickCount = 0;
    int maxPickCount = 1;
};

class IFeatureDefinition {
public:
    virtual ~IFeatureDefinition() = default;
    virtual QString typeId() const = 0;                     // VD: "solid.extrude", "tube.notch"
    virtual int schemaVersion() const { return 1; }
    virtual const std::vector<ParamSpec>& paramSpecs() const = 0;

    virtual std::unique_ptr<IFeature> createInstance(int objectId) const = 0;
    virtual ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const = 0;
    virtual bool applyParams(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const = 0;
    virtual ParamBag extractParams(const IFeature& feat) const = 0;
};

} // namespace TubeCAD::Model
```

**Năm hệ thống hạ nguồn tự động vận hành từ 1 `IFeatureDefinition` duy nhất:**
1. **Persistence `.tcproj` v3 & Snapshot Codec:** Bộ tuần tự hóa chung duyệt `paramSpecs()` để đọc/ghi `ParamBag` của mọi loại feature (luôn lưu cả cờ `suppressed` và `rollbackIndex`), chấm dứt vĩnh viễn lỗi quên trường ở `ProjectSerializerV2FeatureCodec.cpp`.
2. **UI Tạo Lệnh Mới (`SchemaDrivenInteractiveTool` ở Tầng 4):** Tự động ánh xạ `ParamSpec` sang `PropertySchema` của [FloatingCommandCard](../libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/FloatingCommandCard.h) và cấu hình mặt nạ bắt điểm cho `SelectionArbitrator`.
3. **UI Sửa Lệnh (`Edit Feature` trên Timeline/Tree):** Rút gọn toàn bộ `525` dòng `dynamic_cast` trong [ParametricFeatureEditOps.cpp](../src/app/ParametricFeatureEditOps.cpp) xuống ~`40` dòng tổng quát: `oldBag = def.extractParams(feat)` $\rightarrow$ hiển thị `FloatingCommandCard` + Live Preview $\rightarrow$ phát `UpdateFeatureParamsOp(feat.id(), oldBag, newBag)`.
4. **Hợp nhất `WorkspaceCommandRegistry` & `IToolPreviewProvider`:** Gộp 5 `CommandRegistry` rời rạc về 1 registry toàn cục có nhãn `WorkflowTab`, và hợp nhất 3 giao diện `ISolidToolMetrics` / `IScanToolMetrics` / `ITubeToolMetrics` về `IToolPreviewProvider` thống nhất.
5. **Tự sinh AI Tool Schema & `tubescript.pyi`:** Lệnh `tubecad_worker --mode=export-ai-schema` quét `FeatureRegistry` xuất tự động đặc tả JSON Schema cho MCP Server và file khai báo kiểu Python `tubescript.pyi` luôn khớp 100% với binary C++ hiện hành.

**Hội tụ 100% thao tác về `CadTransactionUndoCommand` (Sửa triệt để `G-07`):**
- Với lệnh tạo feature (`CreateFeatureOp`), `undo()` gọi `detachFeatureForUndo()` chuyển quyền sở hữu con trỏ `std::unique_ptr<IFeature>` vào bên trong đối tượng `CadTransactionUndoCommand` trên `QUndoStack` — **tuyệt đối không chạm vào cờ `isSuppressed` của người dùng** và không bao giờ xóa nhầm feature khi lệnh trôi khỏi giới hạn 100 bước Undo.
- Với thao tác kéo chuột liên tục (`Instant3D` ruler drag, kéo điểm `Sketch`), trong suốt pha `mouseMove` hệ thống cập nhật trực tiếp bản nháp để giữ tốc độ phản hồi `60 FPS`; ngay tại sự kiện `mouseRelease`, bộ gộp (`DragSessionCoalescer`) đóng gói `(beforeBag, afterBag)` thành đúng **1 `CadTransaction`** đẩy vào `QUndoStack`.

---

### 2.4. `TopoRef v2`: Định danh Tô-pô Bền vững 3 Tầng cho Đồng chỉnh sửa Người + AI

Để giải quyết triệt để `G-04` khi kỹ sư sửa kích thước ngược dòng lịch sử hoặc AI chèn/sửa feature xen kẽ, `TopoRef` được nâng cấp lên kiến trúc phân giải 3 tầng có kiểm soát độ tin cậy:

1. **Tầng 1 — Đồ thị Lịch sử Hình học OCCT (`BRepTools_History` Provenance Graph):**
   - Trong mỗi `IFeature::recompute()`, thu thập ánh xạ `Modified()`, `Generated()` và `IsDeleted()` từ các thuật toán OCCT (`BRepPrimAPI_MakeSweep`, `BRepAlgoAPI_BuilderAlgo::History()`, `BRepFilletAPI_LocalOperation`, `BRepOffsetAPI_MakeThickSolid`) vào bảng gọn nhẹ `FeatureShapeHistory`. Khi cấu trúc tô-pô chỉ co giãn kích thước mà không đổi nhánh Boolean, Tầng 1 định vị mặt/cạnh hậu duệ chính xác với độ tin cậy `1.0`. *(Lưu ý tối ưu cho `ExtrudeUpToStl`: chỉ ghi lịch sử chi tiết cho các mặt thành bên `SideWall` và gom nhóm mặt cắt đáy theo lưới STL dưới một khóa chung `StlTrimmedCap` để tránh phình bộ nhớ khi cắt qua hàng nghìn tam giác).*
2. **Tầng 2 — Khóa Xuất xứ Ngữ nghĩa (`Semantic Provenance Key`):**
   - **Cho Mặt (`Face`):** `(ownerBodyId, creatorFeatureId, TopoRole, profileIndex, sourceSketchEntityId)`. Mặt phẳng bên sinh ra từ đoạn thẳng `Line_7` của `Sketch_2` luôn mang cùng khóa ngữ nghĩa bất kể chiều dài tấm thay đổi từ `40 mm` lên `400 mm`.
   - **Cho Cạnh (`Edge`):** Lưu **cặp khóa ngữ nghĩa không thứ tự của 2 mặt kề nhau `{adjFaceKeyA, adjFaceKeyB}`** kèm chỉ số thứ tự giao tuyến cục bộ. Đây là kỹ thuật cốt lõi của các hệ CAD tham số thương mại giúp `Fillet/Chamfer` không bao giờ mất cạnh khi co giãn kích thước lớn.
3. **Tầng 3 — Chữ ký Bất biến Chuẩn hóa kiểu `BRepNet` (`Invariant Geometric Fallback`):**
   - Theo nghiên cứu ablation trong [BRepNet](AI_native_cade_paper/02_2021_CVPR_BRepNet_Topological_Message_Passing_2104.00706.pdf) (Mục 5.3 & Hình 6, tr. 7 — loại bỏ tính lồi/lõm cạnh làm giảm mạnh `4.6%` IoU), chữ ký dự phòng lưu: `(SurfaceOrCurveType, DihedralConvexity {Convex, Concave, Smooth}, isClosedLoop, invariantAxisOrNormal, normalizedBBoxCoords ∈ [0,1]^3)`.
   - **Sửa dứt điểm lỗi cạnh tròn kín ở `SolidEdgeSelector`:** Với `GeomAbs_Circle` và `GeomAbs_Ellipse`, vector định hướng lưu **pháp tuyến mặt phẳng chứa đường tròn `gp_Circ::Axis().Direction()`** và bán kính `R` thay vì đạo hàm tiếp tuyến `D1(uMid)` phụ thuộc vị trí seam.
   - Đồng thời chuyển toàn bộ `OffsetFaceFeature` và `ShellFeature` từ `int m_faceIndex` sang `std::vector<TopoRef>`. Khi độ tin cậy phân giải xuống dưới ngưỡng an toàn hoặc có $\ge 2$ ứng viên đối xứng ngang điểm (`TopoRefState::Ambiguous`), hệ thống **từ chối đoán bừa**, giữ nguyên khối trước đó và phát cảnh báo có cấu trúc `WARN_DANGLING_TOPOREF` cho cả UI (màu hổ phách trên Timeline) lẫn AI Verifier.

---

## Phần 3. Cơ Chế Giác Quan Không Gian & Kiểm Định Đóng Vòng (`CadContextSnapshot` + Verifier Loop)

### 3.1. Nguyên lý Tách rời Cứng: Nhân C++ Vĩnh cửu $\leftrightarrow$ AI Sidecar Thay thế Hàng ngày

Để đảm bảo dù năm 2027–2028 kiến trúc mô hình chuyển từ VLM tự hồi quy sang Reasoning World Models hay Local RL Agents thì nhân C++ của TubeCAD vẫn giữ nguyên:
- **Tuyệt đối không nhúng SDK gọi LLM, template prompt hay logic điều phối agent vào trong C++.**
- Nhân C++ chỉ mở một cổng **`Local IPC Bridge`** tốc độ cao (`QLocalServer / Windows NamedPipe` trên `TubeCAD.exe` khi chạy chế độ Co-Pilot trực tiếp, và `stdio JSON-RPC 2.0 / MCP` trên `tubecad_worker.exe` khi chạy nền/eval) phục vụ đúng **4 nhóm lệnh nguyên thủy**:
  1. `workspace.capture_snapshot(SnapshotOptions) -> CadContextSnapshot`
  2. `scan.query_analytic(ScanQueryRequest) -> AnalyticPrimitiveResult` (`< 2 ms` trên `ImmutableRawMesh` + `ScanBvh`)
  3. `sandbox.verify_candidate(CandidatePayload) -> SandboxVerifyReport` (chạy thử cô lập + chấm điểm DFM)
  4. `workspace.stage_or_commit(CadTransaction, StageMode = GhostPreview | CommitUndoable)`

---

### 3.2. Đặc tả Gói Cảm biến Không gian Chuẩn hóa `CadContextSnapshot` v1

Cấu trúc dữ liệu tuân thủ trật tự phân cấp 4 tầng đã được chứng minh tối ưu trong [Text2CAD-Bench](AI_native_cade_paper/12_2026_Text2CAD-Bench_Parametric_CAD_Benchmark_2605.18430.pdf) (tr. 4: *Global Frame $\rightarrow$ Primary Parametric Structure $\rightarrow$ Local B-Rep Topology $\rightarrow$ Visual & Diagnostic Details*), kèm tham số `detailLevel = Compact | Standard | Full` để thích ứng linh hoạt với ngân sách ngữ cảnh của cả Local VLM (`7B–14B`) lẫn Frontier Cloud Models:

```json
{
  "schemaVersion": "cad_context_snapshot.v1",
  "units": { "length": "mm", "angle": "deg" },
  "globalAndScan": {
    "worldBBoxMm": { "min": [-420.0, -310.0, 0.0], "max": [420.0, 310.0, 680.0] },
    "scanLoaded": true,
    "scanTransformMatrix4x4": [[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]],
    "activeCropBoxMm": { "min": [-150.0, -120.0, 10.0], "max": [150.0, 120.0, 260.0] },
    "extractedDatums": [
      { "id": "DatumPlane_4", "source": "AnalyticScanPlaneFit", "origin": [0,0,15.2], "normal": [0,0,1], "rmsMm": 0.08 },
      { "id": "Stud_M10_1", "source": "StudBoltExtract", "basePt": [-42.0, 0.0, 15.2], "axis": [0,0,1], "nominalDiaMm": 10.0 }
    ],
    "liveSectionPolylines2D": [ { "planeId": "DatumPlane_4", "rdpTolMm": 0.1, "loops": ["..."] } ],
    "activeUserSelection": [
      { "handle": "B1.F3", "category": "BRepFace", "pickedPointWorld": [0.0, 40.0, 21.2] }
    ]
  },
  "parametricDag": {
    "rollbackIndex": -1,
    "nodes": [
      { "id": 10, "type": "sketch", "support": "DatumPlane_4", "dof": 0, "closedProfiles": 1 },
      { "id": 11, "type": "solid.extrude", "status": "OK", "params": { "sketchId": 10, "mode": "UpToStl", "weldGapMm": 1.5 } },
      { "id": 12, "type": "tube.bent_member", "status": "OK", "dieId": "CLR_48x150", "minClampMm": 82.4 }
    ],
    "activeBodies": [
      { "bodyHandle": "B1", "name": "Solid Body #1", "volumeMm3": 45210.4, "comMm": [0.0, 0.0, 18.1] }
    ]
  },
  "brepWingedGraph": {
    "B1": {
      "faces": [
        { "id": "B1.F1", "surf": "Plane", "normal": [0,0,1], "areaMm2": 8740.2, "role": "TopCap", "innerLoops": 2 },
        { "id": "B1.F3", "surf": "Plane", "normal": [0,1,0], "areaMm2": 720.0, "role": "SideWall", "fromSketchEnt": "Line_2" }
      ],
      "edges": [
        { "id": "B1.E5", "curve": "Line", "lenMm": 120.0, "convexity": "Convex", "dihedralDeg": 90.0, "faces": ["B1.F1", "B1.F3"] },
        { "id": "B1.E9", "curve": "Circle", "lenMm": 32.99, "radiusMm": 5.25, "closed": true, "axis": [0,0,1], "convexity": "Convex", "faces": ["B1.F1", "B1.F6"] }
      ]
    }
  },
  "visualSensors": {
    "orthoQuadSheetPng": "debug_output/ai_sensors/snap_0042_ortho_2x2.png",
    "hlrHiddenLineSvg": "debug_output/ai_sensors/snap_0042_hlr.svg",
    "stlClearanceOverlayPng": "debug_output/ai_sensors/snap_0042_clearance.png"
  },
  "structuredDiagnostics": []
}
```

#### Lý giải khoa học cho 4 kênh cảm biến trong `CadContextSnapshot`:
1. **Đồ thị Tô-pô Cạnh Bán Phần kiểu `BRepNet` (`brepWingedGraph`):**
   - Áp dụng trực tiếp cấu trúc đặc trưng của [BRepNet](AI_native_cade_paper/02_2021_CVPR_BRepNet_Topological_Message_Passing_2104.00706.pdf) (tr. 3–4 & tr. 7): chỉ với ~`300–800` tokens JSON mô tả loại mặt, pháp tuyến/trục, cặp mặt trái/phải và **tính lồi/lõm `Convex | Concave | Smooth`** (tính từ tích có hướng pháp tuyến 2 mặt kề tại điểm giữa cạnh và hướng tiếp tuyến co-edge), LLM phân biệt được ngay cạnh góc lồi bên ngoài (cần `Chamfer` vát mép) với cạnh góc lõm chân gân (cần `Fillet` giảm tập trung ứng suất) mà không cần đọc hàng vạn dòng tọa độ STEP.
2. **Truy vấn Giải tích theo Yêu cầu trên STL (`Point2CAD` Analytic Tools):**
   - Thay vì nén đám mây điểm `7.33M` tam giác thành token làm tràn bộ nhớ ngữ cảnh, AI chỉ nhìn lát cắt 2D thu gọn + ảnh trực giao, rồi chủ động gọi các hàm giải tích C++ sẵn có (`scan.fit_plane`, `scan.fit_cylinder`, `scan.extract_stud`, `scan.raycast`) để lấy tọa độ chính xác tới `0.001 mm`.
3. **Bộ Cảm biến Thị giác Trực giao Chế độ Kép (Khắc phục giới hạn SDK Windows & méo phối cảnh):**
   - [CAD-MLLM](AI_native_cade_paper/09_2025_CAD-MLLM_Multimodal_Conditioned_CAD_2411.04954.pdf) (tr. 14) chứng minh ảnh chiếu phối cảnh (*Perspective*) làm méo tỷ lệ trên vật thể phức tạp khiến VLM đọc sai kích thước tương đối. Do đó mọi ảnh chụp gửi cho VLM đều khóa **`Orthographic Projection` (`Front`, `Top`, `Right`, `Iso-Ortho`)** ghép thành 1 tấm `1024×1024` có gắn nhãn neo chống đè (`"B1.F1"`, `"B1.E5"`, `"Tube_1"`).
   - **Kiểm chứng thực tế SDK nội bộ:** Trong `out/mini-cad-sdk/20261108_p1_01/` có sẵn `vtkPNGWriter.h`, `vtkWindowToImageFilter.h`, `vtkWin32OpenGLRenderWindow.h` và `TKHLR.lib`, **nhưng không có `EGL` hay `OSMesa`**. Vì vậy hệ thống trang bị **2 backend tự chuyển đổi mượt mà**:
     - *Desktop Co-Pilot Mode:* Chụp FBO trên `vtkRenderWindow` (`ParallelProjectionOn()`, bổ sung `IOImage` vào `find_package(VTK)`), tận dụng sẵn mảng cell-to-face kiểu `m_faceList` trong [VTKViewerWidget.h](../src/viewer/VTKViewerWidget.h#L201) để tính vị trí đặt nhãn mặt hiển thị thực tế (không gắn nhãn lên mặt bị che khuất!).
     - *Headless Worker & CI Mode (`0` OpenGL):* Dùng **`CpuOrthoIdShader`** (rasterizer trực giao thuần CPU ~250 dòng C++ chiếu lưới tam giác OCCT + BVH ra ảnh bóng đổ pháp tuyến kèm bản đồ `FaceId` trong `< 5 ms`) kết hợp **`OCCT TKHLR` (`HLRBRep_Algo`)** xuất hình chiếu vector SVG có nét đứt khuất (giúp VLM nhìn xuyên thấy chiều sâu lỗ bậc `Counterbore`, thành mỏng `Shell` và mép cắt trong `Laser ID Notch`).

---

### 3.3. Hộp cát Hai Tầng (`Two-Tier Sandbox`) & Vòng lặp Kiểm định Tự sửa 2 Pha (`Verifier Loop`)

#### A. Giải bài toán Cô lập & Chạy thử Song song (Xử lý triệt để `G-05`)
1. **Tier-1: In-Process Fast Preview Fork (`< 5 ms` — Dành cho 1 phương án Ghost Preview trên UI):**
   - Hàm `CadWorkspaceDocument::forkForSinglePreview()` chia sẻ zero-copy `std::shared_ptr<const ImmutableRawMesh>` và `std::shared_ptr<const ScanBvh>`, giữ nguyên các `TopoDS_Shape` thượng nguồn không bị `dirty`, chỉ gọi `BRepBuilderAPI_Copy(shape, Standard_True)` trên body mục tiêu trực tiếp.
   - Bọc `Slvs_Solve` trong `std::mutex s_slvsSolveMutex`, đồng thời sửa nhẹ `Platform::FatalError` trong `lib.cpp` ném ngoại lệ nội bộ có thu dọn `Platform::FreeAllTemporary()` thay vì gọi `abort()`.
2. **Tier-2: Out-of-Process Sandbox Worker Pool (`tubecad_worker --mode=sandbox-rpc` — Dành cho tìm kiếm đa nhánh `K = 4..8` / MCTS / RL):**
   - Nâng cấp `tubecad_worker.exe` liên kết trọn Tầng 1–2. Mỗi worker chạy trong không gian địa chỉ riêng biệt $\rightarrow$ **cô lập 100% biến tĩnh `SolveSpace::SK/SYS`, `OCCT Interface_Static` và bảo vệ cửa sổ `TubeCAD.exe` tuyệt đối không thể bị crash hay khựng khung hình** khi AI thử nghiệm hàng chục biến thể Boolean phức tạp.
   - **Tối ưu Zero-Copy IPC cho file STL lớn (`366 MB`):** Tiến trình chính ánh xạ mảng đỉnh/tam giác của `ImmutableRawMesh` và mảng nút phẳng 32-byte của `ScanBvh` vào vùng nhớ chia sẻ chỉ đọc (`QSharedMemory` / Windows `CreateFileMapping` với quyền `PAGE_READONLY` cho worker). Cả 4 tiến trình `tubecad_worker` gắn vào lưới `7.33M` tam giác trong **`< 1 ms`** mà không tốn thêm 1 byte RAM nhân bản!

#### B. Vòng lặp Kiểm định Đóng vòng 2 Pha (`Deterministic DFM Oracle -> Visual QA`)
Kết hợp quy trình tự sửa 2 vòng của [CADCodeVerify](AI_native_cade_paper/08_2025_ICLR_CADCodeVerify_VLM_CAD_Code_Verification_2410.05340.pdf) (tr. 4), bộ chỉ số tô-pô của [CAD-MLLM](AI_native_cade_paper/09_2025_CAD-MLLM_Multimodal_Conditioned_CAD_2411.04954.pdf) (tr. 14) và cơ chế chấm thưởng thực thi của [cadrille](AI_native_cade_paper/11_2025_Cadrille_Multimodal_CAD_Reconstruction_RL_2505.22914.pdf) (tr. 6):

```mermaid
flowchart TD
    Gen["AI Sidecar sinh CadTransaction / TubeScript"] --> P1

    subgraph P1["Pha 1: Deterministic Kernel & Shop-Floor DFM Gate (C++ Worker, 15-50 ms, 0 LLM)"]
        V1["1. Schema, Đơn vị & Chu trình DAG"]
        V2["2. Two-Stage SolveSpace: chỉ bật calculateFaileds=1 + failedBuf + 2-hop map khi lỗi"]
        V3["3. OCCT BRepCheck + CAD-MLLM Health (DangEL == 0 mm, SIR == 0%, TopoRef v2 Valid)"]
        V4["4. Shop-Floor DFM Oracles:<br/>• BentTubeValidator (Min Clamp, 0 Bend Overlap)<br/>• TubeNotchEngine (Laser ID pen == 0.000 mm)<br/>• StlCollisionClearanceMap (minClearance >= gap)<br/>• VirtualWrench (DIN 3124) & TigTorch (24-pt)<br/>• FlatPlateDxfExporter (nếu là tấm phẳng)"]
        V1 --> V2 --> V3 --> V4
    end

    P1 -->|"FAIL: Trả JSON mã lỗi + ID cạnh/ràng buộc cụ thể"| Repair["Sidecar tự sửa tham số (Tối đa 3 vòng)"]
    Repair --> P1

    P1 -->|"PASS 100% Vật lý & DFM"| P2

    subgraph P2["Pha 2: Visual QA Verification (CADCodeVerify Pattern)"]
        Render["Xuất Ortho 2x2 Labeled PNG + TKHLR SVG + Ghost Diff"]
        VQA["VLM trả lời bảng câu hỏi nhị phân Yes/No đối chiếu yêu cầu gốc"]
        Render --> VQA
    end

    P2 -->|"Lệch ý định hình học"| Repair
    P2 -->|"PASS"| StageUI["Hiện Ghost Preview 3D trên Viewport<br/>[✓ Accept (Tab) | ✎ Tune in Card | ✕ Reject (Esc)]"]
```

- **Tối ưu 2 nhịp cho `SolveSpace` (`Two-Stage Conflict Diagnosis` — Đính chính từ `lib.cpp:1075, 1107`):**
  - Ở nhịp giải thông thường (bao gồm mọi khung hình kéo chuột `60 FPS`), đặt `sys.calculateFaileds = 0` để đạt tốc độ cực đại.
  - **Chỉ khi** `sys.result` trả về `SLVS_RESULT_INCONSISTENT` hoặc `SLVS_RESULT_DIDNT_CONVERGE`, `SketchSolver` tự động cấp bộ đệm `std::vector<Slvs_hConstraint> failedBuf(slvsConstraints.size())`, gán đủ cả 3 trường `sys.calculateFaileds = 1`, `sys.failed = failedBuf.data()`, `sys.faileds = cap`, gọi lại `Slvs_Solve` và tra bảng ánh xạ ngược 2 chặng (`Slvs_hConstraint -> solverId -> SketchConstraintRecord::id`, có khử trùng lặp cho các ràng buộc sinh 3 handle như `Tangent` / `Equal`) để trả về chính xác danh sách ID ràng buộc đang xung đột!
- **Hàm điểm thưởng định lượng chuẩn hóa $R_{\text{total}} \in [-10, +10]$:**
  - Nếu lỗi cú pháp, `BRepCheck` không hợp lệ, còn cạnh hở (`DangEL > 0`) hoặc mặt tự cắt (`SIR > 0`): gán phạt cứng **`R_total = -10.0`** (theo đúng chuẩn `rinvalid = -10` của `cadrille`).
  - Nếu khối B-Rep kín hợp lệ:
    $$R_{\text{total}} = 4.0 \cdot S_{\text{geom}} + 4.0 \cdot S_{\text{DFM}} + 2.0 \cdot S_{\text{parametric}}$$
    trong đó $S_{\text{geom}} \in [0, 1]$ đo độ bám chuẩn Scan/mục tiêu, $S_{\text{DFM}} \in [0, 1]$ đo mức thỏa mãn đầy đủ 5 bộ kiểm tra gia công xưởng, và $S_{\text{parametric}} \in [0, 1]$ thưởng cho Sketch `DOF == 0` và `0` cảnh báo `TopoRef`. Hàm điểm này dùng ngay hôm nay để chọn **Best-of-$N$** phương án trình lên UI, và giữ nguyên làm hàm Reward cho huấn luyện **Online RL (`Dr.CPPO`)** trong tương lai.

---

## Phần 4. Quy Trình Nâng Cấp Hàng Ngày & Lộ Trình Phân Kỳ (Continuous Evolution & Phased Roadmap)

### 4.1. Thu thập Tự động "Golden Traces" từ Thao tác Vẽ Hàng ngày (`FlightRecorder`)

Nhờ mọi thao tác chuột, phím, Sketch và Tube đều hội tụ qua `CadTransaction Engine`, mỗi giờ kỹ sư vẽ cơ khí truyền thống sẽ tự động sinh ra dữ liệu chuẩn hóa chất lượng cao mà **không tốn `1 ms` trên luồng giao diện và lưu thuần cục bộ 100%**:

1. **Ghi vết Không khóa (`Lock-Free Ring Buffer -> Background JSONL Writer`):**
   - Lưu tại `debug_output/traces/YYYYMMDD_session.tctrace.jsonl` (có công tắc bật/tắt rõ ràng trong Settings, mặc định chỉ lưu trên ổ cứng máy trạm, không bao giờ tự gửi ra ngoài mạng).
   - Mỗi bản ghi chỉ nặng `0.5 – 2 KB` gồm: mã băm trạng thái trước lệnh, vùng chọn/điểm click trên `SelectionArbitrator`, `CadTransaction` đã gộp sạch thao tác kéo (`Drag Coalesced`), và kết quả kiểm tra nhanh sau lệnh.
2. **Tự động Khai thác Cặp Đối chiếu DPO Miễn phí từ Hành vi `Undo / Edit` Tự nhiên:**
   - Áp dụng trực tiếp nguyên lý *Visual/Preference Feedback (DPO)* của [CADFusion](AI_native_cade_paper/13_2025_ICML_CADFusion_Visual_Feedback_LLM_CAD_2501.19054.pdf) (tr. 4–5):
     - Khi kỹ sư vừa tạo một lệnh $\tau_{\text{rejected}}$ (bị cấn cờ-lê, vi phạm `Min Clamp`, hoặc khi từ chối/chỉnh sửa một gợi ý `Ghost Preview` của AI) rồi bấm `Ctrl+Z` / `Edit Feature` để chốt phương án đúng $\tau_{\text{chosen}}$ đạt chuẩn DFM $\rightarrow$ `FlightRecorder` tự động đóng gói cặp **`(Context, τ_chosen, τ_rejected)`** làm dữ liệu huấn luyện DPO thực chiến của riêng xưởng!
     - Mọi dự án xuất thành công trọn gói gia công (`.STEP` + `.DXF` + `YBC/.tcjob` không lỗi) được gắn cờ **`GOLD_SHOP_VERIFIED`** để đưa vào kho Few-Shot RAG và Regression Suite.
3. **Tái tạo Đa phương thức Offline & Quy tắc Chống Quên Kiến thức Nền (`Low-LR SFT`):**
   - Lúc máy rảnh hoặc cuối ngày, `tubecad_worker --mode=replay-trace` phát lại các file `.tctrace` để kết xuất bổ sung ảnh trực giao `2×2`, `TKHLR` SVG và đồ thị `BRepNet`.
   - Khi dùng kho dữ liệu đặc thù gá đỡ/khung ống này để fine-tune mô hình mã nguồn mở cục bộ (như dòng Qwen-Coder/VL), áp dụng bắt buộc phát hiện của [CAD-Coder](AI_native_cade_paper/10_2025_CAD-Coder_OpenSource_VLM_CAD_Code_2505.14646.pdf) (tr. 10–11, Hình 5): giữ tốc độ học thấp (`LR <= 1e-5`) kết hợp dữ liệu đa dạng feature để chống hiện tượng *Catastrophic Forgetting* (quên cách gọi `.fillet()`, `.shell()`, `.sweep()`).

---

### 4.2. Thiết kế `AI-CAD Eval Suite` chạy song hành cùng `73` bài `CTest` (`0` Regression)

Hệ thống kiểm thử được chia thành **3 đường ray tách biệt** để bảo vệ tuyệt đối tốc độ build/test `< 30 giây` của nhánh C++ truyền thống:

| Đường ray | Lệnh thực thi & Phạm vi | Tần suất & Đặc tính | Tiêu chuẩn Cổng chặn (Gate) |
| :--- | :--- | :--- | :--- |
| **Track A — Hard C++ & UX Gate** | `ctest -C Release -LE AI_LIVE` (`73+` bài CTest hiện hữu + Guardrails + Determinism + `.tcproj v3` + `TopoRef v2`) | Sau **mọi lần sửa C++** (`< 30s`, offline 100%, tất định tuyệt đối). | **Bắt buộc `100% PASS` (`0` regression cho CAD truyền thống).** |
| **Track B1 — Deterministic Trace Replay** | `tubecad_worker --mode=eval-replay` (CTest nhãn `AI_REPLAY`, `0` gọi LLM) | Chạy trước khi merge mọi thay đổi ở `CadTransaction`, `TubeScript` hoặc `Verifier`. | **Bắt buộc `100% PASS`** trên toàn bộ kho *Golden Traces* chuẩn. |
| **Track B2 — Daily AI Model Benchmark** | `python tools/ai-eval/run_benchmark.py --model <id>` (gọi `tubecad-ai-sidecar` + `tubecad_worker`) | Chạy hàng ngày / mỗi khi nâng cấp model, prompt hoặc harness ở Sidecar. | Ghi sổ cái `debug_output/ai_eval/eval_ledger.jsonl`; chỉ kích hoạt cấu hình Sidecar mới nếu điểm trung bình tăng và không sụt ở bất kỳ tầng nào. |

**Cấu trúc `40` bài thi chuẩn hóa của `Track B2` (Mở rộng khung `L1–L4` của `Text2CAD-Bench` sang miền Scan & Tube Fabrication):**
- **`Tier L1` (`10` bài — 2D Parametric Sketch & Flat Laser Plate):** Mặt bích đối xứng, tấm đế có rãnh hạt đậu `Slot`, lục giác `Across-Flats`, góc thoát mối hàn `Mouse Hole` (`DOF == 0`, xuất `FlatPlateDxfExporter` hợp lệ 100%).
- **`Tier L2` (`10` bài — Scan-Referenced 3D Bracket trên `PG1_aligned.stl`):** Căn `3-2-1`, trích mặt phẳng + chân ốc `Stud M10` từ vùng cắt STL, đùn `Up-to-STL + 1.5 mm weld gap`, tạo lỗ `HoleWizard` đạt chuẩn khẩu tuýp DIN 3124, cắt đôi cùm kẹp `Split Body`.
- **`Tier L3` (`10` bài — Multi-Feature Solid & Human-AI Co-Editing):** Thêm gân `Rib`, làm rỗng `Shell`, quét `Sweep/Loft`, chọn cạnh `Fillet/Chamfer` có hướng trên chi tiết kỹ sư đang vẽ dở, sau đó thay đổi kích thước gốc để kiểm tra độ bền `TopoRef v2`.
- **`Tier L4` (`10` bài — Roll Cage + 4-Axis Notch + Gusset + Full DFM):** Đi tuyến `BentTube` hợp lệ `Min Clamp`, cắt ngàm `ID` `pen == 0.000 mm`, chèn `Corner Gusset + Tab & Slot` (`±0.05 mm`), vượt qua kiểm tra `StlCollisionClearanceMap` và 24 điểm mỏ hàn `TigTorchClearanceChecker`.

**Sáu thước đo định lượng theo dõi hàng ngày:**
1. `Syntax & Schema Pass@1 (%)`
2. `Closed-Loop Pass@3 (%)` (tỷ lệ qua cổng sau tối đa 3 vòng tự sửa với Verifier)
3. `B-Rep Topological Health` (`DangEL == 0`, `SIR == 0`, `TopoRef intact %`)
4. `Shop-Floor DFM Pass Rate (%)` (tỷ lệ đạt đồng thời khuôn uốn, laser ID, cờ-lê, mỏ hàn TIG, DXF)
5. `Geometric Fidelity` (`Volumetric IoU` & `Max Surface Deviation mm` so với đáp án chuẩn)
6. `Interactive Efficiency` (`Median Latency s` & chi phí token/bài)

---

### 4.3. Trải nghiệm Đồng lái Không gian Phân cấp (`Spatial Co-Pilot UX: L0 .. L3`)

Không phá vỡ bố cục 5 vùng SOLIDWORKS/Fusion 360 đã được nghiệm thu qua `INS-SW-01..08`; người dùng nắm toàn quyền kiểm soát qua công tắc chế độ rõ ràng:

- **`L0` — Pure Offline Traditional CAD (Chế độ mặc định bền vững):** Tiến trình `tubecad-ai-sidecar` không khởi chạy (`0 MB` RAM phụ, `0` kết nối mạng). Kỹ sư hưởng lợi trực tiếp từ toàn bộ nâng cấp hạt nhân (`.tcproj v3` lưu đủ khung ống & Scan, `TopoRef v2` chống gãy cạnh bo, `Edit Feature` tổng quát và `Undo` sạch).
- **`L1` — Silent DFM & Constraint Assistant:** Hiển thị gợi ý thụ động không xâm lấn trên thanh trạng thái/thẻ lệnh (chỉ đích danh ràng buộc `SolveSpace` đang xung đột kèm nút gỡ 1-click; tự nhận diện đường kính lỗ quét STL để gợi ý cỡ bu-lông `M8/M10/M12`; cảnh báo sớm khi bán kính bo sắp chạm giới hạn cạnh kề).
- **`L2` — Contextual Ghost Auto-Complete (Trải nghiệm `Tab-to-Accept` trong không gian 3D):** Ngay khi kỹ sư vừa trích 4 tâm bu-lông trên mặt bích STL hoặc vừa dựng 2 ống giao nhau, worker nền âm thầm tính toán và hiển thị bóng mờ bán trong suốt (`Ghost Preview`) cho bước hợp lý kế tiếp (tấm đế 4 lỗ hoặc mối cắt ngàm `ID` + bản mã `Gusset`). Bấm **`Tab`** để chốt thẳng thành feature thật trên cây lịch sử, bấm **`✎`** để mở thẻ chỉnh số, hoặc cứ tiếp tục vẽ chuột bình thường thì bóng mờ tự biến mất.
- **`L3` — Goal-Directed ROI Agent (`Ctrl+K` Command Palette):** Kỹ sư khoanh vùng quan tâm trên lưới STL, click chọn các ống/mặt đích rồi nhập yêu cầu ngắn gọn bằng tiếng Việt/Anh (ví dụ: *"Dựng tai gá dày 6mm bắt vào mặt bích vừa quét nối lên ống chính #2, chừa khe hàn 1.5mm, có gân tăng cứng và lọt khẩu M10"*). Sidecar phối hợp `tubecad_worker` chạy kiểm định đóng vòng ở nền trong khi kỹ sư vẫn xoay camera mượt `60 FPS`, sau đó trình chiếu phương án tối ưu kèm huy hiệu xanh `DFM Verified` để kỹ sư duyệt nhận.

---

### 4.4. Lộ trình Triển khai Phân kỳ Từng Chặng Nhỏ (Phased Roadmap & Risk Matrix)

Lộ trình dưới đây nối tiếp tự nhiên trạng thái hiện tại của dự án (`P4_GATE_G3_COMPLETE_AWAITING_P5_APPROVAL`), chia thành các lát cắt dọc nhỏ luôn giữ xanh `73+` bài `CTest` và `ArchitectureGuardrailsTest`:

```mermaid
flowchart LR
    S0["Stage 0 (P0 - 3..4 slices)<br/>Vá Tất định DAG, Undo Detach<br/>& Lưu đủ Tube/Scan vào .tcproj"]
    S1["Stage 1 (Phase 5 / Batch 12)<br/>ITubeUnfoldAdapter, FABRICATE,<br/>TKXCAF Assembly & .tcjob"]
    S2["Stage 2 (Dual-Native Core)<br/>CadWorkspaceDocument, TopoRef v2,<br/>IFeatureDefinition & .tctrace"]
    S3["Stage 3 (Sandbox & Sensors)<br/>2-Stage SolveSpace, Worker Pool,<br/>BRepNet Graph & Ortho/TKHLR"]
    S4["Stage 4 (Eval & Co-Pilot)<br/>40-Case AI Eval Suite, Sidecar<br/>& UI Ghost Co-Pilot L0..L3"]

    S0 --> S1
    S0 --> S2
    S1 --> S3
    S2 --> S3
    S3 --> S4
```

| Chặng | Mã & Nội dung các Lát cắt Hạ tầng (Vertical Slices) | Quan hệ với Phase 5 (`Batch 12`) | Độ phức tạp | Rủi ro kỹ thuật & Biện pháp giảm thiểu |
| :--- | :--- | :--- | :-: | :--- |
| **Stage 0**<br>*(Ưu tiên #1)* | **`M-CORE-01`:** Đổi `DependencyGraph` sang `priority_queue` tất định + chuyển `qDebug` sang logging có kiểm soát.<br>**`M-CORE-02`:** Sửa `AddSolidFeatureCommand` sang `detachFeatureForUndo()` thật sự (tách rời hoàn toàn khỏi `isSuppressed`).<br>**`M-CORE-03`:** Vá trọn vẹn `ProjectSerializerV2` (lưu `suppressed`, `rollbackIndex`, `Fillet/Chamfer edgeRefs`, `Extrude/Revolve contours`, `HoleWizard extraPoints`) + lưu `TubeFrameAssembly` & `ScanSessionState` vào `.tcproj`. | **Mở đường trực tiếp và an toàn cho Phase 5:** Đảm bảo dự án gá đỡ + khung ống lưu/đọc tròn trịa 100% trước khi xuất `Full STEP Assembly (TKXCAF)` ở `M5-03`. | **Thấp – Trung bình**<br>*(3 slices)* | *Rủi ro:* Đọc lại các file fixture `.tcproj` v2 cũ trong bộ test hiện hữu.<br>*Giảm thiểu:* Giữ tương thích ngược đọc đầy đủ `schemaVersion: 2` với giá trị mặc định an toàn. |
| **Stage 1**<br>*(Phase 5)* | **`M5-01..M5-04` (`Batch 12`):** Cắm module trải ống ngoài qua `ITubeUnfoldAdapter`, dựng màn hình `FABRICATE` Split-View + `6m Bar Nesting`, xuất `TKXCAF Assembly` + `Production Pack` và gói lệnh máy `.tcjob / .tccalib`. | Hoàn tất trọn 48/48 functions của Master Roadmap; đồng thời bổ sung bộ kiểm định khả năng trải phẳng CAM làm Oracle cuối cho AI. | **Trung bình – Cao**<br>*(4 slices)* | *Rủi ro:* `M5-01` đang chờ module trải ống ngoài (`BLOCKED_EXTERNAL_UNFOLDER`).<br>*Giảm thiểu:* Có thể triển khai `M5-02, M5-03, M5-04` trước trên giao diện `ITubeUnfoldAdapter` với adapter giả lập/sẵn có, hoặc chạy song song **Stage 2** trong lúc chờ module ngoài. |
| **Stage 2**<br>*(Dual-Native IR)* | **`M-AI-01`:** Hợp nhất `CadWorkspaceDocument` (nâng Tube/Notch/Gusset/Scan thành nút DAG + thêm `hostSupport` bám `TopoRef` cho `Sketch` trên mặt khối 3D).<br>**`M-AI-02`:** Hiện thực `TopoRef v2` 3 tầng (`BRepTools_History` + `Semantic Key` + `BRepNet Signature`, sửa trục đường tròn kín, bỏ `int faceIndex` ở `OffsetFace`/`Shell`).<br>**`M-AI-03`:** Đưa `IFeatureDefinition` + `ParamSpecSchema` vào Tầng 2, thu gọn `ParametricFeatureEditOps.cpp`, hợp nhất `WorkspaceCommandRegistry`, `CadTransactionUndoCommand` và bật `FlightRecorder` (`.tctrace`). | Chuẩn hóa 100% cây tham số dùng chung cho cả DESIGN, FABRICATE và AI. | **Cao**<br>*(5–6 slices)* | *Rủi ro:* Chuyển đổi chữ ký của 15+ Solid/Tube features.<br>*Giảm thiểu:* Áp dụng đúng chiến lược `Strangler Fig` đã thành công ở Phase 0–4 — bọc adapter cuốn chiếu từng nhóm 3–4 features, giữ `100% CTest` xanh sau từng slice. |
| **Stage 3**<br>*(Sensors & Sandbox)* | **`M-AI-04`:** Nâng cấp `SketchSolver` 2 nhịp (`calculateFaileds=1` + 2-hop reverse map khi lỗi) & khử `abort()` trong `libslvs`.<br>**`M-AI-05`:** Mở rộng `tubecad_worker` (`sandbox-rpc` + ánh xạ `ImmutableRawMesh/ScanBvh` qua Read-Only Shared Memory `< 1 ms`).<br>**`M-AI-06`:** Xây `BRepTopologyExtractor` (`BRepNet` JSON), `CpuOrthoIdShader` + `VtkOffscreenSensor` (`VTK::IOImage`) + `HlrSvgExporter` (`TKHLR`), và `Verifier Loop` chấm điểm $R_{\text{total}}$. | Hoàn toàn độc lập với luồng chuột của UI chính (`0` rủi ro ảnh hưởng UX SOLIDWORKS). | **Trung bình – Cao**<br>*(3–4 slices)* | *Rủi ro:* Môi trường CI không có GPU OpenGL.<br>*Giảm thiểu:* Đã thiết kế sẵn `CpuOrthoIdShader` + `TKHLR` chạy thuần CPU 100% trên mọi máy chủ headless. |
| **Stage 4**<br>*(Sidecar & Co-Pilot)* | **`M-AI-07`:** Dựng bộ `AI-CAD Eval Suite` (`40` bài `L1..L4` + `Track B1/B2` runner).<br>**`M-AI-08`:** Xây dựng `tubecad-ai-sidecar` độc lập (MCP Client + bộ biên dịch `TubeScript` + vòng lặp `CADCodeVerify` 2 pha).<br>**`M-AI-09`:** Tích hợp UI nhẹ nhàng ở Tầng 4: công tắc `L0..L3`, `Ghost Preview` (`Tab` accept) và thanh lệnh `Ctrl+K`. | Mở khóa tiến hóa hàng ngày: cập nhật model/prompt/RL ở Sidecar mỗi ngày mà không cần biên dịch lại C++. | **Trung bình**<br>*(3 slices)* | *Rủi ro:* Thời gian suy luận của VLM trên bài toán `L4` nhiều bước.<br>*Giảm thiểu:* Thực thi bất đồng bộ trên worker pool và phát kết quả từng nhịp qua Stepwise Ghost Preview. |

---

## Phần 5. Năm Quyết Định Kiến Trúc Cần Chốt (Architectural Decisions for Sign-Off)

Để chuyển từ bản thiết kế chiến lược này sang kế hoạch thực thi từng chặng khi bạn cho phép mở khóa code, dưới đây là **5 quyết định kiến trúc trọng tâm** cần bạn phê duyệt:

| Mã QĐ | Vấn đề cần chốt | Phương án Khuyến nghị | Lý do cốt lõi |
| :-: | :--- | :--- | :--- |
| **AD-01** | **Thứ tự thực thi giữa `Stage 0` (Vá nền tất định & `.tcproj`) và `Phase 5` (`Batch 12`)** | Thực hiện **`Stage 0` (`M-CORE-01..03`) ngay đầu tiên**, trước hoặc song song lúc chờ module trải ống ngoài của `Phase 5`. | Vá ngay lỗi rơi `TubeFrameAssembly` / `ScanTransform` / `suppressed features` khi lưu `.tcproj` và lỗi `AddSolidFeatureCommand` xóa nhầm feature — mang lại giá trị bảo toàn dữ liệu tức thì cho người dùng CAD truyền thống. |
| **AD-02** | **Định dạng Biểu diễn Trung gian (Canonical IR) cho AI** | Chọn **IR Kép: `Stepwise CadTransaction` (chủ lực cho `L2–L4`) + `TubeScript` Pythonic Macro DSL (cho cụm `Sketch 2D` / `BentTube`)**. | Khắc phục triệt để tỷ lệ lỗi `68–70%` ở cấp `L3` của script `CadQuery` nguyên khối (`Text2CAD-Bench`) nhờ phản hồi nhãn mặt/cạnh `"B1.F1"`, `"B1.E5"` sau từng bước, đồng thời vẫn tiết kiệm token khi vẽ Sketch nhiều nét. |
| **AD-03** | **Mô hình Chạy thử Song song (Sandbox Isolation)** | Cô lập đa tiến trình qua **`tubecad_worker --mode=sandbox-rpc` + Read-Only Shared Memory cho STL/BVH** (chỉ dùng fork nội bộ có khóa mutex cho 1 preview đơn lẻ). | Bảo vệ cửa sổ `TubeCAD.exe` an toàn tuyệt đối 100% trước biến toàn cục `SolveSpace::SK/SYS`, `OCCT Interface_Static` và lệnh `abort()`, đồng thời gắn lưới STL `366 MB` trong `< 1 ms` không tốn thêm RAM. |
| **AD-04** | **Kiến trúc Cảm biến Thị giác cho VLM** | Cho phép bật liên kết **`VTK::IOImage` + `OCCT TKHLR`** (đã có sẵn trong Private SDK) kết hợp **`CpuOrthoIdShader` thuần CPU**. | Đảm bảo ảnh chiếu trực giao gắn nhãn + bản vẽ nét khuất chạy tốc độ cao cả trên máy trạm có GPU lẫn trên môi trường Worker/CI không màn hình. |
| **AD-05** | **Cơ chế Thu thập *Golden Traces* (`.tctrace`) & Triển khai Model** | Bật `FlightRecorder` **100% lưu cục bộ trên máy (`debug_output/traces/`, có nút tắt)**; hỗ trợ cấu hình Sidecar cắm cả **Cloud Frontier API** lẫn **Local Workstation VLM** qua cùng chuẩn MCP. | Tích lũy tự động kho dữ liệu thực chiến + cặp đối chiếu DPO từ thao tác `Undo/Edit` hàng ngày mà không rò rỉ dữ liệu thiết kế nhạy cảm của xưởng. |

---

## Phụ Lục Truy Vết Nhanh Tài Liệu Học Thuật $\rightarrow$ Thành Phần Kiến Trúc TubeCAD

| Bài báo gốc trong `docs/AI_native_cade_paper/` | Phát hiện định lượng cốt lõi | Ánh xạ vào Kiến trúc TubeCAD Dual-Native |
| :--- | :--- | :--- |
| **BRepNet** ([2104.00706](AI_native_cade_paper/02_2021_CVPR_BRepNet_Topological_Message_Passing_2104.00706.pdf), CVPR 2021, tr. 3–4, 7) | Đồ thị co-edge có hướng + cờ `Concave/Convex/Smooth` nhận diện vai trò mặt/cạnh bất biến tọa độ (bỏ convexity giảm `4.6%` IoU). | Kênh `brepWingedGraph` trong `CadContextSnapshot` & Tầng 3 của `TopoRef v2`. |
| **Point2CAD** ([2312.04962](AI_native_cade_paper/05_2024_CVPR_Point2CAD_Reverse_Engineering_PointClouds_2312.04962.pdf), CVPR 2024, tr. 3–4, 8) | Kiến trúc *Hybrid Analytic–Neural* đạt `F-score = 0.641..0.836`, thắng tuyệt đối mạng End-to-End thuần học sâu (`0.379`). | Giữ nguyên toán giải tích `TubeCAD.Scan` (`fitPlaneIrls`, `fitCylinderRansacLm`, `extractStudBolt`); AI chỉ khoanh vùng & gọi tool. |
| **CADCodeVerify** ([2410.05340](AI_native_cade_paper/08_2025_ICLR_CADCodeVerify_VLM_CAD_Code_Verification_2410.05340.pdf), ICLR 2025, tr. 4) | Vòng lặp 2 pha (sửa lỗi biên dịch OCCT + bộ câu hỏi nhị phân Yes/No trên 4 góc nhìn) giảm `7.30%` CD và tăng `5.5%` tỷ lệ thành công. | Kiến trúc `Verifier Loop` 2 pha trong `tubecad_worker` + `tubecad-ai-sidecar`. |
| **CAD-MLLM** ([2411.04954](AI_native_cade_paper/09_2025_CAD-MLLM_Multimodal_Conditioned_CAD_2411.04954.pdf), 2025, tr. 14) | Đề xuất 4 chỉ số tô-pô (`SegE, DangEL, SIR, FluxEE`) và chứng minh ảnh *Perspective* gây méo tỷ lệ cho VLM. | Khóa chiếu `Orthographic 2×2` + kiểm tra `DangEL == 0`, `SIR == 0` ở cổng chặn Pha 1. |
| **CADFusion** ([2501.19054](AI_native_cade_paper/13_2025_ICML_CADFusion_Visual_Feedback_LLM_CAD_2501.19054.pdf), ICML 2025, tr. 4–5, 17) | Luân phiên SFT + Visual DPO giải quyết tính *many-to-one* nhưng nhạy tham số của CAD (`CD = 19.89`). | `FlightRecorder` tự động gom cặp `(Rejected, Chosen)` từ hành vi `Undo/Edit` thực tế làm dữ liệu DPO. |
| **CAD-Coder** ([2505.14646](AI_native_cade_paper/10_2025_CAD-Coder_OpenSource_VLM_CAD_Code_2505.14646.pdf), MIT 2025, tr. 10–11) | Fine-tune với `LR = 2e-5` gây quên lệnh `.fillet()`; hạ xuống `LR = 1e-5` giữ trọn khả năng suy luận phép toán nâng cao. | Quy tắc `LR <= 1e-5` + trộn đủ 15+ feature types khi huấn luyện model local từ `.tctrace`. |
| **cadrille** ([2505.22914](AI_native_cade_paper/11_2025_Cadrille_Multimodal_CAD_Reconstruction_RL_2505.22914.pdf), ICLR 2026, tr. 1–6) | Kết hợp đa phương thức sinh mã thực thi + Online RL (`Dr.CPPO`, phạt `-10` cho hình lỗi) thắng tuyệt đối 10 benchmark. | Thiết kế Worker Pool đa tiến trình + hàm thưởng thực thi $R_{\text{total}} \in [-10, +10]$ tích hợp DFM xưởng. |
| **Text2CAD-Bench** ([2605.18430](AI_native_cade_paper/12_2026_Text2CAD-Bench_Parametric_CAD_Benchmark_2605.18430.pdf), 2026, tr. 4, 7, 18) | Tháp ngữ cảnh 4 tầng; chỉ ra script `CadQuery` one-shot sập `68–70%` ở `L3` do đoán mù bộ chọn mặt/cạnh trung gian. | Chọn `Stepwise CadTransaction` có phản hồi nhãn tô-pô cho `L2–L4` + cấu trúc `AI-CAD Eval Suite` 4 tầng `L1..L4`. |
