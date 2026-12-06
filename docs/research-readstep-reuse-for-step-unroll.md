# Tham khảo readstep cho STEP bent tube → straight OD + dữ liệu uốn

Ngày: 2026-09-25
Trạng thái: khảo sát source và dữ liệu mẫu; chưa build/chạy readstep, chưa phê duyệt implementation.

## 1. Yêu cầu đã xác nhận

- TubeCAD import STEP trực tiếp, không cần SolidWorks, feature history hoặc metadata kèm theo.
- Laser chỉ cần mặt ngoài ống thẳng đã trim đúng notch hai đầu và các cut trên thân; không cần solid có chiều dày.
- Dữ liệu uốn lấy từ centerline liên tục của parent tube. Notch/cut không tự tạo thêm bend.
- Hai luồng dùng chung đầu A/B, gốc chiều dài, angular datum và chuỗi frame; không tự nhận diện độc lập hai lần.
- Import hiển thị hình gốc; Convert hiển thị hình thẳng ngay trong viewer TubeCAD. Export là bước riêng.
- Phần hình học danh nghĩa và phần bù gia công là hai cấp khác nhau. Không suy ra springback/elongation thực từ STEP đơn lẻ.

## 2. Vai trò của readstep và nguồn được đọc

Người dùng xác nhận: **readstep được xây dựng để xuất YBC, không nhằm xử lý notch.** Vì vậy, không coi việc chưa unroll biên notch là thiếu sót của project tham khảo. Các mục về face/edge provenance dưới đây là yêu cầu mới của adapter tích hợp vào TubeCAD, không phải yêu cầu gốc của readstep. Mục tiêu khảo sát là tái sử dụng năng lực nhận diện centerline và dữ liệu uốn, thay vì viết lại từ đầu.

Project tham khảo do người dùng cung cấp:

- Console: C:/Users/brand/source/repos/readstep/readstep/readstep.cpp.
- Bản GUI cùng thư mục cha: C:/Users/brand/source/repos/readstep/TubeCenterlineGUI/.
- Trong GUI: src/core/readstep_core.h, src/core/readstep_core.cpp, src/TubeProcessor.h/.cpp, src/MainWindow.cpp, src/core/TubeBuilder.h và CMakeLists.txt.
- Tài liệu đối chiếu: C:/Users/brand/source/repos/readstep/Documentation/READSTEP_CORE_YBC_LOGIC.md.
- Dữ liệu mẫu: các STEP trực tiếp trong thư mục Documentation; CalYBC.json tại gốc TubeCenterlineGUI.

Quy ước dẫn chứng bên dưới: `console:N` là dòng N của readstep.cpp; `gui-core:N` là dòng N của src/core/readstep_core.cpp; `gui-header:N` là dòng N của src/core/readstep_core.h; `processor:N` là dòng N của src/TubeProcessor.cpp.

Workflow rà soát độc lập không chạy được vì lỗi dịch vụ 429/503. Các kết luận dưới đây do đọc trực tiếp source, đối chiếu tài liệu và chạy script chỉ đọc; không phải kết quả review nhiều agent thành công.

## 3. Hai bản không đồng nhất

### Console

Luồng active:

STEPControl_Reader → analyzeAssemblyStructure → chọn các tube shape → processSingleTube → analyzeTubeGeometry → buildSegments_Enhanced → segmentsPipeline → YBC + sampled centerline → ghi JSON.

Dẫn chứng: console:4518–4628, 4271–4506.

Các phần đáng tham khảo:
- Phân loại cylinder/torus, chọn nhóm bán kính theo diện tích và lọc một số fitting/flange.
- Nhận biết cope/miter để tìm endpoint centerline khi vòng tròn đầu ống không còn nguyên.
- generateVirtualCircle / generateVirtualCirclesBoth: dùng trục cylinder và miền V để dựng endpoint ảo (console:1439–1569).
- buildSegments_Enhanced có nhánh cope BOTH và miter ellipse riêng (console:3835–3893).
- Có đường gọi phân tích fused solid/assembly; chưa được xác nhận đúng cho mọi đầu vào.

Giới hạn ở đường gọi hiện tại:
- segmentsPipeline bắt đầu bằng segs[0], lấy first match giữa bất kỳ circle nào của hai segment; không chuẩn hóa liên tục endpoint vào/ra như bản GUI (console:4076–4141).
- Không tìm được segment tiếp theo thì trả chain đang có; processSingleTube chỉ kiểm tra chain không rỗng, chưa yêu cầu dùng hết segment.
- Output tự ghi vào thư mục AppData/G60BMT (console:4668–4680). Không chạy CLI trực tiếp để thử trong phiên khảo sát vì có thể ghi đè dữ liệu người dùng.

