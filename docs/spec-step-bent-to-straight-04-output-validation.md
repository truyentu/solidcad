# Spec 04 — OD surface, validation và export

Ngày: 2026-09-25
Trạng thái: Draft để user review.

## 1. Output laser

MVP chỉ xuất **mặt ngoài OD analytic trimmed surface** của ống thẳng.

Không yêu cầu:

- mặt trong ID;
- wall thickness;
- solid tube;
- boolean cutter volume trong output;
- feature history.

Output cần giữ các đường biên cắt trên OD, bao gồm notch hai đầu và cut trên thân.

## 2. Output shape contract

```cpp
struct StraightSurfaceOutput {
    TopoDS_Shape shape;
    bool analytic = false;
    bool valid = false;
    bool complete = false;
    bool laserExportEligible = false;
    double radiusMm = 0.0;
    double laserEnvelopeLengthMm = 0.0;
    double laserOriginShiftMm = 0.0;
    int sourceFeatureCount = 0;
    int mappedFeatureCount = 0;
    int partialFeatureCount = 0;
    int unsupportedFeatureCount = 0;
    int ambiguousFeatureCount = 0;
    int unresolvedBoundaryIntervalCount = 0;
    QStringList warnings;
};
```

Đây là sketch contract, không code để compile ngay. `valid` là B-Rep validity; `analytic` là loại surface; `complete` là coverage của toàn bộ boundary/region và shared reference model hợp lệ. Số face hoặc số point không thay cho completeness.

Builder hiện có `camSafe` với nghĩa hẹp: B-Rep analytic hợp lệ, kể cả khi đã omit một hole. **Giữ field legacy để tránh đổi nghĩa ở đường SolidWorks**, không dùng nó một mình để mở khóa export mới. Report mới dùng `legacyBuilderCamSafe` cho giá trị đó.

`laserExportEligible` chỉ true khi reference model/datum đã xác nhận, shape valid/analytic/complete, mọi seam crossing được xử lý, không có unresolved boundary và hình xuất vượt cổng verification. Warning nominal-only là cảnh báo vật liệu, không tự biến thành lỗi hình học; warning mất cut luôn chặn export. Điều kiện này không chứng nhận controller hoặc quá trình cắt thật an toàn.

## 3. Dựng mặt trụ

Tái sử dụng `OuterSurfaceCamSafeCylinderBuilder` sau khi đổi tất cả boundary feature thành material paths.

Input builder cần được mở rộng hoặc adapter hóa để nhận:

- `laserEnvelopeLengthMm = sOdMax - sOdMin` cùng transform từ datum reference; paths, bend markers và start/end đều đổi về cùng laser origin, không chỉ đổi riêng chiều dài;
- OD radius thật;
- start/end cope paths;
- closed side paths;
- start/end/through open paths;
- seam policy;
- source feature IDs.

Không dùng một mặt trụ trơn rồi bỏ qua notch vì builder không dựng được. Nếu analytic builder fail:

1. thử sửa grouping/seam/path ở material domain;
2. nếu không đạt thì trả `incomplete` hoặc `unsupported`;
3. faceted preview chỉ là tùy chọn hiển thị, không được tự động coi là laser production output trong MVP.

### 3.1 Giới hạn đã xác minh của builder hiện tại

Ba hành vi dưới đây đã được đọc trực tiếp trong source và **trái với nguyên tắc ở Spec 01 §3, Spec 03 §2.1 và Spec 03 §10**. Tái dùng builder không phải "chỉ viết adapter"; phải xử lý từng mục.

**(a) Cope bị sort theo theta — giả định `s` đơn trị theo theta.**

`sortedFullWrapUv` (`OuterSurfaceCamSafeCylinderBuilder.cpp:734-753`) sort điểm cope theo `U = theta`, rồi `yAtU` (`:773-790`) nội suy **một** giá trị `s` cho mỗi theta. Biên quay lại theo theta bị biến thành hàm đơn trị: tập cạnh sau sort khác tập cạnh gốc.

Hệ quả: cope do hai ống giao nhau ở góc chéo, hoặc bất kỳ biên `s(theta)` không đơn trị, bị reshape âm thầm trong khi B-Rep vẫn valid.

