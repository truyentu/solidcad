# Interactive Tube Fitting - Implementation Plan

## Tổng quan

**Mục tiêu:** Cho phép user click điểm trên bề mặt STL, tự động convert sang centerline point, hiển thị preview tube và cho phép drag điểm để fit với STL gốc.

**Workflow:**
```
Load STL → Set Diameter → Click Surface Points → Auto Offset to Centerline
→ Show Preview (Points + Line + Tube) → Drag to Adjust → Build Final Tube
```

---

## Phase 1: Tube Preview Manager

### 1.1 Tạo class TubePreviewManager

**File:** `src/viewer/TubePreviewManager.h`

```cpp
class TubePreviewManager : public QObject {
    Q_OBJECT
public:
    explicit TubePreviewManager(vtkRenderer* renderer, QObject* parent = nullptr);
    ~TubePreviewManager();

    // Point management
    void addPoint(double x, double y, double z);
    void updatePoint(int index, double x, double y, double z);
    void removePoint(int index);
    void clearPoints();
    int pointCount() const;

    // Configuration
    void setTubeRadius(double radius);
    void setPointSize(double size);
    void setSelectedPointIndex(int index);

    // Visibility
    void setVisible(bool visible);
    void setTubePreviewVisible(bool visible);
    void setCenterlineVisible(bool visible);
    void setPointsVisible(bool visible);

    // Update visualization
    void updateVisualization();

signals:
    void pointMoved(int index, double x, double y, double z);
    void pointSelected(int index);

private:
    void createActors();
    void updatePointsActor();
    void updateCenterlineActor();
    void updateTubeActor();

    vtkRenderer* m_renderer;

    // Data
    vtkSmartPointer<vtkPoints> m_points;
    double m_tubeRadius;
    int m_selectedIndex;

    // Actors
    vtkSmartPointer<vtkActor> m_pointsActor;      // PI points as spheres
    vtkSmartPointer<vtkActor> m_centerlineActor;  // Polyline connecting points
    vtkSmartPointer<vtkActor> m_tubeActor;        // Tube preview (transparent)

    // Filters (keep reference for updates)
    vtkSmartPointer<vtkGlyph3D> m_pointsGlyph;
    vtkSmartPointer<vtkTubeFilter> m_tubeFilter;
    vtkSmartPointer<vtkPolyData> m_centerlinePolyData;
};
```

### 1.2 Tasks

| Task | Mô tả | File |
|------|-------|------|
| 1.1.1 | Tạo TubePreviewManager.h | src/viewer/TubePreviewManager.h |
| 1.1.2 | Implement constructor, destructor | src/viewer/TubePreviewManager.cpp |
| 1.1.3 | Implement point management (add/update/remove/clear) | src/viewer/TubePreviewManager.cpp |
| 1.1.4 | Implement updatePointsActor() với vtkGlyph3D | src/viewer/TubePreviewManager.cpp |
| 1.1.5 | Implement updateCenterlineActor() với vtkPolyLine | src/viewer/TubePreviewManager.cpp |
| 1.1.6 | Implement updateTubeActor() với vtkTubeFilter | src/viewer/TubePreviewManager.cpp |
| 1.1.7 | Update CMakeLists.txt | CMakeLists.txt |

---

## Phase 2: Surface Point → Centerline Offset

### 2.1 Công thức offset

Khi user click điểm P trên bề mặt với normal N:
```
CenterlinePoint = P - N * (diameter / 2)
```

**Lưu ý:** Normal phải hướng ra ngoài (outward). Nếu hướng vào trong, cần đảo dấu.

### 2.2 Sửa signal pointPicked

Hiện tại `pointPicked(x, y, z)` chỉ trả về position. Cần thêm normal.

**Option A:** Thêm signal mới `surfacePointPicked(x, y, z, nx, ny, nz)`

**Option B:** Sửa CustomInteractorStyle để tự tính centerline point

**Chọn Option B** - đơn giản hơn, logic offset nằm trong interactor.

### 2.3 Tasks

| Task | Mô tả | File |
|------|-------|------|
| 2.1.1 | Thêm m_tubeDiameter vào CustomInteractorStyle | CustomInteractorStyle.h |
| 2.1.2 | Thêm SetTubeDiameter(double) | CustomInteractorStyle.h/cpp |
| 2.1.3 | Sửa OnLeftButtonDown() để offset point theo normal | CustomInteractorStyle.cpp |
| 2.1.4 | Connect diameter spinbox → SetTubeDiameter | MainWindow.cpp |

### 2.4 Code snippet