### TubeCenterlineGUI

Luồng active:

TubeProcessor::loadSTEP → hiển thị shape → TubeProcessor::process → TubeCore::processSingleTube → phân tích/segment/pipeline hoặc nhánh BSpline → hiển thị centerline/YBC.

Dẫn chứng: processor:45–208; src/MainWindow.cpp:395–450; gui-core:2977–3059.

Các phần đáng tham khảo:
- Core C++ đã tách khỏi Qt GUI qua namespace TubeCore.
- Segment giữ TopoDS_Face, các center vòng tròn endpoint và hình học torus (gui-header:47–60).
- buildPipeline tìm endpoint tự do, đảo endpoint khi cần, chọn best-distance match ở bước tiếp nối (gui-core:1483–1639).
- Nhận thêm một số circular SurfaceOfRevolution/SurfaceOfExtrusion (gui-core:2318–2613); không coi mọi revolution/extrusion là ống hợp lệ chỉ vì loại surface.
- Có API dựng lại ống từ YBC/centerline trong TubeReconstruction::TubeBuilder; đây mới là ứng viên tham khảo cho validation, chưa chứng minh độc lập với extractor.

Không coi GUI là superset đã tương đương console:
- Cope BOTH/miter không đi qua cùng logic như console.
- FUSED_SOLID ở TubeProcessor hiện đưa nguyên shape vào xử lý như single tube (processor:115–120).
- GUI ưu tiên processBSplineTube trước discrete pipeline. Hàm này trả về face BSpline phù hợp đầu tiên; chưa chứng minh face đó phủ toàn bộ tube (gui-core:2987–3009, 3380–3457).

## 4. YBC đã có quy ước cụ thể

Trong readstep:
- Y: chiều dài đoạn thẳng trước bend.
- B: góc uốn, độ.
- C: góc đổi mặt phẳng uốn, độ.
- Larc: chiều dài cung.
- Radius: CLR.
- Có hàng cuối chỉ chứa đoạn thẳng cuối.

Sau khi tính, code dịch C lên một hàng: C[i] = C[i+1], hàng cuối C = 0. Tài liệu giải thích C của hàng i mô tả chuyển từ bend i sang bend i+1.

Dẫn chứng: console:4452–4495; gui-core:3225–3274; gui-header:62–70; Documentation/READSTEP_CORE_YBC_LOGIC.md:1500–1526.

Không dùng tên Y/B/C như quy ước phổ quát cho mọi máy. Nội bộ nên dùng tên ngữ nghĩa: straightLengthBefore, bendAngle, planeRotationToNext, bendRadius; adapter export mới chuyển thành hợp đồng YBC readstep hoặc máy đích.

Giữ double đầy đủ trong mô hình nội bộ. Code tham khảo đang làm tròn 0,01 ngay khi tạo YBCRow rồi cộng Lsum (console:4461–4469); không dùng các số đã làm tròn này để định vị biên laser.

## 5. Các giới hạn phải kiểm chứng, không copy nguyên

### 5.1 Tolerance nối segment quá rộng để làm bằng chứng đúng

matchCircle dùng centerTol = max(2 mm, 1,5 × bán kính trung bình), không dùng tham số tol theo nghĩa dung sai nhỏ (console:4057–4072; gui-core:1335–1351).

Với bán kính 19,05 mm, centerTol là 28,575 mm. Đây có thể là heuristic tìm ứng viên, không phải tiêu chí chấp nhận centerline cuối cùng. Cần kiểm tra riêng vị trí, tiếp tuyến, adjacency và độ phủ toàn bộ segment; ambiguity phải được báo.

### 5.2 Endpoint cung chưa đủ xác định sweep có hướng

GUI discretizeArc3D dùng acos của hai vector bán kính, nên chỉ cho góc 0..180 độ; nhánh cross = 0 dừng sau một điểm (gui-core:1257–1316).

Đối chiếu số học riêng với endpoint đối nhau cho alpha = 180 nhưng betaSigned = 0. Chưa chạy C++ fixture để xác nhận biểu hiện end-to-end. Khi chuyển sang TubeCAD phải giữ arc normal, sweep có hướng và thông tin trung gian/phạm vi trim; không dựng lại cung chỉ từ hai endpoint.

