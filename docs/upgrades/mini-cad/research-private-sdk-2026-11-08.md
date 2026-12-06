# SDK riêng cho Mini CAD — research và giới hạn bằng chứng

Date: 2026-11-08. Task: SC-G0-00-P1 planning. State: DOCUMENTED.
Đầu vào: [dependency readiness](G0-00-DEPENDENCIES.md), [inventory/hash local](../../../debug_output/mini_cad_sdk_planning_inventory_20261108.json). Outcome đề xuất: [spec](specs/G0-00-P1-private-sdk.md), [execution plan](plans/2026-11-08-g0-00-p1-private-sdk.md).

## 1. Bài toán và lựa chọn

Fresh baseline dừng trước configure: VTK candidate 9.4.1 không có GUISupportQt; root CMake còn dependency/deployment paths máy cũ. User chọn **“Chuẩn bị spec/plan SDK riêng trong project (đề xuất)”**. Đây là authorization planning, chưa phải download/install/build hoặc patch CMake.

| Phương án | Lợi ích | Hạn chế | Kết luận |
|---|---|---|---|
| Dùng trực tiếp peer SDK hiện tại | Ít thao tác chuẩn bị | VTK không có Qt; phụ thuộc đường dẫn project khác, OCCT imports chưa relocate | Không đủ cho viewer |
| Copy Qt/OCCT phù hợp, build VTK Qt6 và install Eigen trong workspace | Giữ Qt đã locate, độc lập peer runtime, bám VTK 9.3 của legacy | Cần dung lượng/thời gian build, probe ABI, consumer adaptation | Đề xuất cho P1 |
| Rebuild toàn bộ Qt/OCCT/VTK | Chủ động cấu hình mọi package | Phạm vi và thời gian lớn hơn prerequisite baseline; chưa có nhu cầu chứng minh | Chưa chọn |

Tách prerequisite thành **P1 private SDK + probe**, rồi **P2 TubeCAD CMake portability/deployment**, sau đó chạy lại SC-G0-00. P1 pass chỉ xác nhận SDK consumer nhỏ hoạt động; P2 mới nối app/worker/libs/tests vào SDK.

## 2. Matrix và provenance

| Package | Version đề xuất | Nguồn vật liệu | Cách dùng |
|---|---|---|---|
| Qt | 6.8.3 MSVC2022 x64 | Peer `out/sdk/qt` + archive local đã fingerprint | Copy nguyên prefix gồm tools/plugins/licenses; giữ peer read-only |
| OCCT | 7.9.0 vc144 x64 | Peer `out/sdk/occt-vc144-64` | Copy nguyên prefix; relocate imported properties tại consumer |
| OCCT third-party | Bundle đi kèm | Peer `out/sdk/3rdparty-vc14-64` | Copy bundle trừ Qt5 và VTK9.4; giữ library/DLL đúng cặp |
| VTK | 9.3.1 | Official repo, tag `v9.3.1` | Resolve tag → commit lock lúc execution, build shared Release với Qt6 |
| Eigen | 3.4.0 | Bundled source `libs/TubeCAD.Solver/thirdparty/solvespace/extlib/eigen` | Install header/config vào prefix riêng; snapshot source hash |
| GLEW | Nội bộ VTK: 2.2.0 | Vendored VTK 9.3.1 | Không cần SDK GLEW độc lập cho consumer không dùng GLEW trực tiếp |

Root hiện yêu cầu 15 VTK components, đã đối chiếu `CMakeLists.txt`: CommonCore, CommonDataModel, CommonExecutionModel, FiltersCore, FiltersSources, FiltersGeometry, InteractionStyle, InteractionWidgets, RenderingCore, RenderingOpenGL2, RenderingUI, RenderingLOD, RenderingAnnotation, GUISupportQt, IOGeometry. P1 phải tìm được tất cả. Không bật nguyên Qt group YES vì có thể kéo thêm QtQuick/SQL ngoài QtBase.

Các archive fingerprints là **hash của file local**, không là checksum đã đối chiếu nhà phát hành:

| Local archive dưới peer `out/downloads/` | Bytes | SHA-256 |
|---|---:|---|
| qt-6.8.3-msvc2022-qtbase.7z | 39484220 | 41688269FAC0565DB956C66D9EECAE777D16197E0C02CD81B88640C1F5D73D3F |
| occt-vc144-64.zip | 52025424 | C700A5DD6971813DA00B026E622F6049906E9D1AD784CF27B9EFEBF76A0338CA |
| 3rdparty-vc14-64.zip | 193789890 | F25BE51AF6160A2DB74D19A4ADC0C08728517822167B01459F8E775927A2A2F6 |

Execution dùng extracted trees đã locate, vì vậy còn phải hash từng file trước/sau copy và so tập file; không suy rằng archive hash chứng minh tree tương ứng. Chưa xác minh VTK tag commit hay release archive checksum trong lượt research; plan lấy commit từ official remote và khóa trước build, không ghi một SHA phỏng đoán.

## 3. Version/API đã kiểm từ primary sources