Bắt buộc chọn một:

- giới hạn class cope của MVP ở biên đơn trị theo theta, **kèm cổng kiểm tra tính đơn trị trên material path trước khi gọi builder**; biên không đạt trả `unsupported` và không đưa vào builder;
- hoặc thay `sortedFullWrapUv`/`yAtU` bằng đường dựng giữ nguyên thứ tự cạnh.

Không được mặc định biên cope luôn đơn trị.

**(b) `s` bị clamp âm thầm vào `[0, developedLength]`.**

`seamSafeUvPath` (`:493`) gọi `uv.SetY(std::max(0.0, std::min(developedLengthMm, uv.Y())))` — không warning, không đếm. Trái trực tiếp Spec 03 §2.1.

Bắt buộc: bỏ clamp hoặc chuyển thành kiểm tra có report. Điểm ngoài miền là `unresolved`, không phải điểm được kéo về biên. Xem Spec 03 §2.1 về overhang hợp lệ ở đầu miter.

**(c) Điểm ngoài tolerance bán kính bị loại rồi vẫn phân loại tiếp.**

`OuterSurfaceCutClassifier::classify` (`OuterSurfaceCutTopology.cpp:80-93`) chỉ giữ điểm có `|r − R_OD| <= 0.75 mm`, đếm phần bị loại vào `droppedPointCount`/`mappingFailureCount`, rồi **phân loại topology trên phần còn lại** (`:102-133`).

Bắt buộc: thêm cổng chặn theo `droppedPointCount` trước khi nhận kết quả phân loại. Vượt ngưỡng trả `partial`/`ambiguous`, không nhận `kind` rồi dựng tiếp.

**(d) Ngưỡng phân loại phải vào tolerance profile §7.**

Hiện là hằng số trong code, không có trong bảng §7:

| Hằng số | Vị trí | Rủi ro |
|---|---|---|
| `kOuterRadiusToleranceMm = 0.75` | `OuterSurfaceCutTopology.cpp:10` | quyết định điểm nào bị loại ở (c) |
| `kEndTouchToleranceMm = 2.0` | `OuterSurfaceCutTopology.cpp:11` | quyết định feature có "chạm đầu ống" |
| `thetaSpanRad >= 4.5 && axialSpan <= R*3.0` | `OuterSurfaceCutTopology.cpp:109-110` | heuristic full-wrap phụ thuộc đường kính; cope sâu trên ống lớn có thể vượt `3R` và bị phân loại sai |

Đưa cả ba vào profile, đặt tên và ghi vào report.

## 4. Seam và periodic theta

Theta là periodic. Mọi loop phải được unwrap trước khi build pcurve.

Builder phải:

- phát hiện loop crossing seam;
- chọn seam từ vùng không có feature hoặc chia surface thành nhiều analytic bands khi cần;
- giữ hình dạng polygon/spline/arc của biên, không nối tắt qua seam;
- report số panel/face và feature nào dùng panel nào.

Không chấp nhận warning kiểu “omitted only this hole” cho feature bắt buộc mà vẫn trả conversion complete. Không có cam kết luôn tìm được seam trống. Nếu phải chia panels, giữ provenance cho artificial edges, kiểm tra union miền giữ vật liệu và tránh downstream hiểu panel seam là đường cắt. Output có thể là face/shell/compound analytic, không yêu cầu kín như solid; target CAM còn cần acceptance riêng cho output nhiều panels. Không mở khóa export nếu topology đó chưa được kiểm chứng.

## 5. Biên notch hai đầu

Biên notch đầu không nhất thiết là inner wire kín trên một cylindrical face. Có thể là outer boundary đã bị cắt và chia qua nhiều face.

Analyzer phải thu thập:

- outer wire segments liên quan đến đầu ống;
- boundary edges giữa OD và cut face;
- endpoint của parent tube theo centerline;
- các đoạn boundary thuộc seam/face split nhưng không phải cut.

Sau grouping, start/end cope trở thành outer boundary path của mặt trụ straight, không phải side-hole.

## 6. Preserve cut-extrude geometry

STEP production không chứa lịch sử Cut-Extrude ổn định. MVP không phụ thuộc tên feature. Nó giữ hình học cuối:

- closed cut: output inner boundary trên OD;
- open cut tới đầu: output outer boundary path;
- through slot: output topology tương ứng;
- bevel/angled cut: giữ đường OD boundary; chỉ cam kết surface contour, không cam kết mặt thành hoặc bevel wall;
- blind pocket/rãnh không xuyên: có thể preview footprint OD nhưng không được tự diễn giải thành through-cut cho laser. Nếu không xác định được khả năng gia công từ input, report `UnsupportedManufacturingFeature` và chặn laser export. Không cần xuất ID nhưng có thể dùng topology trong source solid để phân loại.

## 7. Validation hình học

Trước export:

- `BRepCheck_Analyzer` output shape;
- outer radius trong tolerance;
- developed length > 0;
- tất cả path có đủ điểm/curve và orientation nhất quán;
- không có self-intersection không được xử lý trong outer wire;
- source feature count = mapped + partial + unsupported + ambiguous;
- nếu complete thì partial/unsupported/ambiguous = 0;
- output face/surface count phù hợp policy analytic;
- boundary distance hai chiều so với mapped source curves và kiểm tra retained/removed material region, để không đảo hole thành island;
- re-import file STEP vừa export và lặp lại validity/radius/boundary checks; preview đúng không chứng minh serialization đúng.

### Profile dung sai nominal đề xuất cho MVP

Đây là mặc định kỹ thuật để user review, không dung sai gia công được chứng nhận:

| Tham số | Mặc định |
|---|---:|
| Sai lệch ghép endpoint và phân loại support | 0,01 mm |
| Sai lệch tangent/frame tại junction | 0,01° |
| Chord error khi lấy mẫu/reconstruct boundary | 0,01 mm |
| Max boundary deviation sau mapping và sau STEP re-import | 0,05 mm |
| Clocking trên fixture có expected frame | 0,05° |

Tất cả giá trị đặt tên, ghi vào report; không thay bằng tolerance matching rộng của reference. Nếu tolerance ghi trong STEP vượt budget, hoặc precision của input không đủ, báo `InputToleranceExceeded`; không nâng ngưỡng ngầm để pass. So theta bằng metric chu kỳ và đổi góc sang `R*deltaTheta` khi kiểm tra khoảng cách. Resource limit cho sampling/validation phải cấu hình được; chạm giới hạn thì báo chưa chứng minh được, không tự nhận complete. Test YBC so theo serialization/rounding reference riêng, không dùng các ngưỡng này để cho phép đổi YBC.

#### Hai ngân sách sai số độc lập — không được trộn

Bảng trên là **ngân sách hình học**, chỉ áp cho reference model chưa làm tròn và cho biên laser. Bảng YBC là **kênh tương thích**, có ngân sách riêng theo reference.

Lý do phải tách: readstep làm tròn từng hàng tới 2 chữ số (`readstep.cpp:4462-4466`) và `Lsum` cộng dồn các giá trị **đã làm tròn** (`:4469`). Số kiểm chứng:

| Trường hợp | Kết quả |
|---|---|
| `R=1000`, `B=30.0049°` | `Larc` từ raw = 523.68; tính lại từ field đã xuất = 523.60 → lệch **0.08 mm** |
| 3 đoạn 100.004 mm | `Lsum` legacy = 300.00; `round(sum raw)` = 300.01 |
| `B` làm tròn 0.005°, cánh tay đòn 5000 mm | lệch đầu **0.43 mm** |

Lệch 0.08 mm đã vượt ngưỡng 0.05 mm ngay trên một bảng YBC hoàn toàn hợp lệ. Nếu áp chung một ngân sách, adapter sẽ bị coi là fail dù nó khớp reference đúng như yêu cầu.

Quy tắc:

- Hàng YBC **không phải nguồn hình học**. Ngưỡng 0.05 mm không bao giờ áp cho `Y/B/C/Larc/Radius/Lsum`.
- Không tính lại `Larc` hay `Lsum` từ các field đã làm tròn rồi so với giá trị raw. So từng field với reference theo đúng độ chính xác đã serialize.
- Không dùng chênh lệch do làm tròn của reference làm lý do sửa thuật toán YBC đã được user kiểm chứng.
- Ngược lại, không dùng việc YBC khớp reference làm bằng chứng hình học laser đạt ngân sách.

