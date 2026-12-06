# SC-G0-00-P2 — CMake portability và runtime deployment

Revision0.1 — 2026-11-09. State: APPROVED trong sequence user duyệt tại DEC-SC-012.
Entry: [status](../UPGRADE_STATUS.md). Plan: [P2 execution](../plans/2026-11-09-g0-00-p2-cmake-portability.md).

## Outcome và scope

Dùng P1 READY manifest để configure TubeCAD trên máy hiện tại, giữ app/worker/modular libraries/tests và SolveSpace thật. Default Release build deploy đủ dependency DLLs/plugins vào output chung, không cần conda/peer/global PATH. Sau khi freeze portability patch, chạy source-preserving baseline ở build directory mới.

Coverage: REQ-SC-06/Q02; P2 chưa tự đóng Q02/G0/W1/W2. Baseline AC-G000-01…08 giữ nguyên. Không geometry/model/UI fixes, sửa expected/assertion/tolerance, đổi SDK/backend, global setup, commit/push/delete/worktree/delegation. Manual GUI/render không thuộc baseline0.1; câu app/CTest/GUI chưa chạy là trạng thái đầu vào, không tự mở GUI automation.

User duyệt: “duyệt,Bước kế tiếp: **chuẩn bị spec/plan P2 CMake portability/deployment**, rồi chạy lại baseline TubeCAD. App build/CTest/GUI vẫn chưa chạy.” Hiểu là cho phép chuẩn bị/review P2 và các portability/deployment changes cần thiết để thực hiện baseline đã duyệt; không lặp approval cho routine work trong ranh giới này.

## Discovery và lựa chọn

Source snapshot trước P2:383 files khớp P1, branch feature/step-bent-to-straight/HEAD14231f7b6519110cc200eaaea0f9e27003f806ed, dirty files có sẵn được giữ. Root CMake normal-set GLEW_DIR/OpenCASCADE_DIR/EIGEN3_INCLUDE_DIR, OCCT/conda/plugin/debugger paths. App/worker/tests cùng output bin/Release. Không direct GLEW include/API trong src/libs/tests; VTK9.3.1 private dùng internal GLEW. Root standalone FindGLEW được bỏ, không giả cung cấp GLEW SDK.

| Approach | Trade-off | Disposition |
|---|---|---|
| Manifest + imported targets + PE dependency closure | Exact versions/provenance; cần Windows dumpbin và runtime checks | Chọn |
| Manual cache dirs và copy toàn DLL roots | Ít helper; khó phát hiện lẫn SDK và thừa toolkit | Không chọn cho P2 |
| Chuyển package manager/rebuild OCCT | Mở ABI/version/network scope không cần thiết | Defer |

## Design contract

1. `TUBECAD_SDK_MANIFEST` FILEPATH là đầu vào Windows P2. Fail rõ nếu thiếu/JSON invalid/not READY/sai schema, x64/Release/MD, paths thiếu/ngoài sdkRoot, hoặc package cache conflict với manifest. Không hard-code run-id trong CMake. Package mode P2 chỉ hỗ trợ P1 versions Qt6.8.3/VTK9.3.1/OCCT7.9.0/Eigen3.4.0; chưa chứng minh SDK khác/Debug/Linux.
2. `cmake/TubeCADSdk.cmake` đọc manifest, dùng validated package dirs; root giữ15 VTK components. OCCT import FoundationClasses/ModelingData/ModelingAlgorithms/Visualization/ApplicationFramework/DataExchange vì exported DataExchange references cần các target này. Relocate C:/work/occt/3rdparty-vc14-64 trong imported INTERFACE_LINK_DIRECTORIES/LIBRARIES tới private third-party, không patch SDK. TKIVtk có thể là unused imported target; không link/deploy nó hoặc VTK9.4/Qt5. Generated app graph phải xác nhận điều này.
3. Root đổi discovery/include/link/debugger/deployment sang helper inputs; giữ source/target lists, install layout và sáu CAD/solver baseline options. Global MSVC runtime policy tương thích existing /MD Release; không đổi optimization hoặc làm Release assertions có hiệu lực trong P2.
4. `cmake/TubeCADRuntime.cmake` collect executable targets sau libs/tests. ALL target `tubecad_runtime` phụ thuộc mọi executable, gọi deployment script đúng config; build target này nếu build riêng cần runtime. App/worker/tests output chung nên deploy closure một lần sau toàn build, tránh nhiều post-build processes ghi chung DLLs.
5. `cmake/DeployTubeCADRuntime.cmake` dùng installed CMake3.31 file(GET_RUNTIME_DEPENDENCIES), Windows+PE/dumpbin. Inputs là exe list và plugins qwindows/qoffscreen/qmodernwindowsstyle từ manifest. Search chỉ private Qt/VTK/OCCT và selected third-party bin dirs; system DLLs ở Windows được loại khỏi copy. Unresolved/conflicting/foreign dependency hoặc missing plugin fail. DLL đã ở output khi incremental chỉ được chấp nhận nếu SHA256 khớp same-name SDK candidate. Copy dependency closure và plugins, ghi deployment JSON với source/destination/hash. Không copy all conda/OCCT DLLs, không thay vendor debug-named TBB/jemalloc. Debug CRT của vendor ở Windows/System32 là limitation đã có từ P1.
6. Configure diagnostic sau edits không làm baseline pass. Freeze source rồi tạo run-id baseline mới; full build ở đó cung cấp compile/deployment evidence cho cả P2 và baseline, không build full graph hai lần chỉ để đổi nhãn. P2 VERIFIED chỉ khi package graph/build/deployment và negative checks đủ; baseline còn full CTest/backend/limitations requirements riêng.

