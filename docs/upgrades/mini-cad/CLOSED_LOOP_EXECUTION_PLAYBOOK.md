# TubeCAD Closed-Loop Continuous Execution Playbook (12 Batches)

- **Ngày lập:** 2026-11-24
- **Ủy quyền áp dụng:** `DEC-SC-024` (User chốt chạy tự động liên hoàn Phase 0 `Lô 1 → Lô 4` bằng **Subagent-Driven Development [Gemini 4 Neon XHigh]** + **Windows Computer Use (`brand-windows-desktop`)**).
- **Trạng thái máy đọc:** [BATCH_QUEUE.json](BATCH_QUEUE.json)
- **Trạng thái con người đọc:** [UPGRADE_STATUS.md](UPGRADE_STATUS.md)

---

## 1. Quy Tắc Bất Biến Cho Mọi Lô Thực Thi

1. **Model bắt buộc:** Coordinator và toàn bộ subagents (`brand-implementer`, `brand-spec-reviewer`, `brand-code-reviewer`) chạy với `Model: "inherit"` (**Gemini 4 Neon XHigh**).
2. **Tách ngữ cảnh sạch theo Atomic Task:** Mỗi Atomic Task (`1–4` file, `≤ 550` dòng `.cpp`, `≤ 220` dòng `.h`) giao cho 1 fresh `brand-implementer` kèm đúng đoạn Spec + danh sách file sở hữu + bài test `RED → GREEN`. Không chạy 2 implementer song song trên cùng file.
3. **Cổng kiểm chứng 3 lớp sau mỗi Atomic Task:**
   - **Lớp 1 (Build & CTest):** Native x64 CMake (`C:/Program Files/CMake/bin/cmake.exe`), Release build tại `out/vscode-build`, targeted test + full `ctest --test-dir out/vscode-build -C Release --output-on-failure` (bao gồm **`ArchitectureGuardrailsTest`**).
   - **Lớp 2 (Two-Stage Review — Neon XHigh):** `brand-spec-reviewer` (đúng Spec/Toán/Acceptance?) → `brand-code-reviewer` (C++17/OCCT/VTK safety, không phình nợ, không dead stub?).
   - **Lớp 3 (Checkpoint tức thì):** Cập nhật `BATCH_QUEUE.json` ngay sau mỗi task xong để phục hồi chính xác nếu server restart.
4. **Vòng Khép Kín Windows Computer Use (`brand-windows-desktop`) cuối mỗi Lô có GUI:**
   - Chỉ kích hoạt ở các Lô có thay đổi UI/3D thật (Phase 0: **Lô 2, Lô 3, Lô 4**).
   - Quy trình bắt buộc: `ControlStatus` → `App(mode="launch_executable", executable="C:/Users/PC/Documents/stl_CAD/out/vscode-build/bin/Release/TubeCAD.exe", cwd="C:/Users/PC/Documents/stl_CAD/out/vscode-build/bin/Release")` → `Screenshot(save_path="C:/Users/PC/Documents/stl_CAD/debug_output/batch-XX/...")` → **mở/xem trực tiếp ảnh trả về** → thao tác `Click`/`Type`/`Snapshot` theo kịch bản Lô → đóng app sạch → `ControlStatus(release=true)`.
   - Nếu ảnh/thao tác phát hiện lỗi UI/render/crash → quay lại `brand-implementer` sửa → rebuild → chạy lại Computer Use xác nhận.
5. **Cầu Dao Ngắt An Toàn (`Circuit Breakers`):**
   - Tối đa **`3`** vòng tự sửa cho 1 Atomic Task.
   - Tối đa **`2`** vòng tự sửa GUI Computer Use cho 1 Lô.
   - Nếu gặp `USER_CONTROL` / `CONTROL_DENIED` hoặc vượt trần retry → dừng sạch, gọi `ControlStatus(release=true)`, lưu đầy đủ bằng chứng vào `debug_output/batch-XX/`, ghi rõ điểm dừng vào `BATCH_QUEUE.json` + `UPGRADE_STATUS.md` + `WORK_LOG.md` và báo user.
6. **Just-In-Time Batch Planning:** Khi đóng xanh Lô `N`, Coordinator lập ngay `plans/batch-(N+1)-*.md` dựa trên mã nguồn thực tế sau Lô `N`, rồi tự động sang chạy Lô `N+1` trong phạm vi đã được user ủy quyền (`Phase 0: Batch 1 → Batch 4`).
7. **Bảo vệ mã nguồn:** Tuyệt đối không xóa file người dùng, không `git reset --hard`, không `git clean`, không tự `commit/push`, không sửa Private SDK.

---

## 2. Bản Đồ 12 Lô Thực Thi (`Batch 1 → Batch 12`)

| Batch | Phase | Milestones | Computer Use Gate | Phạm vi ủy quyền hiện hành |
|---|---|---|---|---|
| **Batch 01** | `P0` | `M0-01` + `M0-02` | Không (CMake Core + Command/Selection) | **AUTHORIZED (`DEC-SC-024`)** |
| **Batch 02** | `P0` | `M0-03` | **GUI #1:** Fusion 360 5-Zone (`Photo Booth`/`Dark Sky`) | **AUTHORIZED (`DEC-SC-024`)** |
| **Batch 03** | `P0` | `M0-04` + `M0-05` | **GUI #2:** `PG1_aligned.stl` LOD + HUD + 4 Solid Dialogs | **AUTHORIZED (`DEC-SC-024`)** |
| **Batch 04** | `P0` | `M0-06` | **GUI #3 (Exit G0):** Save/Reopen `.tcproj` + Export STEP | **AUTHORIZED (`DEC-SC-024`)** |
| **Batch 05** | `P1` | `M1-01`..`M1-03` | **GUI #4:** Import BBox, Crop Box, 3-2-1 | Chờ chốt sau Gate G0 |
| **Batch 06** | `P1` | `M1-04`..`M1-06` | **GUI #5 (Exit G1):** Stud/Plane Fit + Live Slice | Chờ chốt sau Gate G0 |
| **Batch 07** | `P2` | `M2-01`..`M2-03` | **GUI #6 (Exit G2A):** Sketch 3D + Smart Fit STL | Chờ chốt sau Gate G1 |
| **Batch 08** | `P3` | `M3-01`..`M3-03` | **GUI #7:** `Up-to-STL` + Wrench Clearance + Fillet | Chờ chốt sau Gate G2A |
| **Batch 09** | `P3` | `M3-04`..`M3-05` | **GUI #8 (Exit W1):** Split Body + STEP/DXF 1:1 | Chờ chốt sau Gate G2A |
| **Batch 10** | `P4` | `M4-01`..`M4-03` | **GUI #9:** `2-Click Notch ID/OD` + `Auto-Notch All` | Chờ chốt sau Workflow W1 |
| **Batch 11** | `P4` | `M4-04`..`M4-05` | **GUI #10 (Exit W2):** TIG Clearance + `MainWindow < 400` | Chờ chốt sau Workflow W1 |
| **Batch 12** | `P5` | `M5-01`..`M5-04` | **GUI #11 (Exit CAM):** `ITubeUnfoldAdapter` + `.tcjob` | Chờ project trải ống ngoài |