```cpp
// Trong CustomInteractorStyle::OnLeftButtonDown()
void CustomInteractorStyle::OnLeftButtonDown() {
    // ... existing picking code ...

    if (m_pickingEnabled && picked) {
        double* pickPos = picker->GetPickPosition();

        // Get normal at picked point
        vtkDataArray* normals = pickedData->GetPointData()->GetNormals();
        if (normals && m_tubeDiameter > 0) {
            vtkIdType closestPointId = pickedData->FindPoint(pickPos);
            double normal[3];
            normals->GetTuple(closestPointId, normal);

            // Offset to centerline
            double radius = m_tubeDiameter / 2.0;
            double centerlinePoint[3] = {
                pickPos[0] - normal[0] * radius,
                pickPos[1] - normal[1] * radius,
                pickPos[2] - normal[2] * radius
            };

            emit pointPicked(centerlinePoint[0], centerlinePoint[1], centerlinePoint[2]);
        } else {
            emit pointPicked(pickPos[0], pickPos[1], pickPos[2]);
        }
    }
}
```

---

## Phase 3: Tích hợp vào VTKViewerWidget

### 3.1 Thêm TubePreviewManager

```cpp
// VTKViewerWidget.h
class VTKViewerWidget : public QVTKOpenGLNativeWidget {
    // ...
public:
    void setTubeDiameter(double diameter);
    TubePreviewManager* tubePreview() { return m_tubePreview; }

private:
    TubePreviewManager* m_tubePreview;
};
```

### 3.2 Tasks

| Task | Mô tả | File |
|------|-------|------|
| 3.1.1 | Thêm TubePreviewManager* vào VTKViewerWidget | VTKViewerWidget.h |
| 3.1.2 | Tạo TubePreviewManager trong constructor | VTKViewerWidget.cpp |
| 3.1.3 | Thêm setTubeDiameter() để forward tới interactor | VTKViewerWidget.cpp |
| 3.1.4 | Connect diameter spinbox change → update preview | MainWindow.cpp |

---

## Phase 4: Tích hợp vào MainWindow

### 4.1 Sửa flow thêm điểm

```cpp
void MainWindow::onAddPIPoint(double x, double y, double z) {
    // Add to TubeBuilder (data model)
    m_tubeBuilder->addNode(x, y, z, m_bendRadiusSpin->value());

    // Add to preview (visualization)
    m_vtkWidget->tubePreview()->addPoint(x, y, z);
    m_vtkWidget->tubePreview()->updateVisualization();

    // Update UI
    updatePIPointList();
}
```

### 4.2 Sync diameter

```cpp
void MainWindow::onDiameterChanged(double value) {
    m_vtkWidget->setTubeDiameter(value);
    m_vtkWidget->tubePreview()->setTubeRadius(value / 2.0);
    m_vtkWidget->tubePreview()->updateVisualization();
}
```

### 4.3 Tasks

| Task | Mô tả | File |
|------|-------|------|
| 4.1.1 | Sửa onAddPIPoint() để add vào preview | MainWindow.cpp |
| 4.1.2 | Sửa onRemovePIPoint() để remove từ preview | MainWindow.cpp |
| 4.1.3 | Sửa onClearPIPoints() để clear preview | MainWindow.cpp |
| 4.1.4 | Connect diameterSpin::valueChanged → update | MainWindow.cpp |
| 4.1.5 | Gọi setTubeDiameter khi load xong STL | MainWindow.cpp |

---

## Phase 5: Interactive Point Dragging

### 5.1 Approach: vtkSplineWidget2

Sử dụng vtkSplineWidget2 vì:
- Một widget cho toàn bộ centerline
- Built-in drag handles
- Smooth interpolation
- Performance tốt

### 5.2 Class InteractiveCenterlineEditor

**File:** `src/viewer/InteractiveCenterlineEditor.h`

```cpp
class InteractiveCenterlineEditor : public QObject {
    Q_OBJECT
public:
    explicit InteractiveCenterlineEditor(vtkRenderWindowInteractor* interactor,
                                          QObject* parent = nullptr);
    ~InteractiveCenterlineEditor();

    // Setup
    void setPoints(const std::vector<std::array<double, 3>>& points);
    void setTubeRadius(double radius);

    // Enable/disable editing
    void setEnabled(bool enabled);
    bool isEnabled() const;

    // Get updated points after editing
    std::vector<std::array<double, 3>> getPoints() const;

signals:
    void pointMoved(int index, double x, double y, double z);
    void editingFinished();

private:
    void setupWidget();
    void onInteraction();

    vtkRenderWindowInteractor* m_interactor;
    vtkSmartPointer<vtkSplineWidget2> m_splineWidget;
    vtkSmartPointer<vtkSplineRepresentation> m_splineRep;
    double m_tubeRadius;
    bool m_enabled;
};
```

### 5.3 Tasks

| Task | Mô tả | File |
|------|-------|------|
| 5.1.1 | Tạo InteractiveCenterlineEditor.h | src/viewer/InteractiveCenterlineEditor.h |
| 5.1.2 | Implement constructor với vtkSplineWidget2 | src/viewer/InteractiveCenterlineEditor.cpp |
| 5.1.3 | Implement setPoints() | src/viewer/InteractiveCenterlineEditor.cpp |
| 5.1.4 | Implement callback cho InteractionEvent | src/viewer/InteractiveCenterlineEditor.cpp |
| 5.1.5 | Implement getPoints() | src/viewer/InteractiveCenterlineEditor.cpp |
| 5.1.6 | Tích hợp vào VTKViewerWidget | VTKViewerWidget.h/cpp |
| 5.1.7 | Thêm toggle "Edit Mode" vào MainWindow | MainWindow.cpp |
| 5.1.8 | Update CMakeLists.txt | CMakeLists.txt |

