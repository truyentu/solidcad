# SC-G0-00 — Toolchain và baseline build/test

Revision: 0.1. Date: 2026-11-08. State: APPROVED for baseline execution (DEC-SC-008).
Authorization: user đã yêu cầu viết spec/plan, sau khi nhận tài liệu và hỏi next step đã yêu cầu “tiếp”. Scope source-preserving baseline được thực thi theo DEC-SC-008; không mở rộng thành toàn upgrade hoặc install/global-config.

Parent: [master SPEC 0.2](../SPEC.md), [ROADMAP](../ROADMAP.md). Execution: [G0-00 plan](../plans/2026-11-08-g0-00-baseline.md). Live progress: [UPGRADE_STATUS](../UPGRADE_STATUS.md).

## 1. Outcome và ranh giới

Trước khi sửa sketch frame, scan fidelity hoặc body history, có một baseline tái lập được từ **working tree hiện tại** trên máy này: biết chính xác source snapshot, toolchain/dependencies, configuration, các target được build, test nào đã chạy và limitation của bằng chứng.

SC-G0-00 thuộc REQ-SC-06, đóng góp Q02. Nó không nghiệm thu F12/Q01 hoặc geometry của W1/W2. Acceptance Q02 chỉ được đánh dấu khi fresh configure/build/test thành công và command/environment tái lập được. Một báo cáo thiếu dependency có giá trị điều tra nhưng không làm Q02 hay SC-G0-00 thành VERIFIED.

**Trong scope:** read-only discovery; source/fixture snapshot; package/backend preflight; build directory mới; build Release các default targets gồm TubeCAD, tubecad_worker, modular libraries và tests; CTest inventory/run; logs và checkpoint. Không cần thay source để thực hiện nhánh baseline này.

**Để lát sau:** assertions/fixture mới (SC-G0-01), sửa plane/units (SC-G0-02), fixes geometry/persistence/UI; chuyển backend hoặc dependency version; chạy GUI thật, readstep, SOLIDWORKS automation hay worker trên dữ liệu user. Native save/export không thay behavior trong lát này; các test hiện có có thể tạo output trong build directory mới.

## 2. Lựa chọn thiết kế

| Cách làm | Trade-off | Quyết định đề xuất |
|---|---|---|
| Build directory mới, giữ nguyên source và options CAD hiện tại | Cần locate đúng dependency stack; thấy lỗi nền thật | Chọn cho SC-G0-00 |
| Reuse build cache đang có | Ít thao tác nhưng cache trỏ sang E:/DEV_CONTEXT_PROJECTs, không gắn đúng checkout này | Không dùng làm baseline |
| Refactor package/deployment paths trước | Giải quyết portability nhưng thay build inputs trước baseline | Nếu cần, thành prerequisite SC-G0-00-P1 riêng; giữ snapshot trước thay đổi, không lẫn vào kết quả source chưa sửa |

Không giảm test scope, tắt SolveSpace hoặc tắt model integration để có kết quả xanh. Nhánh diagnostic được ghi riêng và không thay baseline contract.

## 3. Evidence khảo sát trong lượt planning

Source: branch `feature/step-bent-to-straight`, HEAD `14231f7b6519110cc200eaaea0f9e27003f806ed`, 222 status entries tại snapshot; có cả source đã sửa, untracked files và deletion có sẵn. Không restore hoặc stage chúng. Snapshot không còn đại diện nếu working tree đổi sau mốc này.

[Planning inventory](../../../../debug_output/mini_cad_g0_planning_inventory_20261108.json) lưu đường dẫn/version, git status, 21 source hashes và 5 fixture hashes. Đây là discovery, không là build baseline.

| Thành phần | Đã quan sát thực tế |
|---|---|
| Visual Studio | Community 2022 17.14; vswhere xác nhận VC.Tools.x86.x64 |
| CMake / CTest | 3.31.6-msvc6, bundled trong Visual Studio; `--version` và CLI help đã đọc |
| Git / Ninja | Git 2.56.0.windows.4, Ninja 1.12.1, bundled trong Visual Studio |
| MSBuild / compiler | Files có sẵn; MSBuild file version 17.14.60.43110, cl file version 19.44.35229.0; chưa compile |
| PATH | Các tool trên không resolve bằng Get-Command; dùng absolute paths/VS discovery, không sửa PATH toàn máy |
| Qt6/VTK/OCCT/Eigen3/GLEW | Chưa locate được package set trong repo, các roots/hints đã kiểm; không kết luận chúng vắng trên toàn disk |
| CTest | 33 registrations từ tests/CMakeLists.txt; chưa chạy discovery trong build tree mới |
| Fixtures legacy | 5 STEP files trong manifest có SHA-256 khớp; expectedStatus đều not-comparable, không là golden scan/CAD |