## Acceptance

| ID | Observable acceptance | Evidence |
|---|---|---|
| AC-P2-01 | Giữ dirty tree; ngoài root CMake/new cmake helpers và scoped .gitignore exception cho helper không đổi application/library/test source | before/after SHA/diff, source boundary |
| AC-P2-02 | READY manifest/config/arch/version/path contract có checks; missing/non-READY manifest fail có reason | configure positive/negative logs |
| AC-P2-03 | Private exact packages/15 VTK modules/internal GLEW; không old machine paths hoặc linked Qt5/VTK9.4/TKIVtk | cache/generated projects/dependency report |
| AC-P2-04 | OCCT third-party imports relocate trong consumer, vendor files không đổi | target properties, SDK hashes |
| AC-P2-05 | Default Release build gồm app/worker/libs/tests và real slvs, native exit0 | baseline fresh build logs/executables |
| AC-P2-06 | Runtime closure/plugins có provenance SHA; không unresolved/conflicts/foreign copies | deployment-Release.json + deployed hash audit |
| AC-P2-07 | Worker --help và solver runtime chạy với process env chỉ deployed bin/Windows; không input user hoặc GUI launch | native exits/help/backend logs, full CTest tiếp ở baseline |
| AC-P2-08 | Spec/plan/decisions/status có fresh evidence, baseline source boundary mới, failures/limits riêng | logs/checkpoint; baseline AC register |

## Failure và verification limits

Native configure/build/deploy nonzero giữ logs, không tiếp dependent stage. Compiler error trong C++ nằm ngoài P2 không sửa phỏng đoán; ghi repro/file/next task và vẫn phân biệt BUILD_FAILED với TEST_FAILURES. Infrastructure issue trong approved CMake/helper scope được debug/fix có evidence. Không giảm tests/backend/feature flags hoặc nới DLL allowance để pass.

Baseline suite hiện đăng ký33 tests; inventory phải khớp current source, không hard-code để bỏ test mới. Release assertions/optional real STEP skips/MainWindowIntegrationTest và worker JSON test vẫn có limitations của baseline spec. P2 worker --help bổ sung process-start evidence, không là conversion-data acceptance.

Research: installed CMake3.31.6 `--help-command file` xác nhận GET_RUNTIME_DEPENDENCIES/DIRECTORIES/system32 search/Windows lowercase matching/dumpbin/tool path. Official references: [file command](https://cmake.org/cmake/help/v3.31/command/file.html), [JSON string command](https://cmake.org/cmake/help/v3.31/command/string.html). Web tool route404 trong lượt này; dùng installed help/source/config và P1 runtime evidence, không claim đã đọc web response. OCCT exported target references đọc trực tiếp từ SDK7.9.0.
