# Spec 03 — Datum, frame và mapping biên notch/cut

Ngày: 2026-09-25
Trạng thái: Draft để user review.

## 1. Mục tiêu

Biên notch/cut phải giữ được:

- vị trí dọc ống so với các bend;
- vị trí quanh chu vi so với bend plane;
- hình dạng biên OD;
- correspondence từ input feature sang output feature.

Không map notch bằng bảng YBC đã làm tròn. Map bằng `TubeReferenceModel` chưa làm tròn.

## 2. Datum A/B

Mỗi conversion phải có `datumEnd`:

- `A`: đầu bắt đầu chuỗi segment và `s = 0`;
- `B`: đầu cuối và `s = totalLength`;
- chain phải được định hướng A→B trước khi tính YBC và mapping.

Mặc định đề xuất A bằng đầu của ordered pipeline baseline readstep trên lần import đó. UI hiển thị rõ đầu này và yêu cầu xác nhận hướng trước export; user có thể Reverse rồi tính lại. Không quảng bá lựa chọn legacy này là ổn định giữa mọi lần STEP được re-export. Nếu có nhiều chain không phân biệt được thì yêu cầu chọn, không chọn theo face đầu tiên. Test rigid-transform phải ghép tương ứng cùng đầu vật lý A.

### 2.1 Gốc chiều dài khi đầu có cope

- Với đầu bị cắt, không giả định tồn tại mặt đầu phẳng hoặc biết chiều dài stock trước trim.
- Giữ endpoint tham chiếu chưa làm tròn do adapter readstep cung cấp để bảo toàn baseline; mặt phẳng qua endpoint này, vuông góc tangent đoạn đầu, là datum dọc `s=0`.
- Ghi `endReferenceMethod` (vòng tròn thật, virtual extent, miter hoặc fallback), vị trí plane và provenance trong report; kiểm tra endpoint không mất đoạn nào của parent tube.
- Map biên OD có thể sinh `s` ngoài miền endpoint legacy, **kể cả `s < 0`**. Không clamp âm thầm. Tính `sOdMin/sOdMax` và ghi vào report.

#### Overhang hợp lệ không phải `DatumMismatch`

Datum dọc đặt tại mặt phẳng qua endpoint centerline, nên biên OD của đầu vát **bình thường vượt ra hai phía**. Ví dụ đã tính: ống OD 20 mm, miter 45°, datum tại giao điểm plane–trục → biên OD chạy từ `s = −10` đến `s = +10` mm. Đây là hình học đúng, không phải lỗi.

Do đó:

- Định nghĩa `allowedOverhangMm` cho mỗi đầu, suy từ hình học đầu ống: với mặt phẳng cắt nghiêng góc `alpha` so với mặt vuông trục, overhang lý thuyết là `R_OD * tan(alpha)`. Với cope do ống khác giao, dùng extent thực của biên đã nhận diện.
- `sOdMin < 0` hoặc `sOdMax > nominalLength` **trong** `allowedOverhangMm` cộng tolerance là hợp lệ. Ghi `endOverhangMm` cho từng đầu, không phát cảnh báo lỗi.
- Chỉ trả `DatumMismatch` khi vượt `allowedOverhangMm`, hoặc khi endpoint reference không giải thích được bằng hình học đầu ống. Không dùng riêng việc `s` âm làm điều kiện chặn.

#### `frameAt` phải nhận `s` ngoài `[0, totalLength]`

`DevelopedCenterline::frameAt` hiện trả `nullopt` khi `s < -tol` hoặc `s > totalLength + tol` (`DevelopedCenterline.cpp:238-241`); `pointAt` cũng vậy (`:222-225`). Với overhang ở trên, **điểm biên đầu vát không map được bằng code hiện tại** — nó bị loại thành mapping failure thay vì được đặt đúng chỗ.

Bắt buộc: mở rộng `frameAt`/`pointAt` để ngoại suy tuyến tính theo tangent của segment đầu/cuối trong miền `allowedOverhangMm`, hoặc đặt datum tại biên ngoài cùng của envelope OD thay vì endpoint centerline. Chọn phương án nào phải ghi rõ và áp thống nhất cho cả YBC và laser. Ngoài miền cho phép thì vẫn trả `nullopt` và tính là unresolved.
- Nếu cần chuyển origin của laser một lượng `laserOriginShiftMm`, lưu transform rõ ràng: `xLaser = sReference - sOdMin`. Vùng bend, marker và điểm feature phải chịu cùng phép dịch; YBC vẫn giữ datum reference và report chứa quan hệ giữa hai origin. Không sửa `Y` đầu để che khác biệt.
- Extent này là envelope hình học của biên sau trim, không phải clamp allowance hay stock length công nghệ. Khoản dư gá/kerf nằm ngoài MVP.

Không dùng world bounding box hoặc điểm farthest Euclidean để thay thế datum dọc trục. Không để frame offset preview làm thay đổi origin export.