Các hints `CMAKE_PREFIX_PATH`, `Qt6_DIR`, `VTK_DIR`, `OpenCASCADE_DIR`, `Eigen3_DIR`, `CONDA_PREFIX`, `VCPKG_ROOT`, `QT_PLUGIN_PATH` đang unset. Chi tiết phạm vi search ở inventory; không tự install hoặc dựng lại user directory cũ để lấp các path.

## 4. Source map và điểm dễ tạo false pass

| File | Sự thật cần giữ khi chạy |
|---|---|
| [root CMakeLists](../../../../CMakeLists.txt) | App thực `src/main.cpp`/`src/app`; tests và modular libs mặc định OFF; dùng các options bên dưới |
| [solver CMake](../../../../libs/TubeCAD.Solver/CMakeLists.txt), [wrapper](../../../../libs/TubeCAD.Solver/thirdparty/build-slvs/CMakeLists.txt) | ON có thể chỉ warning rồi dùng stub nếu wrapper mất; phải kiểm slvs target và backend thực |
| [tests CMake](../../../../tests/CMakeLists.txt) | 33 names/targets tại snapshot; không mặc định test count cũ 9/9 là suite hiện tại |
| [solver test](../../../../libs/TubeCAD.Solver/tests/test_sketch_solver.cpp) | In Backend: Stub/SolveSpace; có nhánh chỉ in FAILED/SKIPPED. Exit 0 chưa đủ chứng minh mọi solver assertion |
| [MainWindow test](../../../../tests/Integration/test_mainwindow_integration.cpp) | Có QApplication nhưng không instantiate MainWindow; dùng cassert, Release có nguy cơ mất checks |
| [hybrid CAD test](../../../../tests/Integration/test_hybrid_cad.cpp) | Có TEST_ASSERT riêng, phải đọc exit/output thực; không đồng nhất mọi test với cassert |
| [worker CLI test](../../../../tests/Unit/test_tubecad_worker_cli.cpp) | Kiểm WorkerResult JSON; không spawn tubecad_worker executable |
| [STEP unfolder test](../../../../tests/Unit/test_step_only_tube_unfolder.cpp) | Hai optional real-data checks có thể in Skipping rồi return; path tương đối theo test working directory |
| [fixture manifest](../../../../tests/fixtures/step-unroll/manifest.json) | sourcePath máy cũ là metadata; 5 fixtures đã copy trong repo. Không cần truy cập readstep path cũ để hash chúng |

Root CMake còn normal-variable assignments cho `GLEW_DIR`, `OpenCASCADE_DIR`, `EIGEN3_INCLUDE_DIR`, OCCT thirdparty/bin và conda/Qt deployment paths. `-DOpenCASCADE_DIR=...` đơn lẻ **không bảo đảm override được normal set trong source**. Các post-build copy qwindows/qmodernwindowsstyle có thể làm app build fail dù compile/link đã xong.

## 5. Build và runtime contract

1. Windows x64, C++17; generator `Visual Studio 17 2022`, `-A x64`; Release. Không dùng Ninja chỉ vì có sẵn nếu chưa chuẩn bị compiler environment tương ứng.
2. Options bắt buộc: `TUBECAD_BUILD_NEW_LIBS=ON`, `TUBECAD_BUILD_TESTS=ON`, `TUBECAD_USE_NEW_MODEL=ON`, `TUBECAD_USE_SOLVESPACE=ON`; giữ `TUBECAD_USE_NEW_GEOMETRY=OFF`, `TUBECAD_USE_NEW_VIEWER=OFF` như snapshot.
3. Dependency stack có cùng Windows architecture/runtime phù hợp: Qt6 Core/Gui/Widgets/OpenGLWidgets; VTK với GUISupportQt; OCCT có các TKDE* targets root yêu cầu; Eigen3; GLEW; SolveSpace source và mimalloc. Ghi version thực; không tự đổi OCCT/VTK/Qt major để làm configure pass.
4. Build output riêng `out/mini-cad-g0-00/<run-id>/`, evidence riêng `debug_output/mini-cad-g0-00/<run-id>/`. Không reuse cache, `--fresh`, clean hoặc xóa build cũ; mỗi configure retry đổi run-id.
5. CMAKE_HOME_DIRECTORY sau configure phải bằng checkout hiện tại. Kiểm options, generator/platform và package locations trong cache/generated files; yêu cầu libslvs thực được build và solver output `Backend: SolveSpace`.
6. Build default all-target graph. Không chỉ build một test nhẹ rồi báo app/model đã build. Ghi lệnh và exit code cả compile/link/deployment.
7. CTest `-C Release`, đầy đủ registered suite; không regex lọc ở lần acceptance. JSON inventory phải bằng names từ source hiện tại và mọi executable tồn tại dưới build tree mới. Zero tests là lỗi.
8. DLL/plugin environment chỉ trong process chạy test; lưu các path được dùng và restore ở finally. QApplication test có thể dùng `QT_QPA_PLATFORM=offscreen`, nhưng không ghi thành visual/UI rendering evidence.
9. Mandatory synthetic/model cases phải chạy; optional real-data skip phải nêu tên/reason, không nâng thành real-scan verification. Luôn lưu full CTest output và JUnit để phân biệt CTest status với nội bộ test tự skip.
10. Không sửa expected/tolerance, assertion mode hoặc test registration trong lát baseline. Các hạn chế F12 được ghi riêng, chuyển SC-G0-01.

