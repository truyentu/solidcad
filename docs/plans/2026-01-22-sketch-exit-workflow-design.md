# Sketch Exit Workflow Design

## Overview

Thiết kế lại workflow exit sketch theo chuẩn CAD thương mại (SolidWorks, Fusion 360).

**Ngày tạo:** 2026-01-22

## Research Summary

### Pattern trong CAD thương mại

| Phần mềm | Exit Sketch | Cancel | Delete |
|----------|-------------|--------|--------|
| SolidWorks | "Exit Sketch" - giữ changes | Không có | Right-click → Delete |
| Fusion 360 | "Finish Sketch" - giữ changes | Không có | Right-click → Delete |
| Onshape | Checkmark - giữ changes | X (chỉ new sketch) | Right-click → Delete |
| FreeCAD | "Close" - giữ changes | Không có | Delete từ tree |

**Kết luận:** Các CAD thương mại KHÔNG có nút Cancel riêng. Dùng Undo để revert và Delete để xóa toàn bộ.

## Design Decision

**Option A (Selected):** Theo workflow SolidWorks/Fusion 360

- Chỉ có 1 nút "Close Sketch" - Exit và giữ thay đổi
- Xóa nút "Cancel"
- Escape key: Cancel current drawing operation (không exit sketch)
- Delete Sketch: Từ Feature Tree context menu

## Changes Required

### 1. SketchToolbar

**File:** `src/ui/SketchToolbar.h`

```cpp
// XÓA signal (line 55)
void cancelSketch();

// XÓA member (line 84)
QAction* m_cancelAction;
```

**File:** `src/ui/SketchToolbar.cpp`

```cpp
// XÓA trong constructor (line 31)
, m_cancelAction(nullptr)

// XÓA trong setupSketchOperations() (line 189-194)
m_cancelAction = new QAction(tr("Cancel"), this);
m_cancelAction->setToolTip(tr("Cancel sketch editing (Escape)"));
m_cancelAction->setShortcut(QKeySequence(Qt::Key_Escape));
addAction(m_cancelAction);
connect(m_cancelAction, &QAction::triggered, this, &SketchToolbar::cancelSketch);
```

**Kết quả toolbar mới:**
```
[Line] [Rect] [Circle] [Arc] [Trim] [Offset] | [Constraints...] | DOF: 0 | [Close Sketch]
```

---

### 2. MainWindow

**File:** `src/app/MainWindow.h`

```cpp
// XÓA slot (line 130)
void onCancelSketch();

// THÊM slot (trong #ifdef TUBECAD_NEW_MODEL)
void onDeleteSketchRequested(TubeCAD::Model::Sketch* sketch);
```

**File:** `src/app/MainWindow.cpp`

```cpp
// XÓA connection (line 756-757)
connect(m_sketchToolbar, &SketchToolbar::cancelSketch,
        this, &MainWindow::onCancelSketch);

// XÓA function onCancelSketch() (line 2083-2091)

// THÊM connection cho delete sketch
connect(m_featureTreeWidget, &FeatureTreeWidget::deleteSketchRequested,
        this, &MainWindow::onDeleteSketchRequested);
```

**SỬA `onEscapePressed()`:**

```cpp
void MainWindow::onEscapePressed()
{
    if (m_currentMode == HybridAppMode::Sketching) {
        // Trong sketch mode: cancel current tool operation
        if (m_sketchInteractorStyle) {
            bool hadPendingOperation = m_sketchInteractorStyle->HasPendingOperation();
            m_sketchInteractorStyle->CancelOperation();

            if (hadPendingOperation) {
                updateStatusBar("Operation cancelled");
            } else {
                // Không có pending operation → deselect tool
                m_sketchInteractorStyle->SetTool(SketchTool::None);
                updateStatusBar("Tool deselected. Click Close Sketch to exit.");
            }
        }
        // KHÔNG exit sketch mode
        return;
    }

    // Các mode khác giữ nguyên logic cũ
    if (m_currentMode == HybridAppMode::TubeDrawing) {
        enterNormalMode();
    }
}
```

