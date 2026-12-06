# Spec 02 — Kiến trúc và tích hợp readstep

Ngày: 2026-09-25
Trạng thái: Draft để user review.

## 1. Nguyên tắc

`readstep` đã được user kiểm chứng cho mục đích STEP → centerline → YBC. Không viết lại thuật toán YBC trong MVP nếu không cần thiết. Tuy nhiên, không gọi `readstep.exe` như production subprocess vì executable ghi output cố định vào AppData và bảng YBC đã làm tròn không đủ cho mapping biên laser.

Đề xuất tích hợp chọn lọc:

```text
STEP importer
    ↓
Tube recognition adapter
    ↓
TubeReferenceModel chung
    ├── centerline segments + bend planes + datum
    ├── YBC rows theo readstep baseline
    └── OD face/edge provenance + source boundary loops
            ├── YBC exporter
            └── OD boundary mapper → straight analytic surface
```

## 2. Vai trò của readstep

Từ `C:/Users/brand/source/repos/readstep/readstep/readstep.cpp`, tham khảo và port có kiểm soát:

- phân loại cylinder/torus và các dạng surface liên quan;
- lấy geometry torus: center, major radius/CLR, minor radius/tube radius, axis;
- xử lý cope/miter để tìm endpoint centerline khi vòng tròn cuối bị cắt;
- sắp xếp các segment thành chuỗi;
- tính Y, B, C, Larc, Radius theo convention đã kiểm chứng.

Phần notch/cut không thuộc trách nhiệm gốc của readstep. TubeCAD phải giữ STEP source topology và xây phần mapping OD riêng.

### 2.1 Baseline được khóa theo source

Source console được cung cấp là reference chính. SHA-256 khảo sát ngày 2026-09-25:
`a7b87e78cbe28082b3ffba3e7e76c663574e0651bc3c112a8e5e81b2a64532b5`.

Đây là fingerprint source đang có, không phải bằng chứng đã chạy executable tương ứng. Trước port phải lưu reference input/output và metadata phiên bản cho bộ golden fixtures. Bản GUI chỉ cung cấp mẫu tổ chức module; không trộn thuật toán từ GUI vào baseline console mà không có comparison và phê duyệt thay đổi.

Adapter được tách I/O, logging, kiểu trả về và thu thêm dữ liệu geometry trước khi làm tròn. Phải giữ thứ tự, giá trị và quy ước bảng YBC ở chế độ tương thích. Validation mới có thể từ chối một trường hợp không chắc chắn; không được tự sửa số YBC rồi vẫn gắn nhãn tương thích.

### 2.2 Ranh giới module

| Thành phần đề xuất | Trách nhiệm |
|---|---|
| `ReadstepRecognitionAdapter` | Nhận `TopoDS_Shape`, lấy geometry/ordered pipeline và dữ liệu YBC legacy; không đọc/ghi AppData |
| `TubeReferenceAssembler` | Gom face thành đoạn vật lý, xác nhận chain đầy đủ, gắn datum và provenance |
| `OdBoundaryExtractor` | Thu topology biên OD thật, loại seam và cạnh chia mặt nội bộ |
| `OdBoundaryMapper` | Chuyển biên sang `(s, theta)` qua frame chung |
| `StraightSurfaceService` | Dựng/validate OD shape trong bộ nhớ; không làm I/O export |
| `YbcCompatibilityExporter` | Giữ serialization/convention reference, làm tròn ở ranh giới export |
| `TubeConversionSession` | Sở hữu source/reference/result và revision cho viewer |

Các tên là đề xuất thiết kế. Dùng module hiện có nếu cùng trách nhiệm; không copy project bên ngoài hoặc thay đổi API SolidWorks cũ ngoài phạm vi cần thiết.

## 3. Baseline YBC

Quy ước baseline:

- `Y`: feed length của đoạn thẳng trước bend theo readstep;
- `B`: bend angle, độ;
- `C`: plane rotation tới bend kế tiếp theo readstep, sau bước shift C;
- `Larc`: `CLR * B(rad)`;
- `Radius`: CLR.

Code hiện tại của readstep tính dữ liệu nội bộ rồi shift `C[i] = C[i+1]`, hàng cuối `C = 0`. Spec không được đổi convention này trong adapter tương thích.

Mô hình nội bộ phải giữ dữ liệu chưa làm tròn:

```cpp
struct BendGeometry {
    int index;
    double feedBeforeMm;
    double bendAngleRad;
    double planeRotationToNextRad;
    double clrMm;
    double arcLengthMm;
    gp_Pnt center;
    gp_Dir planeNormal;
};
```

`YBCRow` chỉ là output adapter. Không sử dụng số đã làm tròn trong `YBCRow` để đặt biên laser.

## 4. TubeReferenceModel

Đây là contract trung tâm cần thêm hoặc tương đương trong TubeCAD:

```cpp
struct TubeReferenceModel {
    TopoDS_Shape sourceShape;
    QString sourcePath;
    QString units;

    std::vector<ReferenceSegment> orderedSegments;
    std::vector<ReferenceBend> bends;
    TubeDatum datum;

    double outerRadiusMm;
    double nominalLengthMm;

    std::vector<SourceOdFace> odFaces;
    std::vector<SourceBoundaryFeature> boundaryFeatures;
    YbcResult ybc;
    ReferenceDiagnostics diagnostics;
};
```

Các tên trên là contract đề xuất, chưa phải tên bắt buộc của implementation. Bắt buộc về ngữ nghĩa:

- source shape giữ bất biến;
- segment có thứ tự A→B;
- mỗi segment có source face IDs/handles và geometry chính xác;
- bend có plane normal, center, CLR, signed sweep và range `sStart/sEnd`;
- biên OD có provenance về face/edge/wire và parameter interval gốc; chỉ số là ID trong phiên, không là stable reference xuyên lần import;
- `ReferenceSegment` giữ start/end, tangent, support, signed sweep, range `s` và đầy đủ source face placements; `SourceOdFace` giữ biến đổi UV→frame chung;
- source handle phải sống lâu hơn preview/result. Tessellation/repair dùng bản sao không chia sẻ dữ liệu mutable với source, vì `TopoDS_Shape` copy thông thường có thể share nội bộ;
- YBC và laser path đọc cùng datum;
- diagnostics giữ unresolved/ambiguous items.

## 5. Nhận diện centerline

### 5.1 Candidate faces

Thu thập face candidate theo:

- surface type;
- radius/minor radius;
- axis/placement;
- area và extent;
- adjacency tới các face cùng OD;
- quan hệ topology tại junction.

Không chọn OD chỉ bằng bán kính. Cutter cylinder, flange và ID có thể cùng hoặc gần bán kính.

### 5.2 Segment graph

Trước tiên gom các face cùng support geometry thành đoạn vật lý, giữ đủ danh sách source faces; không coi OD/ID, seam hoặc nhiều face chia nhỏ là các đoạn nối tiếp khác nhau. Node của graph là **đoạn vật lý** (không phải một face). Support trùng nhưng khoảng tham số rời nhau chỉ được nối khi có bằng chứng cùng parent tube và không che mất đoạn bị thiếu. Cạnh nối chỉ hợp lệ khi:

- endpoint/virtual endpoint gần nhau trong named tolerance;
- tangent của hai segment liên tục trong angular tolerance;
- radius/minor radius tương thích với OD;
- topology/face adjacency không mâu thuẫn.

Tìm một path duy nhất bao phủ toàn bộ parent tube. Nếu có nhiều path, report ambiguity và không xuất. Tolerance rộng của readstep chỉ dùng tìm candidate; kiểm tra cuối theo profile ở Spec 04. Mọi merge/reorder phải có mapping tới segment baseline. Nếu validator và pipeline legacy mâu thuẫn, giữ diagnostic và khóa paired export; không âm thầm chọn một chain cho YBC và một chain khác cho laser.

### 5.3 Cope endpoint

Có thể tham khảo virtual circle của readstep để tìm centerline endpoint khi cope làm mất vòng tròn đầu. Endpoint ảo chỉ dùng cho centerline/YBC; không được coi nó là biên notch laser.

### 5.4 BSpline/revolution

- `SurfaceOfRevolution`/`SurfaceOfExtrusion` chỉ được nhận khi geometry và topology chứng minh chúng tương đương tube line/arc cần thiết.
- BSpline surface không tự động được coi là freeform hoặc circular bend.
- Nếu không fit/validate được line/arc trong tolerance, chuyển trạng thái unsupported thay vì ép vào YBC discrete.

## 6. Tích hợp với TubeCAD hiện tại

Có thể tái sử dụng:

- `StepBRepImporter` cho STEP read/validation;
- `DevelopedCenterline` sau khi nhận được ordered line/arc segments;
- `TubeMaterialMapper` sau khi reference frame/datum hoàn chỉnh;
- `OuterSurfaceCutTopology` và `OuterSurfaceCamSafeCylinderBuilder` cho OD output;
- `StraightTubeStepWriter` cho export.

Cần thay đổi hoặc bổ sung:

- analyzer hiện tại chỉ chọn cylindrical group và dùng `vMax-vMin`; chưa tạo bent chain;
- `StepTubeAnalysisReport` cần chứa segments, bends, datum và feature provenance;
- `StepOnlyUnfoldResult` cần trả shape trong bộ nhớ cùng report, không chỉ path;
- YBC result phải gắn vào cùng reference model;
- export status phải phân biệt đầy đủ/incomplete/unsupported.

## 7. Không làm trong bước tích hợp đầu tiên

- Không copy toàn bộ `readstep.cpp` nguyên khối vào TubeCAD.
- Không gọi executable và đọc JSON AppData.
- Không làm thay đổi baseline YBC đã được user xác nhận.
- Không dùng `TubeBuilder::calculateLRA()` hiện tại làm nguồn thay thế cho readstep baseline nếu chưa chứng minh cùng convention.
- Không để SolidWorks payload types lọt vào STEP-only production model.