### 5.4 Callback cho real-time update

```cpp
void InteractiveCenterlineEditor::onInteraction() {
    // Get updated polyline from spline widget
    vtkNew<vtkPolyData> polyData;
    m_splineRep->GetPolyData(polyData);

    // Get handle positions (actual PI points)
    int numHandles = m_splineRep->GetNumberOfHandles();
    for (int i = 0; i < numHandles; i++) {
        double pos[3];
        m_splineRep->GetHandlePosition(i, pos);
        emit pointMoved(i, pos[0], pos[1], pos[2]);
    }
}
```

---

## Phase 6: Sync Data Model và Visualization

### 6.1 Khi drag point

```
SplineWidget::InteractionEvent
  → InteractiveCenterlineEditor::onInteraction()
    → emit pointMoved(index, x, y, z)
      → MainWindow::onPreviewPointMoved(index, x, y, z)
        → TubeBuilder::updateNode(index, x, y, z)
        → TubePreviewManager::updatePoint(index, x, y, z)
        → updatePIPointList()
```

### 6.2 Tasks

| Task | Mô tả | File |
|------|-------|------|
| 6.1.1 | Thêm slot onPreviewPointMoved() vào MainWindow | MainWindow.h/cpp |
| 6.1.2 | Connect InteractiveCenterlineEditor::pointMoved | MainWindow.cpp |
| 6.1.3 | Update TubeBuilder khi point moved | MainWindow.cpp |
| 6.1.4 | Update PI list UI real-time | MainWindow.cpp |

---

## Phase 7: UI Enhancements

### 7.1 Thêm controls

| Control | Mô tả |
|---------|-------|
| Toggle "Edit Mode" | Bật/tắt drag handles |
| Toggle "Show Preview" | Bật/tắt tube preview |
| Opacity slider | Điều chỉnh opacity của preview |
| "Fit to STL" indicator | Hiển thị độ lệch giữa preview và STL |

### 7.2 Tasks

| Task | Mô tả | File |
|------|-------|------|
| 7.1.1 | Thêm Edit Mode toggle (Tools menu + toolbar) | MainWindow.cpp |
| 7.1.2 | Thêm Show Preview checkbox trong Tube Panel | MainWindow.cpp |
| 7.1.3 | Thêm Opacity slider trong Tube Panel | MainWindow.cpp |
| 7.1.4 | Connect các controls với TubePreviewManager | MainWindow.cpp |

---

## Tổng kết Implementation Order

### Sprint 1: Basic Visualization (Phase 1 + 3)
1. TubePreviewManager class
2. Points visualization (spheres)
3. Centerline visualization (polyline)
4. Tube preview (transparent tube)
5. Tích hợp vào VTKViewerWidget

### Sprint 2: Surface → Centerline Offset (Phase 2 + 4)
1. Sửa CustomInteractorStyle để offset theo normal
2. Connect diameter spinbox
3. Sync MainWindow với preview

### Sprint 3: Interactive Editing (Phase 5 + 6)
1. InteractiveCenterlineEditor với vtkSplineWidget2
2. Drag handles
3. Real-time sync với data model

### Sprint 4: Polish (Phase 7)
1. UI controls
2. Opacity slider
3. Edit mode toggle

---

## File Structure sau Implementation

```
src/
├── app/
│   └── MainWindow.h/cpp          (updated)
├── viewer/
│   ├── VTKViewerWidget.h/cpp     (updated)
│   ├── CustomInteractorStyle.h/cpp (updated)
│   ├── TubePreviewManager.h/cpp   (NEW)
│   └── InteractiveCenterlineEditor.h/cpp (NEW)
└── core/
    └── ...
```

---

## Dependencies

Không cần thêm dependencies mới. Tất cả đều dùng VTK có sẵn:
- vtkGlyph3D
- vtkSphereSource
- vtkPolyLine
- vtkTubeFilter
- vtkSplineWidget2
- vtkSplineRepresentation

---

## Testing Checklist

- [ ] Load STL → hiển thị mesh
- [ ] Set diameter → verify giá trị được lưu
- [ ] Click surface → point xuất hiện tại centerline (offset đúng)
- [ ] Nhiều points → centerline polyline hiển thị
- [ ] Tube preview hiển thị (transparent)
- [ ] Thay đổi diameter → tube preview update
- [ ] Edit mode ON → drag handles xuất hiện
- [ ] Drag point → tube preview update real-time
- [ ] Drag point → PI list update
- [ ] Build Tube → geometry đúng với preview
- [ ] Export STEP → file valid
