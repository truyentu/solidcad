# Kho bài báo nghiên cứu AI-Native CAD (2021–2026) & Tổng hợp Kiến trúc

Cập nhật: `2026-11-27`  
Thư mục lưu trữ: `docs/AI_native_cade_paper/` (`13` bài báo gốc `.pdf` từ `arXiv`, tổng cộng **`242` trang / `129.21 MB`**, đã kiểm tra chữ ký `%PDF-` và trích xuất nội dung chuyên sâu).

---

## 1. Danh mục 13 bài báo đã tải về máy

| STT | File PDF trong thư mục | Năm & Hội nghị | Tác giả / Tổ chức | Mã `arXiv` | Dung lượng / Số trang |
| :-: | :--- | :--- | :--- | :--- | :--- |
| 01 | [01_2021_CVPR_UV-Net_Learning_from_BReps_2006.10211.pdf](01_2021_CVPR_UV-Net_Learning_from_BReps_2006.10211.pdf) | **CVPR 2021** | Jayaraman et al. (*Autodesk Research*) | `2006.10211` | `23.71 MB` (18 tr.) |
| 02 | [02_2021_CVPR_BRepNet_Topological_Message_Passing_2104.00706.pdf](02_2021_CVPR_BRepNet_Topological_Message_Passing_2104.00706.pdf) | **CVPR 2021** | Lambourne et al. (*Autodesk Research, UCL*) | `2104.00706` | `12.84 MB` (16 tr.) |
| 03 | [03_2021_ICCV_DeepCAD_Generative_Network_for_CAD_2105.09492.pdf](03_2021_ICCV_DeepCAD_Generative_Network_for_CAD_2105.09492.pdf) | **ICCV 2021** | Wu, Xiao, Zheng (*Columbia Univ.*) | `2105.09492` | `13.53 MB` (15 tr.) |
| 04 | [04_2022_ICML_SkexGen_Autoregressive_CAD_Sequences_2207.04632.pdf](04_2022_ICML_SkexGen_Autoregressive_CAD_Sequences_2207.04632.pdf) | **ICML 2022** | Xu et al. (*SFU & Autodesk Research*) | `2207.04632` | `7.75 MB` (23 tr.) |
| 05 | [05_2024_CVPR_Point2CAD_Reverse_Engineering_PointClouds_2312.04962.pdf](05_2024_CVPR_Point2CAD_Reverse_Engineering_PointClouds_2312.04962.pdf) | **CVPR 2024** | Liu, Obukhov, Wegner, Schindler (*ETH Zürich*) | `2312.04962` | `15.22 MB` (12 tr.) |
| 06 | [06_2024_SIGGRAPH_BrepGen_BRep_Diffusion_Model_2401.15563.pdf](06_2024_SIGGRAPH_BrepGen_BRep_Diffusion_Model_2401.15563.pdf) | **SIGGRAPH / ACM TOG 2024** | Xu, Lambourne, Jayaraman, Willis, Furukawa (*SFU & Autodesk*) | `2401.15563` | `14.03 MB` (14 tr.) |
| 07 | [07_2024_NeurIPS_Text2CAD_Sequential_CAD_from_Text_2409.17106.pdf](07_2024_NeurIPS_Text2CAD_Sequential_CAD_from_Text_2409.17106.pdf) | **NeurIPS 2024** (*Spotlight*) | Khan et al. (*DFKI, RPTU*) | `2409.17106` | `15.33 MB` (21 tr.) |
| 08 | [08_2025_ICLR_CADCodeVerify_VLM_CAD_Code_Verification_2410.05340.pdf](08_2025_ICLR_CADCodeVerify_VLM_CAD_Code_Verification_2410.05340.pdf) | **ICLR 2025** | Alrashedy et al. (*Georgia Tech*) | `2410.05340` | `7.85 MB` (27 tr.) |
| 09 | [09_2025_CAD-MLLM_Multimodal_Conditioned_CAD_2411.04954.pdf](09_2025_CAD-MLLM_Multimodal_Conditioned_CAD_2411.04954.pdf) | **2024 / 2025** | Xu, Wang, Zhao, Liu, Ma, Gao (*ShanghaiTech, DeepSeek, HKU*) | `2411.04954` | `4.78 MB` (19 tr.) |
| 10 | [10_2025_CAD-Coder_OpenSource_VLM_CAD_Code_2505.14646.pdf](10_2025_CAD-Coder_OpenSource_VLM_CAD_Code_2505.14646.pdf) | **2025** | Doris, Alam, Nobari, Ahmed (*MIT*) | `2505.14646` | `4.61 MB` (15 tr.) |
| 11 | [11_2025_Cadrille_Multimodal_CAD_Reconstruction_RL_2505.22914.pdf](11_2025_Cadrille_Multimodal_CAD_Reconstruction_RL_2505.22914.pdf) | **ICLR 2026** | Kolodiazhnyi, Tarasov, Rukhovich et al. (*MSU, ETH Zürich*) | `2505.22914` | `4.65 MB` (20 tr.) |
| 12 | [12_2026_Text2CAD-Bench_Parametric_CAD_Benchmark_2605.18430.pdf](12_2026_Text2CAD-Bench_Parametric_CAD_Benchmark_2605.18430.pdf) | **2026** | Wang, Meng, Xiang, Liu et al. (*Wuhan Univ., CASIA*) | `2605.18430` | `1.95 MB` (22 tr.) |
| 13 | [13_2025_ICML_CADFusion_Visual_Feedback_LLM_CAD_2501.19054.pdf](13_2025_ICML_CADFusion_Visual_Feedback_LLM_CAD_2501.19054.pdf) | **ICML 2025** | Wang, Yuan, Sun, Bian (*Univ. of Toronto, USTC, Microsoft Research*) | `2501.19054` | `2.96 MB` (20 tr.) |