## 8. Report

Report JSON cần có:

```text
inputPath
units
sourceShapeValidity
selectedTube
outerDiameter
orderedSegments
bends
datum + laserOriginShiftMm
ybcBaseline + sourceFingerprint + roundingPolicy
toleranceProfile
sourceFeatures[] + unresolvedBoundaryIntervals[]
materialFeatures[] + sourceToOutputRelations[]
outputShape + laserExportEligible
validation + nominalOnly + compensationApplied
warnings
errors
status + sessionRevision
```

Mỗi feature report:

```text
id
kind
sourceFaces/sourceEdges
sourcePointCount
mappedPointCount
sMin/sMax
thetaMin/thetaMax
mappingFailures
status
warnings
```

## 9. Export semantics

UI phải tách:

- `Convert`: tạo result trong memory + preview;
- `Export Straight Surface`: ghi STEP sau khi user kiểm tra, với schema và precision được pin rõ (xem §9.1);
- `Export YBC`: MVP ghi JSON tương thích cấu trúc của console readstep cho một tube; giữ nguyên field names, row order, C shift và chính sách làm tròn. CSV LRA cũ vẫn là luồng riêng, không tự thêm định dạng mới;
- `Export Report`: ghi diagnostic kể cả khi incomplete/unsupported.

Không tự động ghi đè input STEP, project tham khảo hoặc AppData/G60BMT. Output trùng phải hỏi user trước; không xóa/bulk-clean file để xử lý lỗi. Không tự động gọi SolidWorks.

Cho phép export YBC riêng nếu reference model hoàn chỉnh và đã xác nhận datum, dù nhánh OD chưa hỗ trợ một cut; report phải nói laser chưa hoàn tất. Không cho export laser hình học hoàn chỉnh nếu bất kỳ biên cần thiết nào bị mất. Hai output ghép cặp phải có cùng source fingerprint/reference revision/datum; thay đổi một phần làm kết quả cũ stale. Bộ diagnostic không được mang nhãn file sẵn sàng gia công.

### 9.1 Pin schema và precision khi ghi STEP

Writer hiện tại dùng `STEPControl_AsIs` (`StraightTubeStepWriter.cpp:244-245`) và **không đặt bất kỳ `Interface_Static` nào** — grep không tìm thấy usage. Nghĩa là schema, units và write precision đều lấy default của OCCT.

Đây là vấn đề vì §7 yêu cầu re-import file vừa ghi rồi so biên trong ngân sách 0.05 mm. Nếu tham số ghi không được pin, kết quả so sánh phụ thuộc default có thể đổi giữa các phiên bản OCCT, và một lần nâng OCCT có thể làm test đang pass chuyển thành fail mà không có thay đổi hình học nào.

Bắt buộc pin và ghi vào report:

| Tham số | Yêu cầu |
|---|---|
| Schema | Chọn rõ `AP214` hoặc `AP203`, không để default |
| Units | mm, đặt tường minh |
| Write mode | Giữ analytic surface; không để mode nào tessellate mặt trụ |
| Write precision | Đặt giá trị và mode rõ, nhất quán với ngân sách §7 |

Yêu cầu thêm:

- Test re-import phải dùng **đúng** bộ tham số này; không so file ghi bằng setting A với setting B.
- Report ghi schema/units/precision thực tế đã dùng, để diff giữa hai lần export truy được nguyên nhân.
- Reference `TubeBuilder::exportToSTEP` của readstep đã nhận tham số schema (`TubeBuilder.h:101-105`) — có tiền lệ, không phải yêu cầu mới lạ.
- Nếu writer không giữ được analytic surface với bộ tham số đã pin, đó là lỗi chặn export, không phải lý do hạ yêu cầu analytic.

## 10. Compensation phase sau MVP

Data model phải để chừa chỗ cho:

- `s_geom` nominal từ STEP;
- `s_mat` sau calibration;
- springback correction per bend;
- machine profile YBC;
- witness mark/datum output.

Nhưng MVP ghi `compensationApplied=false` và không giả vờ chính xác sau gia công thực.
