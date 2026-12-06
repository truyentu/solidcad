# Mini CAD: audit và research thiết kế part theo scan 3D

Ngày: 2026-11-08 (Asia/Bangkok).
Loại công việc: audit source + deep research + checklist đề xuất; không implementation feature, không commit.

## Yêu cầu và phạm vi

Người dùng muốn mini CAD lấy cảm hứng từ feature/workflow SolidWorks để mở scan 3D hoặc point cloud, dùng làm tham chiếu và thiết kế thêm các part. Cần đánh giá chi tiết phần đã làm/chưa làm và xác định function cần bổ sung theo thứ tự.

Phạm vi audit gồm ứng dụng thực tế `src/main.cpp` → `src/app/MainWindow.cpp`, các thư viện `libs/TubeCAD.*`, test và cấu hình build. Một class có implementation không có nghĩa feature đã thao tác được trong UI. Nhãn COMPLETED trong tài liệu cũ không thay thế bằng chứng source/runtime.

Phạm vi đã được user xác nhận trong lượt nghiên cứu: **cả bracket/gá đỡ cơ khí và khung ống/roll cage đều là ưu tiên hiện tại; vỏ cong để tương lai**. Dùng W1 bracket trước W2 frame tích hợp để kiểm được cầu nối scan→CAD Part, không có nghĩa frame bị loại khỏi MVP. Chưa có file scan mẫu hoặc yêu cầu dung sai cụ thể từ user.

## Research brief

- Mục tiêu: xác định thao tác thực tế để dựng part mới xung quanh scan; phân biệt với reverse engineering toàn bộ vật thể và sửa trực tiếp mesh.
- Ưu tiên nguồn: SOLIDWORKS Help 2025/2026; tài liệu chính thức VTK, OCCT, PCL/Open3D cho hướng triển khai. Bản tài liệu cũ hơn phải ghi rõ phiên bản.
- Câu hỏi: input point cloud/mesh; units/frame/alignment; cleanup/ROI; datum và primitive fitting; section/curve/sketch; part/feature/body ownership; assembly context; clearance/deviation; persistence/export; độ tin cậy và giới hạn.
- Nền tảng local: C++17, Qt6, VTK, OCCT 7.9, Eigen, SolveSpace. Không tự thêm dependency hay gọi máy thật.
- Công cụ: không thấy NotebookLM/Tavily/Deep Research connector hoặc notebook ID liên quan được cấu hình trong session. Thực hiện nghiên cứu nhiều vòng bằng web search/open, ưu tiên nguồn chính thức. Không gọi đây là kết quả của một dịch vụ Deep Research riêng.
- Một số trang SOLIDWORKS trả về JS shell khi open; phần nội dung được đối chiếu qua bản nội dung do search index trích xuất. Không suy diễn API, licensing hoặc giới hạn phiên bản chưa có bằng chứng.

## Trình tự công việc

- [x] Đọc context, xác định app entry point, kế hoạch cũ và các checkpoint không đồng bộ.
- [x] Audit sơ bộ core/UI CAD, scan loader, sketch coordinate path, persistence, assembly/drawing.
- [x] Hoàn thành source audit có evidence và tiêu chí trạng thái.
- [x] Hoàn thành research workflow và nguồn chính thức gắn tại từng mục.
- [x] Lập checklist function đối chiếu SolidWorks, priority/dependency/acceptance.
- [x] Tự rà soát links, consistency, coverage yêu cầu và chuẩn bị bàn giao.

## Phát hiện đã quan sát từ source

1. App đang dùng MainWindow trong `src/app`, không phải bản MainWindow thư viện trong `libs/TubeCAD.App`.
2. Sketch/Extrude có luồng UI. Cut Extrude/Revolve/Fillet/Chamfer trong MainWindow đang chỉ cập nhật status bar.
3. `screenToSketch`, snap và renderer còn các giả định Z=0; chưa đủ cơ sở coi sketch arbitrary-plane là hoàn thiện.
4. `StlLoader::doLoad` gán `originalData = result.data` sau xử lý/decimation; raw/display chưa được tách đúng trên đường load này.
5. `PartDocument` chưa serialize sketch geometry và chưa restore đầy đủ CAD history; export STEP/STL ở PartDocument còn TODO.
6. Assembly mate satisfaction có hàm trả true placeholder; Drawing projection/export còn TODO.

Các phát hiện này là static audit. Chưa chạy app hoặc fresh build/test trong lượt research; tác động runtime cần repro trước khi sửa.

## Tài liệu bàn giao

