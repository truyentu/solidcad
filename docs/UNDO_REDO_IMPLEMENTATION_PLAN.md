# TubeCAD Undo/Redo Implementation Plan

## Overview

Implement Undo/Redo functionality using **Qt QUndoStack + Command Pattern** for TubeCAD application.

**Phương án được chọn:** Qt QUndoStack (không dùng OCAF)

**Lý do:**
- TubeCAD là direct modeling tool, không cần parametric history tree
- Operations rõ ràng và có giới hạn
- Tích hợp tốt với Qt6 UI
- Memory hiệu quả, implementation đơn giản

---

## Phase 1: Core Infrastructure

### 1.1 Tạo Command Base Classes

**File:** `src/commands/TubeCommands.h`

```cpp
// Base command class cho tất cả TubeCAD commands
class TubeCommand : public QUndoCommand {
protected:
    TubeModel* m_model;
public:
    TubeCommand(TubeModel* model, const QString& text);
};
```

**Tasks:**
- [ ] Tạo folder `src/commands/`
- [ ] Tạo `TubeCommands.h` với base class
- [ ] Tạo `TubeCommands.cpp` với implementations
- [ ] Update CMakeLists.txt để include commands

### 1.2 Tạo TubeModel Class (nếu chưa có)

**File:** `src/core/TubeModel.h`

Model class quản lý state của tube, tách biệt khỏi UI.

```cpp
class TubeModel : public QObject {
    Q_OBJECT
public:
    // Node management
    int addBendNode(const BendNode& node);
    void removeBendNode(int nodeId);
    void setBendNode(int nodeId, const BendNode& data);
    BendNode getBendNode(int nodeId) const;

    // Parameters
    void setTubeParams(const TubeParams& params);
    TubeParams getTubeParams() const;

    // Geometry rebuild
    void recalculateGeometry();

signals:
    void modelChanged();
    void bendNodeAdded(int nodeId);
    void bendNodeRemoved(int nodeId);
    void bendNodeModified(int nodeId);
};
```

**Tasks:**
- [ ] Review existing code structure (SegmentManager, TubeBuilder)
- [ ] Tạo TubeModel wrapper class hoặc refactor existing
- [ ] Đảm bảo model có proper signals cho UI updates

### 1.3 Setup QUndoStack trong MainWindow

**File:** `src/ui/mainwindow.cpp`

**Tasks:**
- [ ] Add `QUndoStack* m_undoStack` member
- [ ] Initialize trong constructor với limit (50 operations)
- [ ] Connect cleanChanged signal cho document modified tracking

---

## Phase 2: Core Commands

### 2.1 AddBendNodeCommand

**Chức năng:** Thêm bend node mới

```cpp
class AddBendNodeCommand : public TubeCommand {
public:
    AddBendNodeCommand(TubeModel* model, const BendNode& node);
    void redo() override;  // Add node
    void undo() override;  // Remove node
private:
    BendNode m_node;
    int m_nodeId;
};
```

**Tasks:**
- [ ] Implement AddBendNodeCommand
- [ ] Test add → undo → redo cycle
- [ ] Verify geometry updates correctly

### 2.2 RemoveBendNodeCommand

**Chức năng:** Xóa bend node

```cpp
class RemoveBendNodeCommand : public TubeCommand {
public:
    RemoveBendNodeCommand(TubeModel* model, int nodeId);
    void redo() override;  // Remove node
    void undo() override;  // Restore node
private:
    int m_nodeId;
    BendNode m_nodeBackup;  // Lưu data để restore
};
```

**Tasks:**
- [ ] Implement RemoveBendNodeCommand
- [ ] Backup node data trước khi remove
- [ ] Test remove → undo → redo cycle

### 2.3 EditBendNodeCommand (với Merging)

**Chức năng:** Sửa bend node (position, angle, radius)

```cpp
class EditBendNodeCommand : public TubeCommand {
public:
    EditBendNodeCommand(TubeModel* model, int nodeId, const BendNode& newData);
    void redo() override;
    void undo() override;

    // Command merging cho drag operations
    int id() const override;
    bool mergeWith(const QUndoCommand* other) override;

private:
    int m_nodeId;
    BendNode m_oldData;
    BendNode m_newData;
};
```

**Tasks:**
- [ ] Implement EditBendNodeCommand
- [ ] Implement mergeWith() cho consecutive edits (drag)
- [ ] Test edit → undo → redo cycle
- [ ] Test command merging khi drag liên tục

### 2.4 ChangeTubeParamsCommand

**Chức năng:** Thay đổi tube parameters (diameter, bend radius, etc.)