---

## 2. Phân tích nội dung cốt lõi & giới hạn thực tế từ bên trong từng nhóm bài báo

### Nhóm A — Học trực tiếp trên cấu trúc Tô-pô B-Rep (`UV-Net`, `BRepNet`, `BrepGen`)

1. **`UV-Net` (`2006.10211`, tr. 3–4):**
   - **Ý tưởng cốt lõi:** B-Rep không thể đưa thẳng hệ số NURBS/spline vào mạng nơ-ron vì một mặt phẳng cũng có thể biểu diễn bằng B-spline bậc tùy ý (không bất biến tham số hóa). `UV-Net` giải quyết bằng cách rời rạc hóa mỗi mặt thành lưới đều `10×10` trên miền `(u, v)` chứa `[Tọa độ 3D, Pháp tuyến mặt, Mặt nạ cắt tỉa (Trimming Mask 1/0)]`, kết hợp đồ thị kề mặt `G(V, E)` chạy `2D/1D CNN + GNN`.
2. **`BRepNet` (`2104.00706`, tr. 3–4):**
   - **Phát hiện cực kỳ thực dụng cho CAD Kernel:** Có thể nhận diện chính xác vai trò từng mặt (`ExtrudeSide`, `ExtrudeEnd`, `CutSide`, `Fillet`, `Chamfer` trên bộ dữ liệu 35.000 mẫu *Fusion 360 Gallery*) **mà hoàn toàn không cần tọa độ 3D tuyệt đối** (bất biến dịch chuyển/xoay 100%).
   - **Cấu trúc đặc trưng tối giản:** Duyệt theo các **cạnh bán phần có hướng (*directed co-edges*)** qua 5 ma trận kề (`Next`, `Prev`, `Mate`, `Face`, `Edge`) để phân biệt rõ mặt trái/phải của cạnh, chỉ dùng vector siêu gọn:
     - Mặt: loại mặt (`Plane, Cylinder, Cone, Sphere, Torus, Rational NURBS`) + diện tích mặt.
     - Cạnh: loại đường (`Line, Circle, Ellipse, Helix, Intersection curve`) + **tính lồi/lõm (`Concave / Convex / Smooth`)** + cờ vòng kín + chiều dài cạnh.
