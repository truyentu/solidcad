# SC-G0-00-P2 CMake Portability Implementation Plan

> For agentic workers: dùng executing-plans inline, tuần tự. Không delegate/worktree/commit/push/delete. Current user approval DEC-SC-012 cho phép sequence P2 cần thiết rồi rerun baseline; không hỏi lại routine implementation/build/test.

**Goal:** App/worker/tests dùng P1 SDK có kiểm chứng và fresh baseline từ source boundary sau portability.
**Architecture:** Manifest-driven discovery + consumer-local OCCT relocation + một ALL deployment target cho shared executable output.
**Tech stack:** Windows x64, VS2022/MSVC19.44, CMake/CTest3.31.6, PowerShell5.1 ASCII scripts; P1 SDK exact versions.

Revision0.1 — 2026-11-09. State: APPROVED trong sequence DEC-SC-012. Contract: [P2 spec](../specs/G0-00-P2-cmake-portability.md). Live progress: [status](../UPGRADE_STATUS.md).

## Task1 — Approval, snapshot và repro trước change

Covers AC-P2-01/08. RunP2 `20261109_p2_01`, SDK giữ `20261108_p1_01`.

- [x] Review P1 READY/validation, root/libs/tests CMake và no direct GLEW usage; đọc installed help GET_RUNTIME_DEPENDENCIES.
- [x] Ghi DEC-SC-012/current authorization; snapshot source383 + root copy/diff/git status vào debug_output/mini-cad-p2/20261109_p2_01. Root/SDK hashes phải khớp P1 trước mutation.
- [x] Repro old root bằng fresh diagnostic configure với explicit private package dirs và baseline flags. Expected nonzero do standalone GLEW/hard-coded paths; lưu actual first failure, không claim geometry regression.

## Task2 — Manifest/discovery và CMake edits

Covers AC-P2-02/03/04. Files: create `cmake/TubeCADSdk.cmake`; modify root `CMakeLists.txt` và scoped .gitignore exception cho source helpers, không src/libs/tests.

- [x] Helper đọc JSON bằng `string(JSON ...)`, fail missing/invalid/state/config/arch/CRT/path/cache conflict; set Qt6_DIR/VTK_DIR/OpenCASCADE_DIR/Eigen3_DIR từ manifest. `file(REAL_PATH)` và prefix check bảo đảm package inputs thuộc sdkRoot.
- [x] Root thay package block bằng:

```cmake
include(cmake/TubeCADSdk.cmake)
tubecad_load_sdk_manifest()
find_package(Qt6 6.8.3 EXACT CONFIG REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets)
find_package(VTK 9.3.1 EXACT CONFIG REQUIRED COMPONENTS
  CommonCore CommonDataModel CommonExecutionModel FiltersCore FiltersSources
  FiltersGeometry InteractionStyle InteractionWidgets RenderingCore RenderingOpenGL2
  RenderingUI RenderingLOD RenderingAnnotation GUISupportQt IOGeometry)
find_package(OpenCASCADE CONFIG REQUIRED COMPONENTS FoundationClasses ModelingData
  ModelingAlgorithms Visualization ApplicationFramework DataExchange)
find_package(Eigen3 3.4.0 EXACT CONFIG REQUIRED)
tubecad_relocate_occt()
```

- [x] Remove standalone GLEW and machine-specific include/link/copy/debugger blocks. Giữ target/source lists và CAD flags. Root app/worker link imported OCCT targets; Eigen imported include dirs dùng cho legacy variable nếu cần. Set debugger env từ deployment output/plugins, không conda/global PATH.
- [x] Thêm CMAKE_MSVC_RUNTIME_LIBRARY policy trước executable/library targets, /MD Release giữ nguyên. SDK7.9 version check exact; không silently import another package.

## Task3 — Runtime closure và provenance

Covers AC-P2-05/06/07. Create `cmake/TubeCADRuntime.cmake`, `cmake/DeployTubeCADRuntime.cmake`.

- [x] Collect all non-imported EXECUTABLE targets recursively từ root/libs/tests, tạo generated config chứa TARGET_FILE paths, private DLL dirs/plugin sources và absolute dumpbin bên compiler.
- [x] Tại cuối root CMake:

```cmake
include(cmake/TubeCADRuntime.cmake)
tubecad_add_runtime_deployment()
```

- [x] ALL target `tubecad_runtime` depends executables, chạy CMake script bằng generated per-config file. Require Release; không parallel post-build writes vào shared bin.
- [x] Deployment dùng `file(GET_RUNTIME_DEPENDENCIES EXECUTABLES ... MODULES ... RESOLVED_DEPENDENCIES_VAR ... UNRESOLVED_DEPENDENCIES_VAR ... CONFLICTING_DEPENDENCIES_PREFIX ... DIRECTORIES ... PRE_EXCLUDE_REGEXES "api-ms-" "ext-ms-")`. Check every resolved DLL: Windows system allowed; private SDK allowed; deployed copy phải match same-name SDK SHA. Unresolved/conflicts/foreign fail trước copying. Copy bằng file(COPY_FILE ONLY_IF_DIFFERENT), plugins vào platforms/styles, JSON records source/destination/hash. CMake min version phù hợp APIs được sử dụng, không giả hỗ trợ version cũ.

## Task4 — Configure/negative checks, review, freeze

Covers AC-P2-01…04/08.