## 6. Acceptance và evidence

| AC ID | Điều kiện kiểm được | Evidence bắt buộc |
|---|---|---|
| AC-G000-01 | Xác định cwd, branch/commit/dirty state và source trước chạy; giữ nguyên source/fixtures | git status + diff, SHA-256 manifest trước/sau, command timestamp |
| AC-G000-02 | Resolve toolchain thật, version/help và x64 generator | Tool paths/version, VS instance/VC component, CMake help |
| AC-G000-03 | Package/config/DLL/plugin paths tồn tại và tương thích source CMake; SolveSpace source đủ | Resolved machine profile, dependency report; nếu thiếu phải stop trước build |
| AC-G000-04 | Configure vào directory mới thành công, đúng root/options/backend | configure stdout/stderr/exit, CMakeCache, generated slvs target |
| AC-G000-05 | Default Release build thành công, có app/worker/tests mới | build stdout/stderr/exit, executable paths/hashes/times |
| AC-G000-06 | Inventory không mất test, count > 0 và command paths thuộc build mới | CTest JSON + đối chiếu registrations hiện tại |
| AC-G000-07 | Full CTest Release exit 0; không có mandatory case bị skip hay backend giả | output log, JUnit, SketchSolverTest verbose, limitations matrix |
| AC-G000-08 | Kết quả và next action phục hồi được qua session, source không đổi bởi baseline | summary/checkpoint, source-after comparison, status/log links |

Trace: `SC-G0-00 → REQ-SC-06 → Q02 → AC-G000-01…08`. F12/Q01 là dependency cho độ tin cậy của gate G0 sau này, chưa được nghiệm thu bởi baseline chạy xanh.

## 7. Kết quả và xử lý failures

| Baseline result | Ý nghĩa và hành động |
|---|---|
| PASS_WITH_LIMITATIONS | AC đủ; registered tests chạy pass, có limitations F12/optional real-data ghi rõ. Có thể đóng SC-G0-00 với evidence Q02, chưa đóng G0/F12/W1/W2 |
| TEST_FAILURES | Configure/build xong, full run đã ghi nhận failures. Phân loại infra/domain/assertion, giữ expected; task chưa VERIFIED, có thể lập task fix có repro |
| ENVIRONMENT_INCOMPLETE | Thiếu package/runtime hoặc package paths không dùng được với source hard-code. Lưu tên/path cần thiết và prerequisite; không chạy binary cũ thay thế |
| CONFIGURE_FAILED / BUILD_FAILED | Ghi phase/command/exit/log và target/path đầu gây lỗi. Không kết luận test fail khi chưa chạy |
| INVENTORY_INVALID / BACKEND_INVALID | 0/missing tests, command trỏ build cũ hoặc solver stub. Không coi exit 0 là acceptance |

Khi package được tìm ở vị trí khác hard-code: ghi prerequisite `SC-G0-00-P1` về CMake package/deployment portability với affected variables cụ thể; cần scope/plan riêng trước thay source. Nếu cần install/download mới, lập danh sách package/version/đích cài từ dependency report trước khi xin authorization cần thiết. Không hỏi user nhập lại thông tin tools đã locate.

Không đánh dấu toàn task complete chỉ vì đã viết báo cáo ENVIRONMENT_INCOMPLETE. Thực thi được resume ở bước thiếu prerequisite với run-id mới, giữ nguyên evidence lần trước.

## 8. Review và revision

Đã tự review phạm vi, mapping, source links và sự khác nhau giữa discovery/build/test/UI evidence. Không đổi geometry/schema/API nên không có quyết định dung sai scan mới. Dependency paths chưa có là một precondition được nêu rõ, không giả thành lệnh configure đã chạy.

Revision 0.1: chọn SC-G0-00 từ roadmap, định nghĩa acceptance và failure branches; execution scope được xác nhận tại DEC-SC-008. Approval metadata không thay acceptance hoặc mở scope khác.

Clarification 2026-11-08 / DEC-SC-010: tên P1 prerequisite chung phía trên được tách thành [P1 private SDK/probe](G0-00-P1-private-sdk.md) và P2 CMake portability/deployment theo integration contract trong P1 spec. Không đổi AC-G000-01…08 hoặc baseline scope/approval; rerun baseline lấy source boundary mới sau prerequisite.
