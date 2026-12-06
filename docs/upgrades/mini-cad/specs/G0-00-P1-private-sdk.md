# SC-G0-00-P1 — Private Windows SDK và consumer probe

Revision: 0.1. Date: 2026-11-08. Document state: APPROVED for P1 execution (DEC-SC-011).
Planning authorization: CONFIRMED_USER, DEC-SC-009.
Execution authorization: CONFIRMED_USER cho P1 download/copy/install/build/probe trong workspace (DEC-SC-011). DEC-SC-008 baseline vẫn hiệu lực trong scope cũ; P2 chưa được mở.

Entry point: [status](../UPGRADE_STATUS.md). Rationale: [research](../research-private-sdk-2026-11-08.md).
Execution recipe: [plan 0.3](../plans/2026-11-08-g0-00-p1-private-sdk.md), operational corrections trong existing approved P1 scope.

## 1. Outcome và coverage

Một consumer nhỏ ngoài TubeCAD configure/build/run được bằng **Windows x64 Release /MD**, với Qt6, VTK có GUISupportQt, OCCT và Eigen nằm trong `out/mini-cad-sdk/` của repo. SDK có provenance, versions, SHA-256 và commands/evidence đủ resume. Không cần peer SDK hoặc conda ở runtime.

Coverage hỗ trợ REQ-SC-06 / Q02 / AC-G000-02–03 của baseline; chưa đóng các ID đó. Không thêm/chuyển owner của 100 checklist IDs. SC-G0-00 vẫn IN_PROGRESS/ENVIRONMENT_INCOMPLETE cho tới P2 và baseline rerun.

## 2. Scope và ranh giới

P1 gồm: read-only inventory, copy SDK assets vào prefix riêng, lock/build/install VTK9.3.1 Qt6, install Eigen3.4.0, consumer-local OCCT relocation, compile/link/runtime probe và evidence. Recipe và probe source được quản lý trong repo sau khi execution được phép.

P1 không sửa root/app/library/test CMake hiện tại, geometry/model/units/history/UI hoặc expected của existing tests. Không global install/PATH/registry, không chỉnh peer SDK, không dùng cache `build/` cũ, không commit/push/delete. P2 sẽ là slice riêng cho TubeCAD CMake portability và deployment; P1 không tự chuyển thành P2.

## 3. Package contract

| Input | Contract |
|---|---|
| Toolchain | VS2022 Community, generator Visual Studio 17 2022, `-A x64`, CMake 3.31.6-msvc6, Release /MD; native exit từ LASTEXITCODE |
| Qt | Exact 6.8.3 từ peer QtBase tree; tools, Core/Gui/Widgets/OpenGL/OpenGLWidgets và qoffscreen/qwindows plugins có trong private copy |
| VTK | Official tag v9.3.1 resolve thành immutable commit lock trước configure; exact 9.3.1, shared, Qt major 6, 15 components ở research + transitive closure |
| OCCT | 7.9.0 vc144; giữ vendor DLL/libs và third-party pair; imported target paths relocate trong consumer |
| Eigen | Exact 3.4.0, install từ source bundled đã snapshot; package `share/eigen3/cmake/Eigen3Config.cmake` |
| GLEW | Internal VTK2.2.0; không tự kéo standalone GLEW/conda |

Root dự kiến:

```text
out/mini-cad-sdk/<run-id>/
  qt/                     # copy of peer qt
  occt-vc144-64/           # copy of peer OCCT
  3rdparty-vc14-64/        # peer bundle except qt5.11.2-vc14-64 and vtk-9.4.1-x64
  src/vtk/                # official v9.3.1, commit pinned in lock
  vtk/                    # private install
  eigen/                  # private install
  build/{vtk,eigen,probe}/ # fresh per run, or same locked run on resume
  sdk-lock.json           # provenance, toolchain, versions, VTK commit
  sdk-manifest.json       # READY only after all acceptance
debug_output/mini-cad-sdk/<run-id>/
  commands.jsonl, *.log, tree-*.json, probe-positive.json, probe-negative.json
```

Run-id subdir tránh clobber existing prefix. Đường dẫn này là build/runtime isolation, chưa cam kết SDK relocate nguyên cây qua máy khác. P2 đọc exact paths của manifest, không hard-code tên run mới nhất.

## 4. Acceptance