3. **`BrepGen` (`2401.15563`, SIGGRAPH 2024, tr. 3–4, 10–11):**
   - **Đột phá:** Dùng cây phân cấp *Root → Face → Edge → Vertex* trong đó quan hệ tô-pô được mã hóa ngầm qua **sự nhân bản nút (*node duplication*)** — hai mặt chung 1 cạnh thì cạnh đó xuất hiện 2 lần với mã tiềm ẩn giống nhau; khi khử nhiễu Diffusion xong thì gộp các nút trùng để khâu thành khối B-Rep (hỗ trợ cả mặt cong tự do NURBS).
   - **Giới hạn chí mạng được chính tác giả thừa nhận (tr. 11):**
     - Chỉ hỗ trợ **1 body duy nhất** (chưa làm được multi-body/assembly).
     - Các mặt/cạnh gần nhau dưới ngưỡng chuẩn hóa `0.05` (~lượng tử hóa 7-bit) bị gộp nhầm làm mất chi tiết mỏng.
     - **Không đảm bảo kín nước (*watertight*) 100%** (vẫn hở khe nhỏ hoặc khuyết mặt) và **không có cây lịch sử tham số (*history-free*)**, nên kỹ sư rất khó sửa kích thước sau khi sinh.

---

### Nhóm B — Chuỗi lệnh tham số rời rạc (`DeepCAD`, `SkexGen`, `Text2CAD`)

1. **`DeepCAD` (`2105.09492`, tr. 3–4, 14–15) & `SkexGen` (`2207.04632`, tr. 3–4):**
   - **Đóng góp:** Mở đầu hướng coi quy trình vẽ CAD như ngôn ngữ (`Sketch` là chủ ngữ, `Extrude` là vị ngữ) và công bố bộ dữ liệu `DeepCAD` (`178.238` mẫu Onshape). `SkexGen` tách 3 *codebooks* riêng biệt (Tô-pô Sketch, Hình học Sketch, và Đùn khối/Boolean) giúp khám phá biến thể thiết kế tốt hơn.
   - **Điểm yếu bộc lộ rõ trong thực nghiệm (DeepCAD tr. 14–15):**
     - Chỉ gói gọn trong `Line / Arc / Circle + Extrude` và lượng tử hóa tọa độ thành `256` (hoặc `64×64`) mức rời rạc — **mất hoàn toàn ràng buộc hình học (tiếp tuyến, đồng tâm, đối xứng)** và không có `Fillet, Chamfer, Revolve, Sweep, Loft, Shell`.
     - Sai lệch 1 token nhỏ trong chuỗi lệnh dài gây nổ sai số *Chamfer Distance* hoặc làm gãy tô-pô B-Rep; góc quét cung tròn `Arc α ∈ [0, 2π]` học kém chính xác hơn hẳn đoạn thẳng.
2. **`Text2CAD` (`2409.17106`, NeurIPS 2024, tr. 4, 16–18):**
   - Xây quy trình dùng `LLaVA-NeXT + Mistral` gán `~660K` mô tả 4 cấp độ (`L0` trừu tượng → `L3` chuyên gia từng bước tọa độ) cho `~170K` mẫu DeepCAD.
   - **Bài học quan trọng (được kiểm chứng chéo trong `CADFusion` tr. 17–18):** Các mô hình dịch thẳng sang token đặc thù kiểu `Text2CAD` hoạt động tốt khi user đọc vanh vách từng bước vẽ (`Expert prompt`: `CD = 30.23`), nhưng **suy sụp nặng khi user chỉ mô tả ý định hình dạng tự nhiên** (`CD` vọt lên `235.91`, `Line F1` tụt từ `42.79%` xuống `0.92%`).

---

### Nhóm C — Tái tạo CAD từ Quét 3D / Đám mây điểm & Đa phương thức (`Point2CAD`, `CAD-MLLM`, `cadrille`)