## 3. Angular datum

Reference frame dùng chung cho YBC và laser:

```cpp
struct TubeDatum {
    int datumEndIndex;
    gp_Pnt origin;
    gp_Dir feedDirection;
    gp_Dir angularZero;
    gp_Dir angularPositive;
    QString angularZeroSource;
};
```

Đối với bent tube MVP, `angularZeroSource = firstBendExtrados`. Nếu không tìm được bend có hướng duy nhất, không tự lấy cut bất đối xứng hay global Y để giả làm bend datum. Ống không bend vẫn có thể giữ đường legacy riêng với datum explicit/arbitrary được gắn nhãn, không trộn vào acceptance bent tube.

Đặt `P1` là tangent point vào bend đầu, `O1` là tâm cung:

```text
t0 = tangent centerline theo A→B tại P1
e1 = normalize(P1 - O1)          (extrados tại đầu bend)
b1 = normalize(t0 × e1)
(theta = 0) ↔ e1
(theta > 0) theo quy tắc tay phải quanh t0
```

Kiểm tra vuông góc và frame tay phải. Trên đoạn line trước bend đầu, transport `e1,b1` về A mà không xoay. Output canonical có tangent +X, angular zero +Y, chiều theta dương về +Z.

Frame hình học nội bộ dùng convention trên. **Không ép C legacy dùng cùng dấu bằng cách sửa số của readstep.** Adapter lưu quy tắc chuyển giữa orientation/frame hình học và `CToNext` đã shift của readstep; quy tắc được khóa bằng golden tests. Nếu chưa chứng minh tương thích thì paired output không đủ điều kiện export.

Với mỗi bend k, lưu start/end frame và hướng extrados `e_k`, rồi tính góc của `e_k` trong frame được transport tới đó. Với cut giữa hai bend, lưu đoạn chứa cut và offset góc so với cả bend trước/sau sau khi đưa các hướng đó về cùng frame. Không đo bằng world angle của hai vector ở hai đoạn khác nhau. Không reset theta tại mỗi bend và không dùng riêng `theta = sum(C)` làm nguồn chuẩn.

Geometry reference không xác định cách gá vật lý trên máy: report datum là bắt buộc, C0/clamp orientation và witness mark công nghệ được giải quyết ở adapter máy hoặc phase sau.

## 4. Frame liên tục

Mỗi segment có frame start/end:

```cpp
struct TubeFrame {
    gp_Pnt origin;
    gp_Dir tangent;
    gp_Dir normal;
    gp_Dir binormal;
};
```

- đoạn line: giữ frame qua segment;
- đoạn circular arc: transport frame theo signed sweep quanh arc normal;
- junction: kiểm tra tangent continuity;
- nếu frame không xác định hoặc bị đảo dấu do STEP axis orientation, canonicalize bằng geometry của arc và datum, không tin raw sign của surface axis.

## 5. Material coordinate

Mỗi điểm biên OD được biểu diễn:

```cpp
struct MaterialPoint {
    double sMm;
    double thetaRad;
    double radiusMm;
    int sourceFaceIndex;
    int sourceEdgeIndex;
};
```

Từ point `p` trên source OD:

```text
s     = centerline coordinate theo segment chứa p
v     = p - frame(s).origin
theta = atan2(v·frame(s).binormal, v·frame(s).normal)
r     = sqrt((v·normal)^2 + (v·binormal)^2)
```

Ưu tiên pcurve trên source face để giữ association: `BRep_Tool::CurveOnSurface` trả đường 2D, lấy point trên surface rồi đổi sang frame chung. Đây không phải API `BRepAdaptor_Surface::Parameter(p)` được nêu nhầm ở bản nháp cũ.

- Cylinder: `u` là góc trong frame local của face, `v` là tọa độ dọc axis local; phải đổi offset/dấu/placement sang đoạn A→B trước khi lấy s/theta.
- Torus: `u` theo major circle, `v` quanh minor circle. Dùng signed sweep và orientation của segment để tính `s = sStart + CLR × deltaAngleAlongTraversal`; theta lấy từ hướng radial của điểm so với transported frame, không gán thẳng local v vào theta toàn tube.
- Duyệt wire theo kết nối và orientation của edge; seam edge có thể có hai pcurve branches. Không dùng thứ tự `TopExp_Explorer` như cam kết wire order.
- Sampling thích nghi phải kiểm soát chord error ở mm trong 3D và material metric `(s, R*theta)`. Không dùng 16/24 điểm cố định làm bảo đảm accuracy, không đóng wire bị đứt bằng đường nối tùy ý.
- Missing pcurve: có thể dựng/project có kiểm soát trên đúng support face, ghi residual và kiểm tra lại với edge 3D. Projection centerline chỉ trong segment đã gắn provenance; không chọn global nearest segment ở hai nhánh ống gần nhau.