### 5.3 Chính sách ±180° không phải datum ngàm

Code đổi luân phiên +180/-180 bằng bộ đếm khi C gần 180 độ (console:4433–4442; gui-core:3206–3215). Hai góc tương đương về orientation cuối nhưng đường chuyển động máy có thể khác; đây phải là chính sách export/máy, không dùng để suy luận orientation vật liệu của notch.

### 5.4 OD recognition vẫn có heuristic

GUI lượng tử hóa nhóm bán kính theo bước 0,5 mm, chọn nhóm diện tích lớn nhất; isFaceMainTube cho sai khác tương đối 5% và chấp nhận BSpline mặc định (gui-core:814–902). Phải xác nhận OD/ID và face của cutter bằng geometry + topology trước khi lấy biên laser. Không dùng bán kính đã lượng tử hóa để dựng mặt ngoài cuối cùng.

### 5.5 Virtual circle chỉ là endpoint tham chiếu

Vòng tròn ảo trên trục giúp dựng lại đoạn ống dù đầu đã cope. Nó không phải biên notch thực, không phục hồi chắc chắn chiều dài phôi trước khi trim và không được thay thế biên STEP.

### 5.6 Kết quả public làm mất dữ liệu cần cho unroll

TubeProcessingResult giữ YBC, sampled centerline, chiều dài, diameter và thống kê; không trả ordered Segment pipeline, face-to-segment map hay cut boundary graph (gui-header:408–425; gui-core:3302–3308).

Chỉ nhập CalYBC.json hoặc xyz.json vào TubeCAD sẽ không đủ để bảo toàn clocking của notch. Phải tích hợp trước bước rút gọn thành các output này.

## 6. Dữ liệu mẫu đã tìm thấy

Script chỉ đọc phân tích entity STEP, không import bằng OCCT và không xác nhận chất lượng B-Rep. Số toroidal surface không phải số bend: có thể bao gồm OD/ID, chia mặt và fitting.

| File trong Documentation | MANIFOLD_SOLID_BREP | TOROIDAL_SURFACE | Hướng trục torus khác nhau trong entity gốc | Vai trò kiểm tra dự kiến |
|---|---:|---:|---:|---|
| test_3d.STEP | 1 | 6 | 3 | Ứng viên nhiều bend khác mặt phẳng |
| edges case.STEP | 1 | 6 | 3 | Ứng viên cut/end-condition phức tạp |
| t3.STEP | 1 | 8 | 3 | Có thêm 2 BSpline surface; kiểm tra mixed faces |
| t4.STEP | 1 | 8 | 3 | Nhiều bán kính; entity major radii 80/100/500/1000 mm |
| t6.STEP | 1 | 8 | 3 | Đối chiếu nhận diện nhiều bend |
| test2.STEP | 1 | 8 | 3 | Đối chiếu thêm bộ mẫu |
| test_lo_and_fitting.STEP | 1 | 1 | 1 | Ứng viên kiểm tra lỗ/fitting |
| assy.STEP | 2 | 9 | 4 | Ngoài single-tube MVP; kiểm tra từ chối/chọn body |
| sf.STEP | 0 | 4 | 3 | Kiểm tra hỗ trợ hoặc từ chối surface-only input |

Hướng trục trên là số liệu entity source; còn cần apply placements và xác định torus nào là bend của tube. Chưa xác nhận chính xác file nào có đủ hai cope đầu + cut giữa nhiều bend. Không cần người dùng tạo lại mẫu trước khi kiểm tra bộ này trong viewer/headless harness an toàn.

TubeCenterlineGUI/CalYBC.json có ví dụ nhiều bend và C khác 0, nhưng chưa chứng minh tương ứng với STEP nào hay đã chạy đúng trên máy.

## 7. Kiến trúc đề xuất cho spec TubeCAD

Ưu tiên tích hợp chọn lọc thuật toán trong tiến trình, không gọi readstep.exe và không phụ thuộc thư mục AppData.

STEP importer
→ TubeGeometryRecognizer tham khảo các primitive/endpoint/cope helpers của readstep
→ TubeReferenceModel chung, có kiểm chứng chain và datum
→ hai nhánh:
  A. BendDataCalculator → YBC export adapter;
  B. OD boundary graph → material mapping → straight analytic surface → viewer/export.