1. **`Point2CAD` (`2312.04962`, CVPR 2024 — ETH Zürich, tr. 3–4, 7–8):**
   - **Triết lý thiết kế cực kỳ quan trọng cho bài toán Scan-to-CAD (tr. 3–4):** Tác giả khẳng định rõ: *Trái ngược với trào lưu nhét tất cả vào một mạng End-to-End thuần học sâu (vốn cực kỳ mong manh khi dữ liệu thực tế lệch phân phối huấn luyện), cách tối ưu nhất là **Hybrid Analytic–Neural***:
     - Chỉ dùng mạng nơ-ron ở khâu khó viết luật tay: **phân vùng đám mây điểm (*segmentation*)** và **nội suy mở rộng biên mặt tự do (*INR margin extrapolation `c = 10%`*)**.
     - Giữ nguyên **toán giải tích chính xác** cho khâu khớp mặt cơ bản (`Plane, Cylinder, Cone, Sphere` — thử khớp tất cả và chọn mô hình đơn giản nhất có sai số nhỏ nhất thay vì tin mù quáng nhãn phân loại của mạng!) và **tính giao tuyến mặt–mặt / cắt tỉa cạnh góc giải tích** để dựng B-Rep kín.
   - Kết quả (Bảng 5, tr. 8): Ở ngưỡng khắt khe `θ = 0.03`, `Point2CAD` đạt `F-score = 0.641` (và `0.836` khi phân vùng chuẩn), bỏ xa mạng End-to-End `ComplexGen` (`0.379`).
2. **`CAD-MLLM` (`2411.04954`, tr. 1, 14):**
   - Hợp nhất `Text + Multi-view Image + Point Cloud -> CAD Sequence` trên bộ dữ liệu `Omni-CAD` (`450K` mẫu).
   - **Đề xuất bộ 4 chỉ số sức khỏe Tô-pô B-Rep vượt ngoài Chamfer Distance (tr. 14):**
     1. `SegE` (*Segment Error* — sai lệch số mặt),
     2. `DangEL` (*Dangling Edge Length* — tổng chiều dài cạnh hở không khâu kín),
     3. `SIR` (*Self-Intersection Ratio* — tỷ lệ mặt tự cắt),
     4. `FluxEE` (*Flux Enclosure Error* — độ kín thể tích theo định lý phân kỳ).
   - **Phát hiện thực nghiệm quý giá (tr. 14):**
     - Dữ liệu **Point Cloud cho độ chính xác hình học cao gấp đôi ảnh chụp** (`Chamfer ×100 = 1.85`, `F-score = 90.88%` so với ảnh `3.77` / `76.70%`).
     - Ảnh render phối cảnh (*perspective*) làm méo tỷ lệ trên chi tiết phức tạp khiến VLM đọc sai kích thước → **khi chụp ảnh viewport cho VLM trong CAD nên ưu tiên phép chiếu trực giao (*Orthographic*) + Isometric chuẩn**.
3. **`cadrille` (`2505.22914`, ICLR 2026, tr. 1–4):**
   - **Chuyển dịch mô hình năm 2025–2026:** Thay vì sinh chuỗi token riêng lẻ, `cadrille` nối thẳng **Đám mây điểm + Ảnh đa góc + Văn bản** vào VLM để xuất **mã Python thực thi trực tiếp (kiểu `CadQuery`)**.
   - **Quy trình huấn luyện 2 giai đoạn thắng tuyệt đối 10 benchmark:**
     1. *Stage 1 (SFT):* Học có giám sát trên dữ liệu CAD sinh thủ tục quy mô lớn.
     2. *Stage 2 (Online RL):* Chạy thực thi đoạn code CAD sinh ra ngay trong lúc train, chấm điểm phần thưởng hình học (*IoU / Chamfer / tính hợp lệ B-Rep*) để tối ưu chính sách bằng Học tăng cường (*Reinforcement Learning*).

---

### Nhóm D — Sinh mã CAD thực thi & Vòng lặp tự kiểm chứng Thị giác (`CADCodeVerify`, `CAD-Coder`, `CADFusion`, `Text2CAD-Bench`)

