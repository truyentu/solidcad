# Spec: Cải tiến logic convert ống cong → ống thẳng

> **Bản nháp lịch sử — KHÔNG dùng trực tiếp để implementation.** Bộ [spec STEP bent-to-straight](spec-step-bent-to-straight-index.md) thay thế tài liệu này khi có mâu thuẫn. Những khẳng định dưới đây về API lấy UV, độ chính xác tuyệt đối, tổng twist, multi-panel luôn thành công và round-trip bắt mọi lỗi chưa được chứng minh hoặc đã được hiệu chỉnh trong spec mới. Giữ nội dung để truy vết trao đổi, không phải yêu cầu đã duyệt.

Updated: 2026-09-25
Scope: `src/core/export/*`, `src/core/import/step/*`
Mục tiêu cuối: import 1 file STEP ống cong bất kỳ → xuất (A) dữ liệu YBC cho máy uốn + (B) ống thẳng có notch/cut đúng vị trí cho máy cắt laser.

---

## 0. Chốt lại mô hình lý thuyết đúng

**Đây là phần phải đọc trước khi sửa bất kỳ dòng code nào.**

Có hai bài toán khác nhau, rất dễ nhầm:

| | Câu hỏi | Công thức | Dùng khi |
|---|---|---|---|
| **Hình học** | Trên ống ĐÃ uốn, chiều dài cung dọc bề mặt tại góc θ? | `(R + r·cosθ)·φ` | đo kiểm trên chi tiết thật |
| **Sản xuất** | Cắt lỗ ở đâu trên ống THẲNG để sau khi uốn nó rơi đúng chỗ? | `s = arc length neutral axis`, **không phụ thuộc θ** | **workflow của project này** |

Workflow của project là **cắt phẳng rồi uốn**, nên mô hình đúng là mô hình **sản xuất**.

Cơ sở: trong quá trình uốn, mặt cắt ngang giữ phẳng và vuông góc centerline (plane sections remain plane — giống lý thuyết dầm). Một material point **ở lại trong mặt cắt của nó**. Mặt cắt được định vị bằng arc length của neutral axis. Suy ra:

```
x_thẳng = arc length neutral axis      (không phụ thuộc θ)
θ_thẳng = θ_cong                       (vật liệu không chạy quanh chu vi)
```

**Kết luận quan trọng:** mapping arc-length theo centerline mà `DevelopedCenterline` đang dùng **chính là mô hình bậc nhất đúng của ngành**, không phải sai. KHÔNG được implement correction `(R + r·cosθ)` — làm vậy sẽ sai part đi hàng chục mm theo chiều ngược.

Sai số thực còn lại chỉ gồm 3 thứ, đều là **vật liệu**, không phải hình học:

1. **Elongation / neutral axis shift** — neutral axis dịch về intrados. Nguồn: rotary draw bending thick-wall study (16Mo3, 10CrMo9-10): *"the neutral axis moves towards the inner arc; wall thinning at the extrados, thickening at the intrados"*
2. **Springback** — sai bend angle → mọi feature **phía sau** bend đó dịch theo. Nguồn sai vị trí lớn nhất thực tế
3. **Ovalization** — mặt cắt dẹt → θ dịch. Bậc hai, chỉ đáng bù khi `R/D < 2`

Đúng 2 thứ mà BLM ArTube khai báo bù: *"estimates the deformations that the bending process will cause (springback and elongation), appropriately correcting the laser cutting path"*.

**Nguyên tắc thiết kế rút ra:** tách hình học (exact, tính được) khỏi vật liệu (empirical, phải đo). Đừng trộn.

---

## 1. Bảng tổng hợp cải tiến

| # | Cải tiến | Loại | Ưu tiên | Chặn ai |
|---|---|---|---|---|
| C1 | Neo datum góc vào bend 1, bỏ trục Y global | **Bug fix** | P0 | C2, C6, C7 |
| C2 | Propagate `arcNormal` vào `BendZone`, tính `C` | Thiếu tính năng | P0 | C6, C7, luồng YBC |
| C3 | Dùng UV của mặt analytic thay cho closest-point projection | Độ chính xác | P0 | — |
| C4 | Nhận diện torus + chain → STEP-only xử lý được ống cong | Thiếu tính năng | P0 | mục tiêu chính |
| C5 | Hai thang arc-length `s_geom` / `s_mat` | Kiến trúc | P1 | compensation |
| C6 | Bất biến `θ_k == ΣC_i` làm self-check | Verification | P1 | — |
| C7 | Báo cáo tolerance stack + `θ_local` | Usability | P1 | — |
| C8 | Cylinder nhiều panel thay vì một seam | Bug fix | P1 | through-slot |
| C9 | Round-trip verification làm cổng xuất file | Verification | P1 | — |
| C10 | Xuất datum + witness mark | Process | P2 | dùng được ở xưởng |
| C11 | Validate bendability (planarity, clamp space) | Robustness | P2 | — |
| C12 | Bishop frame cho freeform / 3-roll | Mở rộng | P3 | — |