```cpp
class ChangeTubeParamsCommand : public TubeCommand {
public:
    ChangeTubeParamsCommand(TubeModel* model, const TubeParams& newParams);
    void redo() override;
    void undo() override;
private:
    TubeParams m_oldParams;
    TubeParams m_newParams;
};
```

**Tasks:**
- [ ] Define TubeParams struct (diameter, wallThickness, defaultBendRadius)
- [ ] Implement ChangeTubeParamsCommand
- [ ] Test parameter change → undo → redo

---

## Phase 3: Segment Commands

### 3.1 AddSegmentCommand

```cpp
class AddSegmentCommand : public TubeCommand {
public:
    AddSegmentCommand(TubeModel* model, const CenterlineSegment& segment);
    void redo() override;
    void undo() override;
private:
    CenterlineSegment m_segment;
    int m_segmentIndex;
};
```

### 3.2 RemoveSegmentCommand

```cpp
class RemoveSegmentCommand : public TubeCommand {
public:
    RemoveSegmentCommand(TubeModel* model, int segmentIndex);
    void redo() override;
    void undo() override;
private:
    int m_segmentIndex;
    CenterlineSegment m_segmentBackup;
};
```

### 3.3 EditSegmentCommand

```cpp
class EditSegmentCommand : public TubeCommand {
    // Tương tự EditBendNodeCommand với merging support
};
```

**Tasks:**
- [ ] Implement AddSegmentCommand
- [ ] Implement RemoveSegmentCommand
- [ ] Implement EditSegmentCommand với merging
- [ ] Test tất cả segment operations

---

## Phase 4: UI Integration

### 4.1 Menu Actions

**File:** `src/ui/mainwindow.cpp`

```cpp
void MainWindow::setupUndoRedo() {
    // Create actions from undo stack
    m_undoAction = m_undoStack->createUndoAction(this, tr("&Undo"));
    m_undoAction->setShortcuts(QKeySequence::Undo);
    m_undoAction->setIcon(QIcon(":/icons/undo.png"));

    m_redoAction = m_undoStack->createRedoAction(this, tr("&Redo"));
    m_redoAction->setShortcuts(QKeySequence::Redo);
    m_redoAction->setIcon(QIcon(":/icons/redo.png"));

    // Add to Edit menu
    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    editMenu->addAction(m_undoAction);
    editMenu->addAction(m_redoAction);
}
```

**Tasks:**
- [ ] Add Undo/Redo actions to Edit menu
- [ ] Setup keyboard shortcuts (Ctrl+Z, Ctrl+Y/Ctrl+Shift+Z)
- [ ] Add icons (optional)

### 4.2 Toolbar Buttons

**Tasks:**
- [ ] Add Undo/Redo buttons to toolbar
- [ ] Connect với same actions từ menu
- [ ] Buttons tự động enable/disable theo stack state

### 4.3 Document Modified Indicator

```cpp
void MainWindow::documentCleanChanged(bool clean) {
    setWindowModified(!clean);
    // Update window title với * indicator
    QString title = "TubeCAD";
    if (!clean) title += " *";
    setWindowTitle(title);
}
```

**Tasks:**
- [ ] Connect QUndoStack::cleanChanged signal
- [ ] Show * in window title khi modified
- [ ] Enable/disable Save action based on clean state

### 4.4 Undo History View (Optional)

```cpp
void MainWindow::showUndoHistory() {
    QUndoView* undoView = new QUndoView(m_undoStack);
    undoView->setWindowTitle(tr("Undo History"));
    undoView->setAttribute(Qt::WA_DeleteOnClose);
    undoView->show();
}
```

**Tasks:**
- [ ] Add "Undo History" menu item
- [ ] Show QUndoView dialog
- [ ] Allow clicking history để jump to state

---

## Phase 5: Integration với Existing Code

### 5.1 Update NodePropertiesPanel

Mỗi khi user edit node qua panel, push command thay vì modify trực tiếp.

**Before:**
```cpp
void NodePropertiesPanel::onPositionChanged() {
    node.position = getPosition();
    model->updateNode(node);  // Direct modification
}
```

**After:**
```cpp
void NodePropertiesPanel::onPositionChanged() {
    BendNode newData = m_currentNode;
    newData.position = getPosition();
    m_undoStack->push(new EditBendNodeCommand(m_model, m_nodeId, newData));
}
```

**Tasks:**
- [ ] Identify all places that modify model
- [ ] Replace direct modifications với command push
- [ ] Pass undoStack reference to panels/widgets

### 5.2 Update SegmentManager Integration

**Tasks:**
- [ ] Wrap segment operations trong commands
- [ ] Đảm bảo segment list sync với undo/redo

### 5.3 Update TubeBuilder Calls

Sau mỗi command execution, rebuild geometry.