| ID | Observable acceptance | Evidence bắt buộc |
|---|---|---|
| AC-P1-01 | Inventory ghi branch/HEAD/dirty source boundary, tool versions, x64, disk free bytes; giữ source hiện tại và peer files | source-before/after; tool/disk report; peer copy hash comparison |
| AC-P1-02 | Copy đúng Qt/OCCT/selected bundle trees, đầy đủ tools/plugins/licenses; versions đúng; không runtime Qt5/VTK9.4 | file lists + per-file SHA-256 trước/sau, exact package checks |
| AC-P1-03 | Official VTK remote/tag → lock commit, checkout HEAD khớp; Eigen source hashes có; reuse run không drift | sdk-lock.json, Git commands, tree snapshots |
| AC-P1-04 | VTK/Eigen fresh configure/install Release thành công; 15 VTK imported components có, Qt6 linkage, internal GLEW | logs/cache/install manifests, probe configure |
| AC-P1-05 | Probe compile/link các dependency thật; box 1×2×3 theo unit test quy ước, volume `abs(v−6) <= 1e-9`; Eigen dot=32 trong tolerance 1e-12 | build exit 0; probe JSON giá trị thực |
| AC-P1-06 | Offscreen QApplication + hidden QVTK widget tạo được, runtime Qt6.8.3/VTK9.3.1; loaded dependency/plugin DLL paths thuộc private run root; Windows system DLLs được phép | module path JSON; sanitized process-local PATH/plugin env; exit 0 |
| AC-P1-07 | Negative expected VTK version 0.0.0 trả chính xác exit 3 và reason VERSION_MISMATCH trong Release; không dựa assert có thể bị bỏ | negative log/JSON, exit code |
| AC-P1-08 | Manifest READY chỉ khi AC01–07 đủ, có hashes/output paths/commands; status/log phân biệt SDK pass, app NOT_RUN | manifest + docs checkpoint + source delta |

Probe phải kiểm sự hiện diện của Qt6Core/Gui/Widgets/OpenGL/OpenGLWidgets, vtkCommonCore/vtkGUISupportQt/vtkRenderingOpenGL2 9.3, TKernel/TKMath/TKPrim, vendor TBB/jemalloc và offscreen plugin đã load. Liệt kê toàn bộ loaded modules; module ngoài run root và Windows directory làm fail, trừ chính sách exception cụ thể được ghi/review trước khi thay. Không thêm exception để che DLL lẫn phiên bản.

## 5. Failure / resume

- State khi thiếu precondition: ENVIRONMENT_INCOMPLETE; native configure/build/probe nonzero: FAILED với stage/exit/log, không READY.
- Network bị sandbox chặn: xin escalation theo tool policy cho đúng command khi execution đã được phép; không đổi download route để né approval.
- Ngưỡng workspace trống khởi đầu: **12 GiB** là budget planning bảo thủ, không phải yêu cầu chính thức VTK. Không có số bytes usable thì dừng preflight để giải quyết evidence; build hết disk giữ logs và không cleanup tự động.
- Copy source thay đổi trong quá trình chạy: fail hash comparison, dùng run mới; không ghi đè output bị nghi. Binary tree cũ giữ nguyên.
- Resume cùng run chỉ sau kiểm lock/toolchain/options/source/copied files; chỉ chạy lại configure/build/install vào output thuộc run đó. Input khác → run-id mới, không xóa hoặc force checkout run cũ.
- Không thành công bằng cách bỏ GUISupportQt, dùng solver stub, thay TBB DLL, giảm test hoặc nới tolerance.

## 6. P2 integration contract

P2 phải có spec/plan/authorization riêng trước source edits. Inputs: P1 READY manifest + actual app dependency graph. Files dự kiến root `CMakeLists.txt` và helpers dưới `cmake/`; không geometry fixes.

1. Replace normal hard-coded discovery/include/lib/deployment/debugger paths bằng validated cache/package inputs, giữ app/worker/libs/tests và real SolveSpace flags của baseline.
2. Consumer-local relocation mọi imported OCCT targets có old third-party prefix; không sửa SDK package files. Chỉ link OCCT targets app cần; không kéo TKIVtk/Qt5/VTK9.4 để thay Qt viewer.
3. Scan lại direct GLEW usage. Với private VTK internal GLEW và không direct usage, bỏ standalone FindGLEW requirement; ghi rõ dependency contract, không giả cung cấp GLEW SDK.
4. Deployment cho app **và worker/tests** dùng đúng Qt6, VTK9.3, OCCT7.9 và transitive DLLs/plugins từ manifest; không copy conda bins toàn bộ. Kiểm qwindows/styles và process environment.
5. P2 compile/link/deployment verification chưa đóng CAD outcomes. Sau P2 lấy source snapshot mới và rerun SC-G0-00 plan bằng run-id mới; ghi baseline sau portability patch. Full CTest thuộc baseline; manual GUI/render cần lát kiểm UI riêng theo gate tương ứng, ngoài baseline 0.1 đã duyệt.

## 7. Review disposition

Spec 0.1 được user yêu cầu thực thi tại DEC-SC-011 sau khi đã trình bày tài liệu và next step. Fresh execution evidence theo UPGRADE_STATUS/WORK_LOG; approval P1 không là P2/toàn upgrade. Baseline DEC-SC-008 không bị thu hồi.