- VTK 9.3.1 cho phép chọn Qt6 qua `VTK_QT_VERSION=6`; GUISupportQt chứa QVTKOpenGLNativeWidget và cần Qt OpenGL/Widgets/OpenGLWidgets. [vtkQt.cmake](https://raw.githubusercontent.com/Kitware/VTK/v9.3.1/CMake/vtkQt.cmake), [GUISupportQt CMake](https://raw.githubusercontent.com/Kitware/VTK/v9.3.1/GUISupport/Qt/CMakeLists.txt).
- Chọn module YES và để groups StandAlone/Rendering/Qt DONT_WANT để build required dependency closure. `NO` cấm module và có thể chặn dependency; không dùng NO cho các group chứa required modules. [Module mechanism](https://raw.githubusercontent.com/Kitware/VTK/v9.3.1/CMake/vtkModule.cmake).
- Shared/install SDK, tắt remote/testing/wrapping, dùng third-party nội bộ và install package tại `lib/cmake/vtk-9.3` theo layout versioned. Các flags trong recipe đối chiếu source; configure vẫn phải kiểm cache và cảnh báo unused variables. [VTK root CMake](https://raw.githubusercontent.com/Kitware/VTK/v9.3.1/CMakeLists.txt).
- Vendored GLEW là 2.2.0; lựa chọn external sẽ tìm GLEW package. Đây là căn cứ đề xuất bỏ standalone FindGLEW của TubeCAD ở P2 khi dùng private VTK internal GLEW. [GLEW CMake](https://raw.githubusercontent.com/Kitware/VTK/v9.3.1/ThirdParty/glew/CMakeLists.txt).
- VTK có submodule VTK-m; module third-party tên `VTK::vtkvtkm`. Recipe không lấy submodule và cấm module này cho tập hiện tại; closure cần nó thì ghi thay đổi dependency trước, không tự kéo branch release. [VTK .gitmodules](https://raw.githubusercontent.com/Kitware/VTK/v9.3.1/.gitmodules), [module name](https://raw.githubusercontent.com/Kitware/VTK/v9.3.1/ThirdParty/vtkm/vtk.module).
- Qt deployment cần DLLs và platform plugin đúng cấu hình. Probe đặt plugin path riêng và dùng offscreen; app GUI sẽ cần qwindows ở P2. [Qt 6.8 Windows deployment](https://doc.qt.io/qt-6.8/windows-deployment.html).
- Windows `GetModuleFileNameW` cho đường dẫn module đã load trong process; phải kiểm lỗi/truncation. Probe dùng đường dẫn thực để phát hiện runtime ngoài prefix. [Microsoft API](https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-getmodulefilenamew).

## 4. Discoveries local chi phối thiết kế

1. Scan source/CMake ngoài thirdparty hiện chỉ thấy GLEW ở root lines 44–46; chưa thấy direct client GLEW header/call/link. Phải scan lại ở P2 vì working tree có thể đổi. Không bỏ GLEW trong task tài liệu này.
2. OCCT config tự tính install prefix nhưng imported link properties chứa `C:/work/occt/3rdparty-vc14-64`. Peer helper `cmake/RelocateOcctWindows.cmake` là working reference; chỉ patch target properties trong consumer, giữ package bytes.
3. OCCT Foundation targets link `tbb12_debug.lib`/`tbbmalloc_debug.lib`; dumpbin của TKernel cho thấy `tbb12_debug.dll` và `jemalloc.dll`. Tên debug không đủ kết luận binary sai: giữ vendor pair, kiểm loaded paths và runtime probe trước quyết định khác.
4. Peer bundle chứa Qt5 và VTK9.4 không Qt. Loại hai directory này khỏi copy, không đưa toàn bộ bundle bins lên PATH; chỉ Qt6/VTK9.3 và OCCT third-party bins được consumer dùng.
5. CMake/CTest 3.31.6-msvc6, Git 2.56.0, MSVC 14.44.35207 locate trong VS2022 Community. Tools ngoài PATH; recipe dùng absolute paths. Chưa compile/link stack này.
6. Disk free space chưa establish: Get-PSDrive/CIM không cho giá trị dùng được. Execution phải lấy số bytes thực trước copy/clone/build; không coi null là 0 hoặc vô hạn.

## 5. Giới hạn và điều kiện đổi đề xuất

ABI Qt6.8.3/VTK9.3.1/OCCT7.9 với MSVC hiện tại mới là candidate. P1 compile/link/offscreen probe phải xác minh. Probe không render OpenGL, không chứng minh app viewer hoạt động, không đóng Q02/G0/W1/W2.

Nếu tag không resolve, copy tree đổi giữa lúc chạy, import target còn prefix máy cũ, có DLL ngoài prefix, wrong version, lack disk evidence hoặc native command nonzero: ghi failure và giữ output để resume. Không sửa geometry, expected volume/tolerance hoặc trộn runtime cũ để vượt probe.

NotebookLM/Tavily/Deep Research connector không có trong session đã khảo sát; dùng local evidence và official web sources, không giả kết quả dịch vụ khác.