```cpp
void EditBendNodeCommand::redo() {
    m_model->setBendNode(m_nodeId, m_newData);
    m_model->recalculateGeometry();  // Trigger TubeBuilder rebuild
    emit m_model->modelChanged();    // Update views
}
```

**Tasks:**
- [ ] Ensure geometry rebuild sau mỗi undo/redo
- [ ] Optimize để không rebuild nếu không cần thiết

---

## Phase 6: Testing & Polish

### 6.1 Unit Tests

**Tests cần viết:**
- [ ] Test AddBendNodeCommand undo/redo
- [ ] Test RemoveBendNodeCommand undo/redo
- [ ] Test EditBendNodeCommand với merging
- [ ] Test ChangeTubeParamsCommand
- [ ] Test composite operations (macro)
- [ ] Test undo limit behavior
- [ ] Test memory usage với nhiều operations

### 6.2 Edge Cases

**Cần handle:**
- [ ] Undo on empty stack (should be disabled)
- [ ] Redo after new operation (redo stack cleared)
- [ ] Undo after save (document still clean)
- [ ] Multiple rapid operations (command merging)
- [ ] Exception during undo/redo

### 6.3 Performance Optimization

**Tasks:**
- [ ] Profile memory usage với 100+ operations
- [ ] Optimize geometry rebuild (incremental nếu có thể)
- [ ] Implement command compression cho small changes
- [ ] Set appropriate undo limit (30-100)

### 6.4 Final Polish

- [ ] Descriptive command text (hiển thị trong QUndoView)
- [ ] Icons cho menu/toolbar
- [ ] Tooltip cho actions
- [ ] "Save before exit?" prompt khi có unsaved changes

---

## File Structure

```
src/
├── commands/
│   ├── TubeCommands.h          # Base class + all command declarations
│   ├── TubeCommands.cpp        # Command implementations
│   ├── BendNodeCommands.cpp    # Add/Remove/Edit bend node
│   ├── SegmentCommands.cpp     # Add/Remove/Edit segment
│   └── ParameterCommands.cpp   # Change tube params
├── core/
│   ├── TubeModel.h             # Model class (nếu tạo mới)
│   ├── TubeModel.cpp
│   └── ... existing files
└── ui/
    └── mainwindow.cpp          # UndoStack setup
```

---

## Dependencies

**Existing:**
- Qt6 Core, Widgets (đã có)
- OpenCASCADE 7.8 (đã có)

**New Qt modules cần dùng:**
- `QUndoStack` - từ Qt6 Widgets (đã có sẵn)
- `QUndoCommand` - từ Qt6 Widgets
- `QUndoView` - từ Qt6 Widgets (optional, cho history view)

**Không cần thêm dependencies mới.**

---

## Estimated Effort

| Phase | Description | Effort |
|-------|-------------|--------|
| 1 | Core Infrastructure | 0.5 day |
| 2 | Core Commands | 1 day |
| 3 | Segment Commands | 0.5 day |
| 4 | UI Integration | 0.5 day |
| 5 | Existing Code Integration | 1 day |
| 6 | Testing & Polish | 0.5 day |
| **Total** | | **4 days** |

---

## Implementation Order

1. **Start:** Phase 1.1-1.3 (Infrastructure)
2. **Then:** Phase 2.1-2.2 (Add/Remove commands - simplest)
3. **Then:** Phase 4.1-4.2 (Basic UI - để test)
4. **Then:** Phase 2.3-2.4 (Edit + Params commands)
5. **Then:** Phase 3 (Segment commands)
6. **Then:** Phase 5 (Integration)
7. **Finally:** Phase 6 (Testing & Polish)

---

## Notes

### Memory Considerations

- Chỉ lưu delta (old value, new value), không lưu full model state
- Đối với TopoDS_Shape: chỉ rebuild, không lưu trong command
- Set undo limit = 50 (có thể config)

### Command Merging

Áp dụng cho:
- Drag operations (nhiều mousemove events liên tục)
- Spinner/slider changes (value changes liên tục)

Không áp dụng cho:
- Add/Remove operations
- Discrete changes (dropdown selection, checkbox)

### Geometry Rebuild

- Mỗi undo/redo đều trigger `recalculateGeometry()`
- Có thể optimize sau nếu chậm
- Hiện tại: full rebuild là đủ nhanh cho tube models

---

## Approval Checklist

- [ ] Review plan với team/stakeholders
- [ ] Confirm TubeModel approach (wrapper vs refactor)
- [ ] Confirm command list đầy đủ
- [ ] Approve file structure
- [ ] Approve effort estimate
- [ ] Ready to start implementation

---

**Created:** 2026-01-13
**Author:** Claude Code Assistant
**Status:** Draft - Pending Approval