---

## 2. C1 — Neo datum góc vào bend 1

### Vấn đề

`DevelopedCenterline.cpp:83-101`, hàm `makeLineFrame`:

```cpp
if (previousFrame.has_value()) {
    ... parallel transport ...          // ✅ đúng
}
return frameFromTangentAndNormal(origin, tangent, gp_Vec(0, 1, 0));   // ❌ segment đầu tiên
```

Segment đầu không có `previousFrame` → lấy **trục Y global** làm normal tham chiếu. Tức `θ=0` neo vào hệ toạ độ của file CAD.

Hệ quả:
- Xoay part trong CAD → `θ=0` chạy theo
- Nếu trục ống gần song song Y, code nhảy sang `(0,0,1)` (`DevelopedCenterline.cpp:64-69`) → datum nhảy 90°, cùng part export 2 lần có thể lệch nhau
- Output không nói cho ai biết phải nạp ống vào máy uốn theo hướng nào

Lưu ý: **vị trí tương đối vẫn đúng** (θ của notch và pháp tuyến bend plane cùng một frame), nên kết quả hiện tại không "sai hình dạng". Cái mất là **ý nghĩa vật lý của datum**.

### Giải pháp

Bend đầu tiên tự sinh ra một hệ orthonormal hoàn chỉnh. Tại điểm tiếp tuyến giữa `L0` và arc `A1`:

```
t0 = tangent của L0
e1 = normalize(P1 − C1)      // P1 = điểm tiếp tuyến, C1 = tâm uốn → hướng extrados
n1 = trục torus              // pháp tuyến bend plane
```

Ba vector này **tự động vuông góc đôi một**: `e1 ⊥ n1` (e1 nằm trong bend plane), `e1 ⊥ t0` (tại điểm tiếp tuyến, bán kính ⊥ tangent).

Đặt:
```
θ = 0        ≡  e1                    (extrados bend 1)
chiều dương  ≡  b1 = t × e1
θ_i = atan2(v·b1, v·e1)
```

Transport `e1` về `s=0` là trivial: đoạn thẳng không xoay frame, `e1` hằng số dọc `L0`.

### Thay đổi code

`buildFromSegments` phải thành **two-pass**:
1. Pass 1: scan segments, tìm arc đầu tiên, tính `e1`
2. Pass 2: build chain với `e1` làm normal khởi điểm thay cho `gp_Vec(0,1,0)`

### Fallback chain

```
Có bend?
├── Có  → θ=0 ≡ e1 của bend 1              [intrinsic, xuất YBC được]
├── Không, có end-cut không đối xứng
│        → θ=0 ≡ pháp tuyến mặt cắt đầu    [datum yếu, ghi rõ là suy ra]
└── Không gì
         → θ=0 tùy ý, MARK arbitrary trong report
           và REFUSE xuất YBC
```

Nguyên tắc: **không bao giờ im lặng chọn trục global** như hiện tại.

### Verify

- `|e1·t0| < tol` — nếu fail thì arc không tiếp tuyến với đoạn thẳng → chain nối sai, dừng
- Test case: dựng ống 1 bend + notch lệch góc biết trước (vd 37°), assert `θ` ra 37° ± 0.01°
- Test case: xoay toàn bộ part 45° trong CAD → `θ` phải **không đổi** (hiện tại sẽ đổi)

---

## 3. C2 — Propagate `arcNormal` vào `BendZone`

### Vấn đề

Dữ liệu thô đã có. `DevelopedSegment` chứa pháp tuyến bend plane (`DevelopedCenterline.h:22`):

```cpp
gp_Dir arcNormal{0, 0, 1};
double signedSweepRad = 0;
```

Nhưng `BendZone` — thứ xuất ra ngoài (`StraightExportTypes.h:30-36`) — chỉ có:

```cpp
QString id;  double sStartMm, sEndMm;  double bendAngleDeg;  double radiusMm;
```

Không có pháp tuyến → **`C` không tính được** từ output, dù thông tin nằm sẵn một lớp bên dưới. Đây là nút chặn cả luồng YBC lẫn C6, C7.

### Giải pháp

Thêm vào `BendZone`:

```cpp
gp_Dir planeNormal;        // đã canonicalize dấu
gp_Dir extradosAtStart;    // e_k
double rotationCDeg = 0;   // C so với bend trước; bend 1 = 0 theo định nghĩa
gp_Pnt tipPoint;           // tangent intersection point
double tangentLengthMm;    // T = R·tan(φ/2)
```

Công thức C:

```cpp
C_i = atan2((n_{i−1} × n_i) · t_i,  n_{i−1} · n_i)
```

Cùng trục `t` và cùng handedness với θ ở C1 → θ và C không thể lệch nhau.

### Canonicalize dấu — bắt buộc