**THÊM `onDeleteSketchRequested()`:**

```cpp
void MainWindow::onDeleteSketchRequested(TubeCAD::Model::Sketch* sketch)
{
    if (!sketch || !m_partDocument) return;

    // Kiểm tra sketch có đang được sử dụng bởi feature nào không
    if (m_partDocument->isSketchUsedByFeature(sketch)) {
        QMessageBox::warning(this, tr("Cannot Delete Sketch"),
            tr("Sketch '%1' is used by a feature.\n"
               "Delete the dependent feature first.")
            .arg(sketch->name()));
        return;
    }

    // Confirmation dialog
    QMessageBox::StandardButton reply = QMessageBox::question(this,
        tr("Delete Sketch"),
        tr("Are you sure you want to delete sketch '%1'?\n"
           "This action cannot be undone.")
        .arg(sketch->name()),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);

    if (reply != QMessageBox::Yes) {
        return;
    }

    // Nếu sketch đang được edit, exit sketch mode trước
    if (m_currentSketch == sketch) {
        if (m_sketchInteractorStyle) {
            m_sketchInteractorStyle->CancelOperation();
            m_sketchInteractorStyle->SetSketch(nullptr);
        }
        if (m_sketchVisualizer) {
            m_sketchVisualizer->setVisible(false);
            m_sketchVisualizer->setSketch(nullptr);
        }
        m_vtkWidget->restoreDefaultInteractorStyle();
        m_currentSketch = nullptr;
        enterNormalMode();
        if (m_sketchToolbar) {
            m_sketchToolbar->setVisible(false);
        }
    }

    // Remove từ UI tree
    m_featureTreeWidget->removeSketch(sketch);

    // Remove từ document
    m_partDocument->removeSketch(sketch);

    updateStatusBar(tr("Sketch deleted"));
}
```

---

### 3. SketchInteractorStyle

**File:** `src/viewer/SketchInteractorStyle.h`

```cpp
// THÊM method (sau line 106)
/**
 * @brief Check if there's a pending drawing operation
 * @return true if drawing is in progress
 */
bool HasPendingOperation() const;
```

**File:** `src/viewer/SketchInteractorStyle.cpp`

```cpp
// THÊM implementation
bool SketchInteractorStyle::HasPendingOperation() const
{
    return m_isDrawing && m_drawStep > 0;
}
```

---

### 4. FeatureTreeWidget

**File:** `src/ui/FeatureTreeWidget.h`

```cpp
// THÊM signal (sau line 50)
void deleteSketchRequested(TubeCAD::Model::Sketch* sketch);

// THÊM method (sau line 45)
void removeSketch(TubeCAD::Model::Sketch* sketch);
```

**File:** `src/ui/FeatureTreeWidget.cpp`

```cpp
// THÊM method
void FeatureTreeWidget::removeSketch(TubeCAD::Model::Sketch* sketch)
{
    if (!sketch) return;

    QTreeWidgetItem* item = m_sketchItems.value(sketch, nullptr);
    if (item) {
        delete item;
        m_sketchItems.remove(sketch);
    }
}

// SỬA contextMenuEvent() - phần Sketch (line 240-247)
if (type == "Sketch") {
    TubeCAD::Model::Sketch* sketch =
        static_cast<TubeCAD::Model::Sketch*>(item->data(0, Qt::UserRole).value<void*>());

    menu.addAction(tr("Edit Sketch"), this, [this, sketch]() {
        if (sketch) {
            emit sketchDoubleClicked(sketch);
        }
    });

    menu.addSeparator();

    menu.addAction(tr("Delete Sketch"), this, [this, sketch]() {
        if (sketch) {
            emit deleteSketchRequested(sketch);
        }
    });
}
```

---

### 5. PartDocument

**File:** `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h`