1. **`CADCodeVerify` (`2410.05340`, ICLR 2025, tr. 4):**
   - Thiết kế **vòng lặp tự sửa 2 tầng không cần người can thiệp**:
     - *Vòng 1 (Compiler Repair):* Chạy mã `CadQuery` qua kernel OpenCASCADE; nếu lỗi cú pháp/hình học thì trả traceback `Ferr` cho mô hình sửa tới khi sinh được khối 3D.
     - *Vòng 2 (Visual QA Refinement):* Chụp 4 góc nhìn (`0°, 90°, 180°, 270°`), tự sinh bộ câu hỏi kiểm tra nhị phân **Yes/No** đối chiếu với yêu cầu gốc (ví dụ: *"Lỗ xuyên tâm có đi hết chiều dày khối không?"*), dùng VLM trả lời trên ảnh render rồi sinh bản vá code (`-7.30%` sai số đám mây điểm, `+5.5%` tỷ lệ biên dịch thành công).
2. **`CADFusion` (`2501.19054`, ICML 2025 — Microsoft Research, tr. 3–4, 17–18):**
   - Chỉ ra tính chất **nhiều-một (*many-to-one*)** của CAD: nhiều cách viết lệnh khác nhau cho ra cùng một khối 3D đúng, nhưng chỉ lệch 1 tham số nhỏ lại tạo ra khối biến dạng vô nghĩa.
   - Giải quyết bằng cách **luân phiên lặp lại 2 pha**: *Sequential Learning (SFT)* giữ cấu trúc cú pháp + *Visual Feedback (DPO)* thưởng cho chuỗi lệnh render ra hình đúng và phạt chuỗi render ra hình lỗi (hạ tỷ lệ lỗi và kéo `Chamfer Distance` xuống `19.89`, thắng cả `GPT-4o` 8-shot lẫn `Text2CAD`).
3. **`CAD-Coder` (`2505.14646`, MIT 2025, tr. 1, 3–4, 10–11):**
   - Xây dựng `GenCAD-Code` (`163.671` cặp ảnh + script `CadQuery` Python), đạt **100% cú pháp hợp lệ** và đọc hiểu được cả **ảnh chụp vật thật in 3D ngoài đời**.
   - **Phát hiện bẫy "Quên kiến thức nền" (*Catastrophic Forgetting*, tr. 10–11, Hình 5):** Khi fine-tune `Qwen2.5-Coder-14B` với `LR = 2e-5` trên tập dữ liệu chỉ gồm Sketch-Extrude, mô hình bị **quên cách gọi `.edges().fillet()`** vốn có sẵn trước khi fine-tune! Khi hạ một nửa tốc độ học (`LR = 1e-5`), mô hình giữ lại được khả năng gọi các phép toán nâng cao (`fillet`) chưa từng xuất hiện trong tập fine-tune.
4. **`Text2CAD-Bench` (`2605.18430`, 2026, tr. 1–4, 18–20):**
   - Đánh giá toàn diện 4 cấp độ phức tạp `L1 -> L4`, chỉ ra **khoảng trống thật sự của thế hệ AI CAD hiện tại**: các mô hình làm tốt `L1–L2` (khối cơ bản + Boolean), nhưng **rớt mạnh ở `L3–L4`** khi gặp `Loft` đa tiết diện dị hình kèm đường dẫn Bezier, `Sweep`, `Shell` mỏng, `Fillet/Chamfer` chuỗi cạnh (~70 dòng code / >26 lệnh API).
   - **Quy tắc cấu trúc hóa ngữ cảnh tốt nhất cho LLM sinh CAD (tr. 4):** Mô tả theo trật tự phân cấp **`Hình dáng tổng thể (Global shape) → Tính năng cục bộ (Local features) → Chi tiết hoàn thiện (Fillet/Chamfer/Holes) → Tổng kết kích thước bao (Global summary)`** cho kết quả vượt trội so với liệt kê rời rạc.

---

## 3. Tám nguyên lý thiết kế rút ra trực tiếp cho định hướng Native AI CAD của `TubeCAD`

Từ thực nghiệm của cả 13 bài báo trên, nếu phát triển `TubeCAD` tiến lên một **Native AI CAD**, đây là 8 quyết định kiến trúc có bằng chứng khoa học vững chắc nhất:

