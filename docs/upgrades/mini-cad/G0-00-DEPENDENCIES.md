# SC-G0-00 — Dependency readiness và prerequisite

Historical attempt: 2026-11-08, **ENVIRONMENT_INCOMPLETE**. Current acceptance xem checkpoint bên dưới.
Live status: [UPGRADE_STATUS](UPGRADE_STATUS.md). Contract: [slice spec](specs/G0-00-baseline.md). Plan đang dùng: [revision 0.4](plans/2026-11-08-g0-00-baseline.md).

Checkpoint2026-11-09: P1 READY/P2 VERIFIED; sau [F1 fixture corrections](reports/2026-11-09-baseline-failures.md), fresh [baseline03](../../../debug_output/mini-cad-g0-00/20261109_baseline_03/summary.json) configure/build/runtime PASS, full CTest33/33, source391/delta0. SC-G0-00/Q02 VERIFIED / PASS_WITH_LIMITATIONS; G0/F12/Q01/GUI/production conversion chưa đóng. Plan0.4 ghi post-F1 boundary adapter DEC-SC-013; acceptance giữ nguyên. Baseline02 TEST_FAILURES31/33 và readiness08/11 bên dưới là historical evidence, giữ nguyên logs.

## Đã thực hiện

Run `20261108_123001_483`: [summary](../../../debug_output/mini-cad-g0-00/20261108_123001_483/summary.json), [dependencies](../../../debug_output/mini-cad-g0-00/20261108_123001_483/dependencies.json), [commands](../../../debug_output/mini-cad-g0-00/20261108_123001_483/commands.jsonl).

- Task 1: native tools/help, git HEAD/status/diff và snapshot **383 source files**. [Source delta](../../../debug_output/mini-cad-g0-00/20261108_123001_483/source-delta.json) rỗng sau preflight; không sửa code/CMake/test hoặc SDK khác.
- Task 2: env hints, 17 candidate roots, uninstall registry; mở rộng tìm tên CMake package config trong Program Files, Program Files (x86), ProgramData, coding_project và Downloads. Có directories bị access denied nên search exit 2; không kết luận vắng package toàn máy.
- Task 6: ghi outcome/failures/next action. Configure, build, CTest và GUI **NOT_RUN**, vì precondition chưa đủ; không chạy binary cũ thay thế.
- Native command helper trong plan 0.1 nhầm PowerShell `$?` với native exit khi Git ghi cảnh báo LF/CRLF. Đã sửa plan 0.2, kiểm lại Git warning-success native/helper đều 0 và actual native failure đều 129. Đây là sửa hướng dẫn/logging, không phải sửa source CAD.

## Package matrix đã xác minh bằng file/config

SDK candidate root: `C:/Users/admin/Documents/coding_project/general_asking/laser_asking/out/sdk`. Chỉ đọc; không thay đổi project/SDK này.

| Package | Đã tìm thấy | Readiness cho TubeCAD |
|---|---|---|
| Visual Studio tools | VS Community 2022, CMake/CTest 3.31.6-msvc6, Git 2.56.0, compiler/MSBuild files | Native commands resolve bằng absolute paths; chưa chứng minh compile/link |
| Qt6 | `sdk/qt`, config version **6.8.3**, Core/OpenGLWidgets headers, import libs, DLLs, offscreen plugin | Candidate phù hợp components cần thiết; ABI/full app chưa kiểm runtime |
| OCCT | `sdk/occt-vc144-64`, config **7.9.0**, TopoDS header, TKDESTEP import lib/DLL | Candidate có source targets cần; imported target properties còn đường dẫn `C:/work/occt/3rdparty-vc14-64` phải relocate trong project tiêu thụ |
| VTK | `sdk/3rdparty-vc14-64/vtk-9.4.1-x64`, config **9.4.1** | **Không dùng được cho Qt viewer hiện tại:** available components không có GUISupportQt; thiếu QVTKOpenGLNativeWidget.h và vtkGUISupportQt-9.4.lib |
| Eigen3 | Bundled SolveSpace source, Macros.h **3.4.0**, Eigen/Core tồn tại | Có header source, chưa có installed Eigen3Config.cmake cho root find_package; có thể chuẩn bị package output riêng trong workspace |
| GLEW | Chưa tìm được development headers/import lib trong roots đã kiểm | Root CMake vẫn REQUIRED; DLL glew32 cũ không thay dev package |
| SolveSpace/mimalloc | wrapper, slvs.h, src/slvs/lib.cpp, mimalloc CMake và Eigen/Core: 5/5 | Source prerequisites có sẵn; chưa compile/libslvs backend verify |