OCCT trả trục torus với dấu **tùy ý**; cùng một bend có thể ra `n` hoặc `−n`, làm `C` lệch 180°. Chốt dấu bằng **điểm giữa arc**:

```cpp
const double sign = ((P_start − C) ^ (P_mid − C)) · axis;
n = (sign > 0) ? axis : -axis;
```

Dùng midpoint vì nó tránh **cả hai** case degenerate: sweep = 0 và sweep = 180°. Nếu dùng `t_in × t_out` thì bend 180° cho cross product = 0 → chết.

Code hiện tại đã dùng midpoint đúng cách trong `arcSweepThroughMidpoint` (`DevelopedCenterline.cpp:427`) và `appendArc` (`:379`) — phần này giữ nguyên, chỉ cần tái dùng cho việc chốt dấu normal.

### Verify

- Ống 3 bend đồng phẳng → `C2 = C3 = 0°`
- Ống 3 bend, bend 2 xoay 90° → `C2 = 90°`
- S-bend cùng mặt phẳng → `C = 180°`
- Đảo dấu `arcNormal` thủ công trong test → `C` phải vẫn đúng (chứng minh canonicalize hoạt động)

---

## 4. C3 — Dùng UV của mặt analytic thay cho projection

### Vấn đề

`TubeMaterialMapper::bentPointToMaterial` (`TubeMaterialMapper.cpp:15-41`) tính lại `(s, θ)` bằng closest-point projection lên centerline, rồi phải dựng gate loại điểm sai (`:34-38`):

```cpp
const double tangentResidual = std::abs(v.Dot(gp_Vec(f->tangent)));
const double tangentTolerance = std::max(1.0e-4, 1.0e-6 * r);
if (tangentResidual > tangentTolerance) return std::nullopt;   // reject
```

Gate này chặt (1e-4 mm) và chính là nguồn "mapping-failure ratio" mà `OdFootprintCandidateResolver` phải xử lý bằng cách loại candidate "poisoned".

Điểm nằm gần mối nối line↔arc bị clamp vào endpoint → residual lớn → bị reject, dù nó là điểm hợp lệ.

### Giải pháp

File STEP **đã chứa sẵn** `(s, θ)` trong tham số hoá của mặt. Đọc trực tiếp thay vì tính lại:

```
p nằm trên mặt nào?
├── GeomAbs_Cylinder  (đoạn thẳng)
│     BRepAdaptor_Surface::Parameter(p) → (u, v)
│     u = góc quanh trục            → θ       (exact)
│     v = khoảng cách dọc trục      → s_geom  (exact)
│
└── GeomAbs_Torus     (đoạn uốn)
      một tham số = góc quanh mặt cắt ống  → θ
      tham số kia = góc dọc spine          → s_geom = s_start + R·angle
```

Không projection, không tolerance gate, không reject điểm. Sai số = 0 (bằng độ chính xác của STEP).

**Chi tiết phải xử lý:** gốc `u` của mỗi face là tùy ý, nên phải **calibrate offset θ cho từng face** bằng cách transport θ từ face đầu tiên qua chain. Làm một lần khi dựng chain, không phải mỗi điểm.

Kèm theo: lấy biên cut bằng **shared edge** giữa cut face và OD face → được `Geom_Curve` chính xác, rồi sample adaptive bằng `GCPnts_TangentialDeflection` (dày ở góc gấp, thưa ở đoạn thẳng) thay vì sample đều.

### Ghi nhận

`StepTubeBRepAnalyzer` **đã dùng đúng kỹ thuật này** cho cylinder: `BRepTools::UVBounds` (`:256`), và `StepTrimLoopPath` chứa `materialPoints` trực tiếp. Việc cần làm là mở rộng lên torus (xem C4) và áp lại cho nhánh chính.

### Verify

- So `(s, θ)` từ UV vs từ projection trên ống thẳng → phải trùng trong 1e-6
- Đếm số điểm bị reject: phải về 0
- Test điểm ngay tại mối nối line↔arc → không bị reject nữa

---

## 5. C4 — Nhận diện torus + chain (nút chặn mục tiêu chính)

### Vấn đề

Ma trận thực trạng:

| | Tube dựng trong app | STEP + metadata SolidWorks | **STEP bất kỳ** |
|---|---|---|---|
| Ống thẳng | ✅ | ✅ | ✅ `StepOnlyTubeUnfolder` |
| **Ống cong** | ✅ | ✅ | ❌ **trống** |

Ô dưới-phải là mục đích project, và đang trống.

Nhánh chính phụ thuộc metadata (`RollCageProject.h:97-99`, comment tự khai): `explicitNotchLoops` = *"Imported cut-boundary loops from SolidWorks payloads"*, `explicitCutExtrudes` = *"Imported SolidWorks cut-extrude cutter intent"*. Với STEP bất kỳ, `NotchLoopExtractor::extractFromTube` (`:126-138`) trả `{}` vì không có `explicitNotchLoops`, cũng không có `isBuilt`/`isTrimmed`/`trimmedShape` (do builder nội bộ sinh).