Mọi điểm/interval chưa map được phải được giữ trong diagnostics. Không clamp hoặc xóa điểm để làm loop có vẻ hợp lệ. Các phép toán này có tolerance và sampling error, không có cam kết sai số bằng 0.

## 6. Các loại biên cần phân loại

`SourceBoundaryFeature` phải có:

- `id` ổn định trong phiên conversion;
- loại: `startCope`, `endCope`, `closedSideCut`, `startOpenSlot`, `endOpenSlot`, `throughSlot`, `unknown`;
- source face/wire/edge provenance;
- ordered 3D boundary points/curves;
- material points;
- mapping failure count và warning;
- s/theta bounds;
- output status.

Notch đầu do ống khác giao với parent tube không cần biết tên hoặc feature history của ống đối tác. Chỉ cần OD topology trong STEP đủ để xác định đường biên.

## 7. Biên qua nhiều face

Một notch có thể bị chia bởi:

- seam của cylindrical/torus face;
- junction line giữa line và bend;
- nhiều face do STEP export;
- biên mở nối tới đầu ống.

Phải group edge/wire thành một logical feature trước khi dựng output. Không coi mỗi inner wire của mỗi face là một notch độc lập.

Grouping ưu tiên edge adjacency và connected cut region trên OD. Endpoint proximity là candidate, không đủ chứng minh cùng feature. Giữ corner/polygon: tangent không liên tục tại góc cạnh có thể hoàn toàn hợp lệ. Cạnh giữa hai OD patches của cùng support hoặc tại junction không tự động là cut; seam phải được nhận riêng. Với output nhiều panels, artificial panel boundary cũng không được thêm vào laser contour như cut thật.

Logical feature được suy từ topology cuối, không phải lịch sử Cut-Extrude: cut giao nhau có thể thành một vùng thống nhất. Giữ quan hệ nhiều-một/một-nhiều về source edge intervals. Không yêu cầu suy ra cutter/ống đối tác để convert.

Nếu grouping có hai cách hợp lý, conversion = `ambiguous`, yêu cầu diagnostic thay vì chọn first match.

## 8. Map sang ống thẳng

Mặt ngoài straight đặt dọc trục `X`:

```text
xReference = s
xLaser = s - sOdMin
yLaser = R_OD * cos(theta)
zLaser = R_OD * sin(theta)
```

MVP dùng `R_OD` đã nhận diện, không bán kính lượng tử hóa trong nhóm candidate. `r` đo trên source dùng kiểm tra residual trước khi chiếu về R_OD. `s` đọc từ centerline reference; nominalLength của centerline và `sOdMax-sOdMin` của envelope laser được report riêng, kèm offset. Ở trường hợp aligned thì sOdMin=0. Chưa áp compensation vật liệu.

Nếu có calibration sau này, thêm mapping:

```text
s_mat = MaterialLengthMap(s_geom, bendIndex, calibration)
```

Không thay đổi `theta` nominal trừ khi có model/measurement ovalization.

## 9. Cut nằm trong bend

MVP phải phân loại riêng:

- cut chỉ trên line: nominal map trực tiếp;
- cut chạm junction: map với frame segment tương ứng và preserve full boundary;
- cut nằm trên torus/bend: cho phép nếu source boundary map được, nhưng report `bendOverlap=true` và `nominalOnly=true`;
- cut bị biến dạng vật liệu thực tế: không claim đã compensation.

Nếu boundary torus không thể map đầy đủ, không xuất một đường biên đã cắt cụt như kết quả hoàn chỉnh.

## 10. Invariants

Conversion phải kiểm tra:

- `sStart/sEnd` tăng theo **centerline A→B**, không theo thứ tự điểm trên contour. Trên notch hoặc loop kín, s và theta có thể tăng rồi giảm; không sort contour theo s.
- Radius gần OD; junction mapping từ hai face phải trùng s/theta modulo 2pi trong tolerance.
- Theta unwrap liên tục qua seam. Full-wrap end cope có winding khác 0; chỉ đóng loop modulo chu kỳ, không ép theta cuối bằng theta đầu rồi tạo chord sai.
- Kiểm tra hai chiều source→output và output→source trên curve/edge intervals; point count chỉ là diagnostic, không chứng minh coverage.
- Mọi edge liên quan OD được phân loại: material boundary, internal junction, periodic seam hoặc unresolved. Unresolved chặn completeness kể cả trước khi tạo logical feature.
- Feature có `mapped`, `partial`, `unsupported` hoặc `ambiguous`; report giữ các interval chưa xử lý.

## 11. Tham chiếu code hiện tại

- Frame/mapping hiện tại: `src/core/export/DevelopedCenterline.*`, `TubeMaterialMapper.*`.
- Current source loops: `src/core/import/step/StepTubeBRepAnalyzer.cpp`.
- Current output material paths: `src/core/import/step/StepOnlyTubeUnfolder.cpp`.
- SolidWorks `explicitNotchLoops` chỉ là legacy/test input, không phải production contract.