[Package-config search](../../../debug_output/mini-cad-g0-00/20261108_123001_483/package-config-search.json) lưu ba matches và limitations. [Dependency report](../../../debug_output/mini-cad-g0-00/20261108_123001_483/dependencies.json) lưu probe SHA-256. Legacy runtime dưới build/bin/Release có Qt6Core 6.8.3 và TKernel 7.8.1 theo file version; không lấy chúng làm version evidence cho fresh source build/OCCT 7.9.

## Prerequisite refinement — SDK rồi CMake integration

Mục tiêu: đưa build tới nơi nó tiêu thụ được dependency paths thực, giữ geometry/units/history của CAD. User đã chọn chuẩn bị spec/plan SDK riêng trong project tại DEC-SC-009; không còn chờ câu trả lời nguồn VTK.

Tên P1 trước đây là umbrella prerequisite. DEC-SC-010 đề xuất tách thành:

- **SC-G0-00-P1 private SDK/probe:** [spec0.1](specs/G0-00-P1-private-sdk.md), [plan0.1](plans/2026-11-08-g0-00-p1-private-sdk.md), [research](research-private-sdk-2026-11-08.md). Qt6.8.3 + OCCT7.9.0 + bundled Eigen3.4.0 + official VTK9.3.1 build Qt6, có provenance và runtime probe riêng.
- **SC-G0-00-P2 CMake portability/deployment:** integration contract trong P1 spec; lập spec/plan riêng sau SDK outcome. Các yêu cầu discovery/deployment dưới đây thuộc P2.
- **SC-G0-00 rerun:** khi prerequisites đủ, lấy source boundary mới sau P2 và chạy lại baseline đã được phép. P1 pass chưa là baseline pass.

Chi tiết build/deployment cần giữ:

1. Viết spec/plan nhỏ cho CMake portability: thay normal hard-coded assignments bằng package/cache inputs có validation. File chính: root CMakeLists.txt; nếu tách helper thì dưới cmake/. Không sửa src/, model hoặc test expected/tolerance để vượt baseline.
2. Bao phủ cả discovery **và** deployment: GLEW_DIR, OpenCASCADE_DIR, EIGEN3_INCLUDE_DIR, OCCT_3RDPARTY_DIR, OCCT_BIN_DIR, OCCT_3RDPARTY_BIN_DIRS, CONDA_BIN_DIR, QT_PLUGINS_DIR, debugger/runtime paths. Đổi mỗi OpenCASCADE_DIR vẫn chưa đủ.
3. Relocate OCCT imported-target properties trong local consumer scope; không patch package ở SDK project bên cạnh. Có working example để đọc tại `general_asking/laser_asking/cmake/RelocateOcctWindows.cmake`; phải review properties/transitive libs thực trước tái dùng.
4. Resolve **VTK có GUISupportQt build với Qt6**: ưu tiên SDK có sẵn nếu user cung cấp; nếu phải build/download thì dùng workspace riêng `out/mini-cad-sdk/`, ghi source URL/tag/hash và quyết định version trước chạy. Không tự coi VTK 9.4.1 không Qt tương đương stack VTK 9.3 legacy.
5. Chuẩn bị Eigen3 package từ bundled 3.4.0 vào output riêng; resolve GLEW dev package còn REQUIRED theo source. Nếu đề xuất bỏ legacy GLEW requirement, phải chứng minh không có direct usage và dependency graph của VTK được chọn, ghi decision thay vì âm thầm đổi contract build.
6. Không thay cache build/ cũ hoặc SDK ngoài workspace. Nếu phải download/install, chuẩn bị package/version/path/commands cụ thể trước bước authorization tương ứng; scope baseline hiện tại không chứa install/global config.
7. Sau prerequisite, snapshot lại source tại boundary mới rồi chạy lại SC-G0-00 bằng run-id mới. Giữ reports hiện tại, ghi rõ baseline sau build-portability patch; không tuyên bố đó là baseline của CMake trước patch.

P1 spec/plan execution được phép tại DEC-SC-011; actual setup/build/probe evidence xem UPGRADE_STATUS, không dùng readiness note này thay live progress. OCCT vendor TBB imports cần giữ debug-named DLL/libs đúng cặp. G0-01/02 tiếp tục sau baseline đủ; không chuyển sang sửa sketch frame để né môi trường chưa kiểm được.