Nhánh STEP-only thì loại torus thẳng (`StepTubeBRepAnalyzer.cpp:263-268`):

```cpp
if (surface.GetType() == GeomAbs_Cylinder) {
    addCylinderGroup(cylinderGroups, candidate);
} else {
    candidate.rejectionReason = QStringLiteral("nonCylindrical");   // ← torus rơi vào đây
}
```

Và developed length lấy từ v-extent của một mặt trụ (`:287`) — vô nghĩa với ống cong:

```cpp
report.developedLengthMm = std::abs(selectedGroup->vMax - selectedGroup->vMin);
```

`StepTubeAnalysisReport` không có centerline, không có `bendZones`, không có segment. Torus chỉ xuất hiện đúng một lần trong `surfaceTypeName()` (`:41`) để in diagnostic.

### Giải pháp

Mở rộng `StepTubeBRepAnalyzer`:

1. **Nhận torus làm bend candidate**: `minor radius ≈ OD/2` → OD face của đoạn uốn; `minor ≈ OD/2 − t` → ID face
2. **Trích primitive từ torus**: major radius = bend radius (CLR), trục torus = pháp tuyến bend plane, U-extent = bend sweep
   - Cảnh báo: trim bởi cut có thể co parametric range. An toàn hơn là lấy 2 vòng tròn biên nơi torus gặp cylinder kề, thay vì tin `FirstUParameter`/`LastUParameter`
3. **Phân biệt OD của ống vs cylinder của lỗ**: một lỗ có thể trùng bán kính OD/2. Phân biệt bằng **trục** — OD face của ống có trục chain được với nhau; trục lỗ hướng gần như xuyên tâm
4. **Chain theo tangency**: mỗi primitive có 2 endpoint trên centerline; nối những cái trùng endpoint trong tolerance **và** khớp tangent. Kết quả: chuỗi Line, Arc, Line, Arc, …
5. **Dựng `DevelopedCenterline`** từ chain → tái dùng nguyên vẹn class đã có
6. Thay `developedLengthMm` scalar bằng `totalLengthMm()` của chain
7. Trim loop trên torus face: UV → `(θ, angle)` → `s = s_start + R·angle` (theo C3)

### Fallback khi STEP mất mặt analytic

Rủi ro thực: một số STEP export mặt trụ/torus thành BSpline, hoặc chỉ có faceted mesh. Lúc đó C3/C4 không áp dụng được. Fallback: **cross-section sampling** — cắt solid bằng chuỗi mặt phẳng, lấy centroid mỗi mặt cắt → point cloud → fit chuỗi line/arc. Kém chính xác hơn nhưng luôn chạy. Phải ghi rõ trong report là đang dùng đường fallback.

### Verify

- STEP ống 1 bend không cut → centerline chain đúng, `totalLengthMm` khớp giá trị tính tay
- STEP ống 3 bend + 2 lỗ thân + notch 2 đầu → tất cả feature xuất hiện, `θ` đúng
- STEP ống thẳng → không regression so với hành vi hiện tại
- STEP có lỗ đường kính đúng bằng OD → không bị nhận nhầm là OD face

---

## 6. C5 — Hai thang arc-length

### Vấn đề

`DevelopedCenterline` chỉ có một thang `s`. Compensation (elongation) không có chỗ cắm mà không làm bẩn phần hình học.

### Giải pháp

| Thang | Giá trị trên arc | Dùng để |
|---|---|---|
| `s_geom` | `R · φ` (centerline hình học) | **đọc** vị trí feature từ model ống cong |
| `s_mat` | `BA` = bend allowance (neutral axis) | **ghi** vị trí feature lên ống thẳng |

Đoạn thẳng góp như nhau vào cả hai. Giữa chúng là hàm đơn điệu piecewise-linear.

```
Đọc:  p (3D trên ống cong) → (s_geom, θ)     [qua UV — C3]
Bù:   s_mat = map(s_geom)                     [bảng calibration]
Ghi:  (x,y,z) = (s_mat, r·cosθ, r·sinθ)
```

Mỗi bend → một scalar `E_i = R·φ_i − BA_i`. Bảng key theo `(material, OD, wall, R, φ)`, nạp từ file ngoài. Khi chưa có dữ liệu calibration thì `E_i = 0` → degenerate về hành vi hiện tại, không regression.

Cực dễ calibrate: uốn một mẫu thử, đo, ghi. Đây đúng cách BLM làm (máy uốn **đo** elongation rồi truyền sang máy laser, không predict bằng lý thuyết).

### Verify

- Bảng rỗng → output trùng bit-for-bit với hành vi hiện tại
- Nạp `E = 2mm` cho bend 1 → mọi feature sau bend 1 dịch đúng 2mm, feature trước bend 1 không đổi

---

## 7. C6 — Bất biến `θ_k == ΣC_i` làm self-check

### Ý tưởng