TubeReferenceModel cần giữ tối thiểu:
- Shape gốc bất biến và hệ tọa độ nguồn/units.
- Các segment analytic có thứ tự, endpoint, tangent, arc center/normal/signed sweep, bán kính thật, phạm vi s.
- Danh sách source face cho từng segment, placement, chuyển đổi UV/local frame sang frame chung.
- Đầu datum, mặt phẳng gốc chiều dài, angular zero và quy tắc chiều dương.
- Các bend plane/orientation liên kết rõ với segment.
- Biên OD thực, edge provenance trong phiên chuyển đổi và liên kết với source face; không phụ thuộc tên feature SolidWorks.
- Diagnostics về segment/face/edge chưa nhận diện, endpoint ảo, ambiguity, thiếu biên và cấp độ kết quả.

Điểm tái sử dụng TubeCAD:
- StepBRepImporter.
- DevelopedCenterline/TubeMaterialMapper sau khi có datum và chain được kiểm chứng.
- OuterSurfaceCutTopology và OuterSurfaceCamSafeCylinderBuilder cho cope/hole/slot.
- VTK preview actors, nhưng thêm result shape trong bộ nhớ, datum overlays và cơ chế lựa chọn/highlight.

Không dựng phôi laser từ ống trơn reconstruct bởi YBC rồi hy vọng notch còn tồn tại. Biên laser phải luôn truy về hình học gốc và chung TubeReferenceModel với nhánh uốn.

## 8. Ba lựa chọn tích hợp

1. **Khuyến nghị: port chọn lọc core vào TubeCAD, thêm adapter và test.** Giữ ích lợi thuật toán đã có, đồng thời giữ face provenance và không phụ thuộc executable ngoài.
2. **Bọc readstep.exe.** Nhanh để so sánh offline nhưng output thiếu association/frame, có side effect AppData và mất độ chính xác do làm tròn. Không phù hợp làm production core của tính năng này.
3. **Viết lại toàn bộ recognition.** Kiểm soát tốt hơn nhưng bỏ phí helpers và fixture hiện có; chỉ viết lại các bước đã xác định cần thay đổi, không mặc định làm lại tất cả.

## 9. Cổng verification trước implementation claim

- Dựng một test harness không ghi vào project tham khảo hay AppData; mọi output thử nghiệm vào debug_output riêng và không ghi đè artifact cũ.
- Unit tests analytic known cases: 1 bend, nhiều bend không đồng phẳng, S-bend, 180 độ, cung lớn nếu được hỗ trợ, các đoạn gần nhau, hai đầu cope, lỗ trên đoạn thẳng và biên qua junction.
- Test chain coverage, tangent continuity, endpoint reversal và invariance khi rigid-transform toàn bộ part.
- So sánh biên OD hai chiều và kiểm tra không bỏ notch; round-trip chỉ là một bằng chứng, không thay thế expected values độc lập.
- Verify C trước/sau adapter bằng một bảng known-good; không coi tên cột hay việc import JSON thành công là xác nhận máy chạy đúng.
- Không nhận diện chắc chắn → report unsupported/ambiguous; không âm thầm trả chain con là kết quả hoàn chỉnh.

## 10. Mức sẵn sàng và thông tin còn thiếu

Đủ nền tảng để viết formal spec sau khi thống nhất hướng tích hợp chọn lọc. Không còn lý do yêu cầu người dùng cung cấp SolidWorks metadata hoặc tự tính góc notch.

Cần xác nhận muộn hơn, trước nghiệm thu máy: bản console hay GUI/bảng YBC nào đã được người dùng đối chiếu đúng thực tế, convention C trước/sau bend của máy nhận và offset gá.

Cần hoàn thành bằng kỹ thuật, không đẩy cho người dùng: xác định fixture có cả cope hai đầu/cut giữa bend, hoàn thiện DTO chung, xử lý topology và clocking, chọn tolerance kiểm thử phù hợp, kiểm tra portable build và runtime. Các mục này không chặn việc bắt đầu viết spec có phạm vi rõ.

Bản docs/spec-bent-to-straight-improvements.md trước đó vẫn là nháp có khẳng định quá mức; không được dùng làm hợp đồng implementation nguyên trạng. Tài liệu này không phê duyệt các khẳng định cũ như UV sai số bằng 0, multi-panel luôn thành công hay STEP-only hiện đã xử lý đầy đủ ống cong.
