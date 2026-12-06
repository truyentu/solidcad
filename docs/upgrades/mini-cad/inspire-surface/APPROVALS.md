# Design approval registry — Surface / Sub-D & Scan Retopo (`INS-SF-01..04`)

> **Trạng thái hiện tại: `B01 FROZEN & VERIFIED` (`4/4` active baselines — User phê duyệt `"duyệt"` ngày `2026-12-05`, ghi `DEC-SC-038`).**
>
> - **Mốc kỹ thuật tiên quyết:** Spike Headless `P5` (`[P5-SPIKE-GATE]`, `Q5`) đã **PASS 100%** ngày `2026-12-05` (`SurfaceTrimSplitP5Test` CTest `#137`, `23/23` ca đối kháng `[P5-5]`, `7/7` file `.step` mở kiểm chứng sạch trên SolidWorks) và 4 phát hiện thực nghiệm đã tích hợp đầy đủ vào `INS-SF-04/F03..F04`.
> - **Trang duyệt đóng băng (Read-Only `B01`):** [`views/INS-SF-01-approved.html`](views/INS-SF-01-approved.html) · [`views/INS-SF-02-approved.html`](views/INS-SF-02-approved.html) · [`views/INS-SF-03-approved.html`](views/INS-SF-03-approved.html) · [`views/INS-SF-04-approved.html`](views/INS-SF-04-approved.html)
> - **Bản xem duyệt đồng hành & Chỉ mục (`0` pending):** [`drafts/REVIEW_SURFACE_SUBD.html`](drafts/REVIEW_SURFACE_SUBD.html) · [`drafts/INDEX.html`](drafts/INDEX.html)
> - **4 gói `B01` đã đóng băng (`25/25` Function IDs, `8/8` màn hình Dual-Theme `1366×768`, nguồn `R100..R104`, `implementation_verified: false`):**
>   - `INS-SF-01` `B01` (`F01..F06`, `DEC-INS-SF-01-B01`): [`approved/INS-SF-01/B01/BASELINE.json`](approved/INS-SF-01/B01/BASELINE.json)
>   - `INS-SF-02` `B01` (`F01..F08`, `DEC-INS-SF-02-B01`): [`approved/INS-SF-02/B01/BASELINE.json`](approved/INS-SF-02/B01/BASELINE.json)
>   - `INS-SF-03` `B01` (`F01..F04`, `DEC-INS-SF-03-B01`): [`approved/INS-SF-03/B01/BASELINE.json`](approved/INS-SF-03/B01/BASELINE.json)
>   - `INS-SF-04` `B01` (`F01..F07`, `DEC-INS-SF-04-B01`): [`approved/INS-SF-04/B01/BASELINE.json`](approved/INS-SF-04/B01/BASELINE.json)
>
> This file selects active design baselines. Design approval is separate from implementation verification and hardware authorization.

<!-- INSPIRE_MANAGED_START -->
| Screen | Active baseline | Layout | Functions | Data | Navigation |
| --- | --- | --- | --- | --- | --- |
| INS-SF-01 | B01 | APPROVED | APPROVED | APPROVED | APPROVED |
| INS-SF-02 | B01 | APPROVED | APPROVED | APPROVED | APPROVED |
| INS-SF-03 | B01 | APPROVED | APPROVED | APPROVED | APPROVED |
| INS-SF-04 | B01 | APPROVED | APPROVED | APPROVED | APPROVED |

<!-- INSPIRE_REGISTRY -->
```json
{
  "schema_version": "inspire-1",
  "authority": "APPROVALS.md",
  "screens": [
    {
      "screen_id": "INS-SF-01",
      "statuses": {
        "layout": "APPROVED",
        "functions": "APPROVED",
        "data": "APPROVED",
        "navigation": "APPROVED",
        "children": "NOT_REVIEWED",
        "acceptance": "APPROVED"
      },
      "active": {
        "baseline_id": "B01",
        "path": "approved/INS-SF-01/B01/BASELINE.json",
        "sha256": "22a2997efb1eaa952648f654ab02791d70b2c63a0f74ec945db90ed1f15bc09b"
      },
      "history": []
    },
    {
      "screen_id": "INS-SF-02",
      "statuses": {
        "layout": "APPROVED",
        "functions": "APPROVED",
        "data": "APPROVED",
        "navigation": "APPROVED",
        "children": "NOT_REVIEWED",
        "acceptance": "APPROVED"
      },
      "active": {
        "baseline_id": "B01",
        "path": "approved/INS-SF-02/B01/BASELINE.json",
        "sha256": "3e70bd98c55646f784f51e1c4c325c0179913987c34d5f5cc4010d7516f5713b"
      },
      "history": []
    },
    {
      "screen_id": "INS-SF-03",
      "statuses": {
        "layout": "APPROVED",
        "functions": "APPROVED",
        "data": "APPROVED",
        "navigation": "APPROVED",
        "children": "NOT_REVIEWED",
        "acceptance": "APPROVED"
      },
      "active": {
        "baseline_id": "B01",
        "path": "approved/INS-SF-03/B01/BASELINE.json",
        "sha256": "2fdf41ff23e16be1ace3f7c3904b4731a2ef2f41694491431ff5ef3ebb776ea6"
      },
      "history": []
    },
    {
      "screen_id": "INS-SF-04",
      "statuses": {
        "layout": "APPROVED",
        "functions": "APPROVED",
        "data": "APPROVED",
        "navigation": "APPROVED",
        "children": "NOT_REVIEWED",
        "acceptance": "APPROVED"
      },
      "active": {
        "baseline_id": "B01",
        "path": "approved/INS-SF-04/B01/BASELINE.json",
        "sha256": "a309fc3b320bb8a688bf23152e68708f58b625df1ee04e2c06aac5da7b8a070f"
      },
      "history": []
    }
  ]
}
```
<!-- INSPIRE_MANAGED_END -->