Với ống nhiều bend, ta có **hai đường độc lập** tới cùng một con số, và chúng phải trùng. Gọi `θ_k^bend` là góc vật liệu của hướng extrados tại bend `k`. Theo datum C1, `θ_1^bend = 0`. Khi đó:

```
θ_k^bend  ==  Σ C_i   (i = 2..k),   mod 2π
```

- Bên trái: transport `e_k` (lấy trực tiếp từ torus của bend `k`) về frame gốc
- Bên phải: tổng các `C` tính từ pháp tuyến các bend plane

Hai đại lượng đến từ **hai nguồn dữ liệu khác nhau** trong file STEP. Lệch → có lỗi.

### Giá trị: định vị lỗi, không chỉ phát hiện

Check chạy tích lũy, nên bend đầu tiên lệch chính là bend gây lỗi:

```
bend 2: θ_2 = 45.0°,  ΣC = 45.0°   OK
bend 3: θ_3 = 90.1°,  ΣC = 90.0°   OK
bend 4: θ_4 = 12.3°,  ΣC = 192.3°  FAIL  ← lệch đúng 180°
```

Lệch đúng 180° là dấu hiệu kinh điển của **dấu `arcNormal` bị đảo** ở bend 4 → C2 canonicalize sai.

Đây là format "checkpoint với expected value, tìm FAIL đầu tiên" của `rules/debug-methodology.md` RULE 13, nhưng **tự sinh ra từ hình học** thay vì viết tay. Với ống 1 bend không có check này; từ bend 2 trở đi, mỗi bend thêm vào là một phương trình kiểm tra miễn phí.

### Ngưỡng

Sai số cho phép nên chặt vì đây là kiểm tra thuần số học, không liên quan vật liệu: `0.01°`. Vượt ngưỡng → ghi vào `warnings` và đánh dấu `datumConsistent = false`.

---

## 8. C7 — Báo cáo tolerance stack + `θ_local`

### Vấn đề

Mapping hình học exact không có nghĩa part sẽ đúng. Mỗi bend có sai số góc thực (springback dao động, tooling wear), và feature nằm **sau** `k` bend tích lũy sai số của **tất cả** `k` bend đó:

```
σ_θ(feature)  ≈  sqrt( Σ σ_C,i² )    over các bend giữa datum và feature
```

Hệ quả: cùng một blank, feature gần datum thì chính xác, feature ở đầu xa sau 4 bend sai số quay lớn hơn — dù toán học exact. Hiện tại pipeline không xuất thông tin này, nên người làm công nghệ không biết feature nào rủi ro.

### Giải pháp — hệ quả 1: chọn datum có cơ sở

Việc chọn datum trở thành **quyết định kỹ thuật**, không phải tùy ý. Nếu part có cope quan trọng (mối ghép cần khít) ở đầu xa, neo datum ở bend 1 là chọn tệ nhất cho nó.

Cho phép chỉ định feature critical, rồi chọn `datumEnd` + bend anchor sao cho **minimize số bend giữa datum và feature critical**. Với part đối xứng, đôi khi chỉ cần đảo đầu nạp là sai số giảm một nửa.

### Giải pháp — hệ quả 2: xuất `θ_local`

Với cut feature `F` giữa bend `k` và `k+1`, ngoài `θ_F` toàn cục, xuất thêm:

```
θ_F^local  =  θ_F − θ_k^bend        // lệch so với bend plane gần nhất
```

`θ_F^local` **đo được bằng thước đo góc trên chi tiết thật**: đặt ống đã uốn lên bàn sao cho bend plane nằm trong mặt bàn, đo góc tới lỗ. `θ_F` toàn cục thì không đo được bằng cách nào nếu feature ở xa datum.

Report nên có **cả hai**: `θ` toàn cục (cho máy) và `θ_local` (cho người kiểm).

### Format report đề xuất

```
feature          θ_global   bend gần nhất   θ_local   #bend từ datum   σ_θ
notch_end_A        0.0°     bend_1            0.0°          0          ~0
hole_side_1       47.3°     bend_1           47.3°          1         0.3°
slot_mid         118.6°     bend_2           28.6°          2         0.4°
notch_end_B      192.8°     bend_4            2.8°          4         0.6°   ← rủi ro cao nhất
```

---

## 9. C8 — Cylinder nhiều panel thay vì một seam

### Vấn đề

`OuterSurfaceCamSafeCylinderBuilder.cpp:1112`:

```cpp
warnings << QStringLiteral("Through slot crosses CAM-safe seam; multi-seam split is not implemented yet.");
```

Gốc vấn đề: một mặt trụ analytic cần **một** đường seam để mở `θ` từ `[0, 2π)` thành khoảng. Nếu slot cắt ngang seam đó thì pcurve bị đứt. Thuật toán hiện tại chọn seam ở khoảng góc trống lớn nhất — cách này fail khi có slot chiếm nhiều vùng θ.

### Giải pháp

Đừng cố tìm **một** seam tốt. Thay vào đó:

1. Chiếu mọi loop cut lên trục θ, tìm **tất cả** các gap không có feature
2. Đặt một seam vào giữa **mỗi** gap → chia trụ thành N panel
3. Mỗi loop giờ nằm hoàn toàn trong đúng một panel → pcurve liền mạch
4. Sew N panel bằng `BRepBuilderAPI_Sewing`

Với `N = 1` degenerate về thuật toán hiện tại → không regression. Với slot phức tạp, N tự tăng. Không case nào fail.

Output vẫn là analytic trimmed cylinder — CAM nhận diện được, không phải facet.

### Edge case

Nếu **không có gap nào** (feature phủ kín 360°, ví dụ full-wrap cope) → không chia được panel. Trường hợp này đã có đường riêng (`FullWrapStartCope` / `FullWrapEndCope`), giữ nguyên.

### Verify

- Through-slot cắt ngang vị trí seam cũ → phải ra analytic, không còn warning
- Hex hole crossing seam (đã có test) → không regression
- 3 slot ở 3 vùng θ khác nhau → N = 3 panel, sew thành 1 shell kín

---

## 10. C9 — Round-trip verification làm cổng xuất file

### Ý tưởng

Đây là thứ biến "hy vọng đúng" thành "biết đúng", và rẻ.

```
STEP ống cong
   ↓  extract  (C3, C4)
centerline chain + YBC + feature (s_geom, θ)
   ↓  unroll  (C1, C5)
ống thẳng + cut positions (s_mat, θ)
   ↓  FORWARD bend lại bằng chính YBC + map ngược s_mat → s_geom
ống cong tái tạo
   ↓  so sánh với STEP gốc
max deviation  →  phải < 0.05 mm
```

### Vì sao đáng làm

Một phép so sánh bắt được **toàn bộ** lớp lỗi convention cùng lúc:

- sai dấu θ
- sai chiều C
- sai thứ tự transform
- seam đặt sai
- chain nối sai segment
- offset θ per-face chưa calibrate (C3)

Đây là "known test case" của RULE 13 nhưng **tự sinh ra cho mọi part**, không phải làm thủ công từng cái.

### Hành vi khi fail

**Refuse export** và báo checkpoint nào lệch, thay vì xuất file sai âm thầm. Đây là điểm quan trọng: một file STEP sai vị trí notch trông hoàn toàn bình thường khi mở bằng CAD — không có cách nào phát hiện bằng mắt. Fail loud.

Ngưỡng `0.05 mm` là sai số **thuần số học** (không tính compensation vật liệu), nên đặt chặt được. Nếu deviation lớn hơn, đó là bug code, không phải giới hạn vật lý.

---

## 11. C10 — Xuất datum + witness mark

### Vấn đề

Datum toán học đúng tuyệt đối vẫn vô dụng nếu **không truyền được sang xưởng**. Công nhân nạp ống xoay lệch 30° → mọi thứ lệch 30°.

### Giải pháp

Ba thứ phải xuất cùng hình học:

**1. Report datum đầy đủ**

```cpp
enum class AngularDatumSource { FirstBendExtrados, EndCutNormal, Arbitrary };

struct TubeDatum {
    int      datumEndIndex   = 0;       // đầu nào là s=0
    gp_Dir   feedDirection;             // t
    gp_Dir   angularZero;               // e1
    gp_Dir   angularPositive;           // b1 = t × e1
    AngularDatumSource source = AngularDatumSource::Arbitrary;
    QString  sourceBendId;              // "bend_1"
    double   witnessMarkSMm  = 0.0;
    bool     ybcExportable   = false;   // false khi source == Arbitrary
};
```

Cắm vào `DevelopedCenterline` như output của pass khởi tạo (C1); `TubeMaterialMapper` đọc `angularZero`/`angularPositive` thay vì tự dựng frame.

**2. Witness mark** — vết khắc nhỏ tại `θ=0`, gần đầu ống, ngoài vùng ngàm. Laser đang cắt rồi, thêm một vết gần như miễn phí, và nó biến datum từ con số trong file thành **vạch trên thép**.

Với rotary draw bending mọi arc đều phẳng nên **tổng twist = 0** → `θ=0` là **một đường sinh thẳng duy nhất** từ đầu đến cuối ống thẳng. Kiểm tra được bằng thước, canh được bằng mắt.

**3. `C0`** — góc nạp ban đầu, để máy uốn biết orientation khởi điểm.

### Vì sao cần

Cell tích hợp của BLM hoạt động được vì ống **không mất datum quay** giữa hai máy trong chuỗi. Khi laser và bender là hai máy rời, witness mark là thứ thay thế.

---

## 12. C11 — Validate bendability

Các bend plane liên tiếp cho biết part có uốn được không. Check ở bước import, rẻ hơn nhiều so với biết ở xưởng:

| Check | Fail nghĩa là |
|---|---|
| Mọi arc là torus (không BSpline) | Nếu fail → freeform/3-roll, YBC không đủ mô tả (xem C12) |
| Mọi junction tiếp tuyến | Nếu fail → có thể là mối hàn, không phải một ống uốn liền |
| Đoạn thẳng giữa 2 bend ≥ chiều dài clamp die | **Không đủ chỗ kẹp → part không uốn được** dù CAD hợp lệ |
| `R / D` trong khoảng tooling có | Ngoài khoảng → không có bộ khuôn |
| Đoạn đầu / cuối ≥ chiều dài tối thiểu | Quá ngắn → không kẹp được / không đẩy hết được |

Check thứ ba đáng làm nhất: chỉ suy ra được khi biết **cả chain**, không phải từ một bend. Và nó là loại lỗi mà CAD không bao giờ báo.

Thông tin phụ hữu ích cho người lập trình máy:
- `C_i ≈ 0` → hai bend **đồng phẳng**, một số máy làm trong một setup
- `C_i ≈ 180°` → S-bend cùng mặt phẳng

---

## 13. C12 — Bishop frame cho freeform / 3-roll

Với rotary draw bending, centerline là piecewise line + arc **phẳng**, nên parallel transport = xoay quanh trục arc, và **tổng twist = 0**. Code hiện tại đúng cho trường hợp này.

Với **freeform / 3-roll push bending**, centerline là space curve có **torsion**. Lúc đó:

- Frame bắt buộc dùng **Bishop frame** (rotation-minimizing), không phải Frenet — Frenet nhảy khi curvature qua 0
- **Tổng twist ≠ 0** → phải tích phân torsion dọc đường
- `θ=0` **không còn** là đường sinh thẳng → witness mark đơn lẻ không đủ, cần đánh dấu nhiều điểm
- YBC không mô tả được → cần curvature/torsion profile

Cách chuẩn trong literature: discretize bằng Frenet-Serret rồi map curvature/torsion sang machine params (Plettke et al.).

**Ưu tiên P3** — chỉ làm khi có nhu cầu thật. Nhưng nên **detect và báo lỗi rõ ràng** ngay từ C11 thay vì âm thầm cho ra kết quả sai.

---

## 14. Thứ tự thực hiện

Chia 3 milestone, mỗi cái xuất được giá trị độc lập.

### M1 — Sửa nền tảng (P0, không đổi input)

```
C1  neo datum vào bend 1          →  test: xoay part, θ không đổi
C2  arcNormal → BendZone, tính C   →  test: C của 3 bend biết trước
C6  bất biến θ_k == ΣC_i           →  bật ngay sau C2, gần như miễn phí
C9  round-trip gate                →  chốt lại M1
```

Chạy trên pipeline SolidWorks hiện có, không cần STEP-only. Hết M1 là có luồng **YBC** dùng được, và có cổng verification.

### M2 — Mở input sang STEP thuần (P0, mục tiêu chính)

```
C3  UV thay projection             →  áp cho cả 2 nhánh
C4  torus recognition + chaining   →  mở ô trống trong ma trận
C11 validate bendability           →  đi kèm C4, cùng chỗ đọc chain
```

Hết M2 là đạt mục tiêu project: STEP bất kỳ → YBC + ống thẳng.

### M3 — Chất lượng output (P1–P2)

```
C5  hai thang s_geom / s_mat       →  chỗ cắm compensation
C8  multi-panel cylinder           →  xoá warning through-slot
C7  tolerance stack + θ_local      →  report dùng được cho công nghệ
C10 datum + witness mark           →  dùng được ở xưởng
```

`C12` để ngoài, làm khi có part freeform thật.

### Nguyên tắc thực hiện

Theo `rules/debug-methodology.md` Pattern 6: **fix từng cải tiến một, verify sau mỗi cái.** Không làm 2 cải tiến cùng lúc — pipeline này nhiều stage, sai một chỗ output "bớt sai" chứ không rõ cái nào fix.

---

## 15. Test plan

### Test hình học (không cần build máy)