1. **Chọn *Executable Typed DSL / Code Representation* thay vì *Quantized Binary Tokens*:** (`CAD-Coder`, `cadrille`, `Text2CAD-Bench` đều chứng minh mã có cấu trúc + bộ chọn ngữ nghĩa vượt xa chuỗi token lượng tử hóa kiểu `DeepCAD` cả về độ chính xác số thực `double` lẫn khả năng mở rộng sang `Revolve, Sweep, Loft, Shell, Fillet, Chamfer, Tube Notch`).
2. **Giữ vững kiến trúc *Hybrid Analytic–Neural* cho dữ liệu Scan STL:** Theo đúng kết luận của `Point2CAD` (CVPR 2024), không bao giờ dùng LLM/mạng nơ-ron đoán mò tọa độ mặt lắp ghép trên lưới Scan; hãy để AI gọi trực tiếp các bộ khớp giải tích chính xác sẵn có trong `TubeCAD.Scan` (`fitPlaneIrls`, `fitCylinderRansacLm`, `extractStudBolt`, `LiveSectionSlicer`) rồi dựng B-Rep bằng nhân `OpenCASCADE`.
3. **Trang bị *BRepNet Co-Edge Graph Summary* làm "Xúc giác Tô-pô" cho AI:** Xuất một bản tóm tắt JSON siêu gọn từ `TopoDS_Shape` gồm danh sách `Face_i` (loại mặt giải tích, diện tích, pháp tuyến, hộp bao) và `Edge_j` (loại đường, chiều dài, **lồi/lõm/mượt** `Concave/Convex/Smooth`, cặp mặt kề) như `BRepNet` — tốn chưa tới vài trăm token nhưng xóa bỏ hoàn toàn sự mù mờ về tô-pô khi chọn cạnh `Fillet/Chamfer` hay mặt `Shell`.
4. **Dùng phép chiếu *Orthographic + Isometric có gắn nhãn ID* cho vòng lặp Visual QA:** Kết hợp bài học của `CADCodeVerify` (4 góc nhìn + câu hỏi kiểm chứng Yes/No) và cảnh báo méo phối cảnh của `CAD-MLLM` (dùng camera trực giao *Orthographic* kèm nhãn `F1, F2, E1...` để VLM không đọc sai tỷ lệ hình học).
5. **Đặt *Programmatic Geometric & DFM Verifier* ngay trong vòng lặp sinh của Agent:** Học từ `CAD-MLLM` (`DangEL`, `SIR`, `FluxEE`) và `cadrille` (phần thưởng thực thi chương trình), kết hợp sẵn với `BRepCheck_Analyzer`, `StlCollisionClearanceMap`, `VirtualWrenchClearanceChecker`, `TigTorchClearanceChecker` và `BentTubeValidator` của `TubeCAD` để tự động chặn & yêu cầu AI sửa ngay các phương án tự cắt, hở biên hoặc vướng cờ-lê/mỏ hàn trước khi hiện lên UI.
6. **Đồng bộ hai chiều (`GUI ↔ DSL AST`) để giữ trọn quyền kiểm soát của kỹ sư:** Khắc phục triệt để nhược điểm *history-free* của `BrepGen` — mọi khối do AI đề xuất phải đi vào đúng `PartDocument` / `Feature Tree` / `Instant3D` để người dùng click sửa từng milimét bằng tay bất cứ lúc nào.
7. **Chuẩn hóa Prompt nội bộ theo tháp 4 tầng của `Text2CAD-Bench`:** Khi đóng gói ngữ cảnh từ giao diện gửi cho LLM, luôn tổ chức theo thứ tự: *(1) Khung bao & Hệ trục/Mặt chuẩn Scan → (2) Khối chính (Boss/Tube) → (3) Tính năng phụ/Lỗ/Gân → (4) Bo/Vát hoàn thiện & Ràng buộc DFM*.
8. **Nếu sau này Fine-tune mô hình riêng (Local VLM/LLM), dùng *Low-LR SFT + Execution RL*:** Áp dụng trực tiếp bài học từ `CAD-Coder` (`LR = 1e-5` chống quên lệnh `.fillet()/.shell()`) và `cadrille` / `CADFusion` (online RL / DPO từ kết quả biên dịch OpenCASCADE & ảnh render).