- [x] Tạo ASCII build-session/step helpers trong tools/mini-cad-build và debug_output run; native helper giữ LASTEXITCODE/stdout/stderr/command timestamps.
- [x] Negative script-only input tests với manifest missing và copied JSON state NOT_READY; expected nonzero và exact contract reason, không sửa P1 manifest.
- [x] Diagnostic positive configure tại out/mini-cad-p2/20261109_p2_01/integration. Args chung:

```powershell
$args = @('-S',$repo,'-B',$build,'-G','Visual Studio 17 2022','-A','x64',
 '-DTUBECAD_BUILD_NEW_LIBS=ON','-DTUBECAD_BUILD_TESTS=ON',
 '-DTUBECAD_USE_NEW_MODEL=ON','-DTUBECAD_USE_SOLVESPACE=ON',
 '-DTUBECAD_USE_NEW_GEOMETRY=OFF','-DTUBECAD_USE_NEW_VIEWER=OFF',
 "-DTUBECAD_SDK_MANIFEST=$repo/out/mini-cad-sdk/20261108_p1_01/sdk-manifest.json")
```

- [x] Review cache/root/x64/options/package paths/generated slvs target; generated projects không old brand/OpenCASCADE/C:/work/Qt5/VTK9.4/TKIVtk links. Snapshot after: chỉ root CMake + new helpers thay đổi; application/library/tests hashes giữ nguyên. Freeze patch trước baseline; không chấm P2 VERIFIED chỉ từ configure.

## Task5 — Fresh baseline build/deployment/runtime

Covers AC-P2-05/06/07 và AC-G000-01…05. Baseline run `20261109_baseline_02`: debug_output/mini-cad-g0-00 và out/mini-cad-g0-00. Không reuse integration build/cache.

- [x] Source snapshot mới bao gồm root và cmake helpers, git HEAD/status/diff/tool versions; fresh configure bằng args Task4/build mới, save cache/provenance/options. Đọc [baseline plan](2026-11-08-g0-00-baseline.md) khi chuyển task.
- [x] Default Release build: process-local CL=/MP2, project parallel2, /nr:false (tối đa4 compiler workers); restore env và poll ≤60s. `cmake --build $build --config Release --parallel 2 -- /nr:false`. Nếu memory/disk pressure giảm scheduling có log; không đổi flags/expected.
- [x] Review build/native exit, executable hash/time/source boundary và deployment JSON; kiểm deployed source/destination SHA, plugins và no unresolved/foreign paths. Worker `--help` chạy cwd build output với PATH chỉ deployed bin/Windows; solver test runtime positive/backend trong baseline. Không input user/GUI.
- [x] P2 VERIFIED khi AC01…08 đủ, kể cả baseline sau đó phát hiện domain test failures. Runtime/compile fail thì P2 chưa VERIFIED.

## Task6 — Baseline full CTest và checkpoint mọi nhánh

Covers AC-G000-06…08, AC-P2-08.

- [x] `ctest --test-dir $build -C Release --show-only=json-v1`, names đối chiếu source registrations, every executable dưới fresh build, không mất test hoặc zero inventory.
- [x] Full CTest process-local sanitized deployed runtime/offscreen plugin env; giữ logs/JUnit và LastTest.log. `ctest --test-dir $build -C Release --no-tests=error --timeout 600 --output-on-failure --output-log ... --output-junit ...`; solver verbose riêng `-R ^SketchSolverTest$ -V` timeout120. Đọc Backend:SolveSpace và nội bộ FAILED/SKIPPED, không lấy exit0 làm đủ.
- [x] Limitations matrix: Release cassert; MainWindow model/QApplication test chưa actual MainWindow; worker JSON test chưa conversion; optional real STEP skips; GUI/render NOT_RUN. Không copy fixture để che skip, không fix geometry trong baseline.
- [x] Source-after/delta0 từ boundary sau P2; summarize pass/fail/not-run/native exits/logs. Baseline chỉ VERIFIED/PASS_WITH_LIMITATIONS khi AC đủ. Update status/work log/P2 plan và dependency note bằng actual evidence; checkpoint kể cả failed configure/build/test. Không mark toàn G0/W1/W2 pass.

## Review mapping và next

P2AC01=Tasks1/4/6;02=2/4;03=2/4;04=2/4;05=3/5;06=3/5;07=5/6;08=1/4/6. Baseline AC01–03=Task5;04=Task5;05=Task5;06–07=Task6;08=Task6.

Nếu baseline đủ, next SC-G0-01 assertion/fixture spec/plan; không tự geometry fixes. Current user đã duyệt sequence, giữ worktree/dirty files và không thêm commit hoặc delegation workflow từ skill defaults.

Execution correction: run20261109_baseline_01 giu lam P2 build/deploy diagnostic vi initial Git inventory bo sot ignored cmake helpers; source inventory da explicit include helpers va .gitignore, fresh baseline02 dung boundary day du. Khong thay acceptance hoac test scope.

Outcome2026-11-09: P2 VERIFIED. Fresh baseline02 configure/build/runtime PASS, full CTest31/33 pass / exit8; baseline TEST_FAILURES, Q02/G0 chua VERIFIED. C++/expected giu nguyen, source391/delta0; failure triage va next action o UPGRADE_STATUS. Checkboxes xac nhan steps da thuc thi, khong nang failed baseline thanh PASS.