| Test | Kiểm | Chặn cải tiến |
|---|---|---|
| Ống 1 bend + notch lệch 37° | `θ` ra 37° ± 0.01° | C1 |
| Cùng part, xoay 45° trong CAD | `θ` **không đổi** | C1 |
| Ống không bend | `source == Arbitrary`, refuse YBC | C1 |
| 3 bend đồng phẳng | `C2 = C3 = 0°` | C2 |
| 3 bend, bend 2 xoay 90° | `C2 = 90°` | C2 |
| S-bend cùng mặt phẳng | `C = 180°` | C2 |
| Đảo dấu `arcNormal` thủ công | `C` vẫn đúng | C2 |
| Bend 180° | không degenerate (midpoint) | C2 |
| Điểm ngay tại mối nối line↔arc | không bị reject | C3 |
| So `(s,θ)` UV vs projection trên ống thẳng | trùng trong 1e-6 | C3 |
| STEP 1 bend không cut | chain đúng, `totalLengthMm` khớp tính tay | C4 |
| STEP 3 bend + 2 lỗ + notch 2 đầu | mọi feature xuất hiện, `θ` đúng | C4 |
| STEP ống thẳng | không regression | C4 |
| STEP có lỗ Ø đúng bằng OD | không nhận nhầm là OD face | C4 |
| Bảng compensation rỗng | output trùng hành vi hiện tại | C5 |
| `E = 2mm` cho bend 1 | feature sau bend 1 dịch 2mm, trước không đổi | C5 |
| Bend 4 đảo dấu normal | C6 báo FAIL đúng tại bend 4, lệch 180° | C6 |
| Through-slot cắt ngang seam cũ | analytic, hết warning | C8 |
| 3 slot ở 3 vùng θ | N=3 panel, sew thành shell kín | C8 |
| Mọi part trong bộ test | round-trip deviation < 0.05mm | C9 |
| Đoạn thẳng giữa 2 bend = 5mm | báo không đủ clamp space | C11 |
| Centerline có BSpline arc | báo freeform, refuse YBC | C11/C12 |

### Test không thể tự động

Compensation vật liệu (elongation, springback, ovalization) **không verify được bằng test hình học**. Cần uốn mẫu thật, đo, rồi so với dự đoán. Đây là ranh giới rõ: mọi thứ trên bảng là số học và phải exact; compensation là empirical và chỉ calibrate được.

---

## 16. Ngoài phạm vi

Ghi rõ để không bị scope creep:

- **Không** implement correction `(R + r·cosθ)` — sai mô hình, xem section 0
- **Không** predict springback/elongation bằng lý thuyết hay FEM — chỉ nạp bảng đo
- **Không** sửa `PreserveOriginalFaceAngle` (`CutNormalizer.cpp:81`, `EndCopeCutNormalizer.cpp:131`) — chưa có nhu cầu, mode `NormalToTubeSurface` đủ
- **Không** bỏ nhánh SolidWorks — giữ làm test harness đối chiếu với nhánh STEP-only trong lúc phát triển C4
- **Không** làm inverse FEM blank development — độ chính xác cao nhất nhưng nặng và cần material model, overkill cho tube laser

---

## 17. References

Nguồn đã kiểm chứng trong quá trình research:

- BLM Group — ArTube bù springback + elongation trên đường cắt laser, và nhận diện đồng thời cut + bend từ model 3D:
  - https://www.blmgroup.com/all-in-one
  - https://www.blmgroup.com/en-us/technologically-advanced-solutions
  - https://www.blmgroup.com/en-us/lasertube/lt5.10/programming
- Rotary draw bending, thick-wall — neutral axis dịch về intrados, wall thinning extrados / thickening intrados (FEM + thực nghiệm, 16Mo3 và 10CrMo9-10):
  - http://journals.theired.org/assets/pdf/20160518_102034.pdf
- Ovalization định lượng theo tooling (d=40, t=2, R=60, X5CrNi18-10):
  - https://www.researchgate.net/publication/326980689_Rotary-draw-bending_using_tools_with_reduced_geometries
- Feature extraction từ STEP AP214 — nhận diện được cylinder, cone, **toroid**, chamfer, fillet, thread, hole kể cả intersecting:
  - https://link.springer.com/content/pdf/10.1007/s12008-025-02414-3.pdf
- VTube — XYZ ↔ LRA/YBC, hỗ trợ **12 bend setup khác nhau** (lý do phải tách machine profile khỏi lớp hình học), springback calc từ ống đo thực:
  - https://advancedtubular.helpjuice.com/en_US/bender-to-xyz
  - https://advancedtubular.helpsite.com/articles/121083-springback-calculation-process-tutorial-using-measured-tube-data
- Freeform / 3-roll — Frenet-Serret discretization, curvature + torsion → machine params (Plettke et al.):
  - https://www.researchgate.net/publication/286715651_Basics_of_process_design_for_3D_freeform_bending
- K-factor / neutral axis shift (analogue sheet metal, để so sánh khái niệm):
  - https://www.thefabricator.com/thefabricator/article/bending/analyzing-the-k-factor-in-sheet-metal-bending
- Công thức bending tra cứu: https://bendtooling.com/tube-bending-formulas/
- Dataset thực nghiệm mở — TubeBEND, 318 quy trình rotary bending: https://arxiv.org/html/2509.10272

### Rule files liên quan

- `rules/debug-methodology.md` RULE 13 (domain logic bug, checkpoint + expected value) — cơ sở cho C6, C9
- `rules/known-bug-patterns.md` Pattern 3 (sign convention / coordinate system) — rủi ro chính của C1, C2
- `rules/known-bug-patterns.md` Pattern 6 (pipeline multi-stage) — lý do fix từng cải tiến một
- `rules/known-bug-patterns.md` Pattern 7 — cảnh báo: dễ nhầm frame mismatch thành lỗi geometry, instrument từng tầng