```cpp
// THÊM methods (sau line 108)
/**
 * @brief Remove a sketch from document
 * @return true if removed
 */
bool removeSketch(Sketch* sketch);

/**
 * @brief Check if sketch is used by any feature
 */
bool isSketchUsedByFeature(Sketch* sketch) const;

// THÊM signal (sau line 144)
void sketchRemoved(TubeCAD::Model::Sketch* sketch);
```

**File:** `libs/TubeCAD.Model/src/Documents/PartDocument.cpp`

```cpp
// THÊM include
#include <TubeCAD/Model/Features/SketchBasedFeature.h>

// THÊM implementations
bool PartDocument::removeSketch(Sketch* sketch)
{
    if (!sketch) return false;

    auto it = std::find_if(m_sketches.begin(), m_sketches.end(),
        [sketch](const std::unique_ptr<Sketch>& s) {
            return s.get() == sketch;
        });

    if (it == m_sketches.end()) {
        return false;
    }

    emit sketchRemoved(sketch);
    m_sketches.erase(it);
    setModified(true);

    return true;
}

bool PartDocument::isSketchUsedByFeature(Sketch* sketch) const
{
    for (const auto& feature : m_features) {
        if (auto* sbf = dynamic_cast<SketchBasedFeature*>(feature.get())) {
            if (sbf->sketch() == sketch) {
                return true;
            }
        }
    }
    return false;
}
```

---

## Behavior Summary

### Escape Key Behavior

| Trạng thái | Nhấn Escape | Kết quả |
|------------|-------------|---------|
| Đang vẽ line (có pending point) | Escape | Cancel line đang vẽ, giữ tool Line |
| Tool active, chưa vẽ gì | Escape | Deselect tool → None |
| Không có tool | Escape | Không làm gì |

### Context Menu cho Sketch

```
┌─────────────────┐
│ Edit Sketch     │
├─────────────────┤
│ Delete Sketch   │
└─────────────────┘
```

### Delete Sketch Flow

```
User right-click Sketch → "Delete Sketch"
    ↓
FeatureTreeWidget::deleteSketchRequested(sketch)
    ↓
MainWindow::onDeleteSketchRequested(sketch)
    ├── Check isSketchUsedByFeature() → Warning nếu có
    ├── Confirmation dialog
    ├── Exit sketch mode nếu đang edit sketch này
    ├── FeatureTreeWidget::removeSketch()
    └── PartDocument::removeSketch()
```

---

## Files Changed

| File | Action |
|------|--------|
| `src/ui/SketchToolbar.h` | Remove cancelSketch signal, m_cancelAction |
| `src/ui/SketchToolbar.cpp` | Remove Cancel button setup |
| `src/app/MainWindow.h` | Remove onCancelSketch, add onDeleteSketchRequested |
| `src/app/MainWindow.cpp` | Update onEscapePressed, add onDeleteSketchRequested |
| `src/viewer/SketchInteractorStyle.h` | Add HasPendingOperation() |
| `src/viewer/SketchInteractorStyle.cpp` | Implement HasPendingOperation() |
| `src/ui/FeatureTreeWidget.h` | Add deleteSketchRequested signal, removeSketch() |
| `src/ui/FeatureTreeWidget.cpp` | Add Delete Sketch menu, removeSketch() |
| `libs/TubeCAD.Model/.../PartDocument.h` | Add removeSketch(), isSketchUsedByFeature() |
| `libs/TubeCAD.Model/.../PartDocument.cpp` | Implement removeSketch(), isSketchUsedByFeature() |

---

## Testing Checklist

- [ ] Close Sketch button works (Enter key)
- [ ] Escape cancels current drawing operation
- [ ] Escape deselects tool when no pending operation
- [ ] Escape does NOT exit sketch mode
- [ ] Delete Sketch từ context menu hoạt động
- [ ] Warning hiển thị khi delete sketch đang được sử dụng
- [ ] Confirmation dialog hiển thị trước khi delete
- [ ] Sketch bị xóa khỏi tree và document
- [ ] Exit sketch mode tự động khi delete sketch đang edit