| Tài liệu | Nội dung |
|---|---|
| [Audit Mini CAD](audit-mini-cad-features-2026-11-08.md) | 65 nhóm chức năng, trạng thái core/UI, 25 nhóm evidence và phát hiện P0 |
| [Deep research scan → design](research-scan-reference-solidworks-2026-11-08.md) | Workflow SolidWorks, so sánh 3 cách tiếp cận, hai use case bracket/frame, nguồn và giới hạn |
| [Checklist function](checklist-mini-cad-scan-design-2026-11-08.md) | 100 function/nhóm function, hiện trạng, gate/priority, acceptance và dependency |

## Kết luận để quyết định phạm vi

Hướng đề xuất là **scan-referenced parametric CAD**: scan/point cloud làm reference, trích datum/sections cần thiết, rồi dựng part/frame mới bằng sketch và features. Hai workflow ưu tiên không cần chờ automatic scan-to-solid hoặc full general-purpose assembly solver.

Tái sử dụng: STL/viewer, VTK+Eigen query/local tube fitting, Sketch/SolveSpace, OCCT core features, RollCageDock/TubeBuilder/RollCageProject, tube mirror/duplicate/build/trim/export. Cần củng cố đường scan→reference→sketch→part/frame cùng persistence và validation.

Những phát hiện mới làm điều chỉnh đánh giá trước đây: arbitrary-plane sketch chỉ mới có UI chọn plane, còn picking/render/toWire mang giả định XY/Z=0; symmetric Extrude chỉ lấy prism đầu; PartDocument gom cả intermediate results; test MainWindow không thao tác window thật. Vì vậy không dùng nhãn “CAD đã complete” từ plan cũ.

## Roadmap làm lần lượt

| Thứ tự | Gate | Kết quả cụ thể cần nghiệm thu |
|---|---|---|
| 1 | G0 — Nền tảng | Frame sketch nhất quán, raw/display tách đúng, units, body ownership, lưu/mở CAD đầy đủ, export đúng body, test Release thực |
| 2 | G1 — Scan/reference | Cloud import, ROI/alignment, fit plane/circle/cylinder, section/curve/measurement và stable references |
| 3 | G2 — Bracket | W1: scan mặt lắp/lỗ → bracket editable → check clearance → save/reopen → STEP re-import |
| 4 | G3 — Frame + bracket | W2: hardpoint scan → tube/member layout → build/trim → bracket/gusset liên kết → clearance/cut list/save/export |
| 5 | G4 — Năng suất | Fillet/chamfer/pattern/mirror tổng quát, thêm formats, drawings/DXF, holes nâng cao theo nhu cầu |
| 6 | F — Tương lai | Vỏ cong/spline/loft/surfaces/shell, sheet metal đầy đủ, general mates và multi-scan registration nâng cao |

Đường găng: G0 → G1 → G2 → G3. Khi implementation, chốt spec từng gate và chia lát nhỏ có test; không triển khai đồng loạt 100 function. Backlog chưa phải phê duyệt source changes, dependency install hoặc commit.

## Tình trạng kiểm chứng

Audit này kiểm source/UI wiring và đối chiếu nguồn tài liệu, không xác nhận runtime CAD đang pass. Chưa fresh build/test vì toolchain commands chưa tìm thấy trên PATH và build cache còn path máy cũ; không dùng binary tháng 9 làm bằng chứng cho working tree hiện tại. Bước rà soát cuối kiểm tra UTF-8, Markdown links, IDs và phạm vi tài liệu.

Verification tài liệu đã chạy: UTF-8 hợp lệ, code fences cân bằng, local links tồn tại, 65 audit IDs và 100 checklist IDs duy nhất, phạm vi user 1+2/3-tương-lai nhất quán. Có 35 external reference URLs trong bộ tài liệu. Log: [validation JSON](../debug_output/mini_cad_scan_design_review_validation_20261108.json). Đây là kiểm tra tài liệu, không phải kết quả C++ build/test hoặc manual CAD acceptance.

## Điểm tiếp tục

Nếu tiếp tục implementation, bắt đầu **G0**, ưu tiên repro/test cho sketch local/world frame, raw/display, body ownership và native save/load. Giữ nguyên nhánh STEP bent-to-straight đang có và các thay đổi working tree; không restart theo checkpoint M0 Task 2 đã cũ. Dùng source và ledger liên quan để xác minh riêng trạng thái nhánh đó.

Không có NotebookLM ID liên quan. Không spawn agent, không thay source/runtime/dependencies, không commit/push trong task này.
