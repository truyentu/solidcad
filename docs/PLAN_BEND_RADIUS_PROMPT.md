# Plan: Bend Radius Prompt Before Arc Creation

## Status: COMPLETED (2026-01-15)

## Tong quan

Khi user fix diem FLEXIBLE (nhan Space/Enter), neu goc bend >= threshold:
- Hien dialog hoi Bend Radius TRUOC khi tao arc
- Co checkbox "Apply to All" - neu check thi dung radius nay cho tat ca bend tiep theo ma khong hoi lai

## User Request

> "B: Chi hoi khi goc > threshold (se co arc) con phan apply to all thi se co checkbox khi khai bao radius ban dau, neu dc check thi se sai radius ban dau cho tat ca ma ko co hop thoai hoi.."

## Workflow

```
1. User keo diem FLEXIBLE den vi tri mong muon
2. User nhan Space/Enter de fix diem
3. He thong tinh goc bend tai junction truoc do (flexIdx - 1)
4. Neu goc bend >= threshold (default 10 do):
   a. Neu "Apply to All" da check -> Dung default radius, khong hoi
   b. Neu "Apply to All" chua check -> Hien dialog hoi radius
5. Neu goc bend < threshold -> Fix truc tiep, khong co arc
6. Sau khi fix, tao diem FLEXIBLE moi
```

## Architecture

### Problem: PointDragInteractorStyle khong phai QObject

`PointDragInteractorStyle` ke thua tu `vtkInteractorStyleTrackballCamera` (VTK), khong phai QObject.
-> Khong the emit Qt signals truc tiep.

### Solution: Dung TubeCenterline lam trung gian

```
PointDragInteractorStyle (VTK)
        |
        | goi requestFixFlexiblePoint()
        v
  TubeCenterline (QObject)
        |
        | emit bendRadiusInputRequired(...)
        v
   RollCageDock (QWidget)
        |
        | showBendRadiusDialog()
        v
    QDialog
        |
        | User nhap radius, OK
        v
   RollCageDock
        |
        | goi fixCurrentFlexiblePoint(true, radius)
        v
  TubeCenterline
```

## Implementation Details

### 1. TubeCenterline.h - Them flag va signal

```cpp
// === Apply Radius To All Setting ===
bool applyRadiusToAll() const { return m_applyRadiusToAll; }
void setApplyRadiusToAll(bool apply) { m_applyRadiusToAll = apply; }

// Modified signature
bool fixCurrentFlexiblePoint(bool autoCreateNext = true, double bendRadius = -1.0);

// New method
bool requestFixFlexiblePoint();

// New signal
signals:
    void bendRadiusInputRequired(int flexiblePointIndex, double calculatedAngle, double defaultRadius);

private:
    bool m_applyRadiusToAll = false;  // If true, use default radius for all bends without prompting
```

### 2. TubeCenterline.cpp - requestFixFlexiblePoint()

```cpp
bool TubeCenterline::requestFixFlexiblePoint()
{
    qDebug() << "requestFixFlexiblePoint() BEGIN";

    int flexIdx = flexiblePointIndex();
    if (flexIdx < 0) {
        return true;  // Nothing to fix
    }

    // Check conditions
    if (!m_autoArcEnabled) {
        // Auto-arc disabled, fix directly without bend
        return fixCurrentFlexiblePoint(true, -1.0);
    }

    if (m_applyRadiusToAll) {
        // Use default radius for all, no prompt
        return fixCurrentFlexiblePoint(true, m_defaultBendRadius);
    }

    // Need at least 3 points for angle calculation
    if (flexIdx < 2) {
        return fixCurrentFlexiblePoint(true, -1.0);
    }

    // Calculate angle at junction (flexIdx - 1)
    double angle = calculateJunctionAngle(flexIdx - 1);
    double bendAngle = 180.0 - angle;

    if (bendAngle < m_angleThreshold) {
        // Angle below threshold, no arc needed
        return fixCurrentFlexiblePoint(true, -1.0);
    }

    // Bend angle exceeds threshold - emit signal to request user input
    emit bendRadiusInputRequired(flexIdx, bendAngle, m_defaultBendRadius);
    return false;  // Did not fix yet, waiting for user input
}
```

### 3. TubeCenterline.cpp - fixCurrentFlexiblePoint() (modified)

```cpp
bool TubeCenterline::fixCurrentFlexiblePoint(bool autoCreateNext, double bendRadius)
{
    // ... existing code ...

    // Change state to FIXED
    m_points[flexIdx].state = PointState::FIXED;

    // Apply bend radius if specified
    if (bendRadius > 0) {
        m_points[flexIdx].hasBend = true;
        m_points[flexIdx].bendRadius = bendRadius;
    }

    // ... rest of function ...
}
```

### 4. PointDragInteractorStyle.cpp - OnKeyPress()

```cpp
// Enter or Space - fix the current FLEXIBLE point
if (key == "Return" || key == "space" || key == "KP_Enter") {
    if (m_centerline) {
        int flexIdx = m_centerline->flexiblePointIndex();
        if (flexIdx >= 0) {
            // Use requestFixFlexiblePoint() instead of fixCurrentFlexiblePoint()
            // This will emit bendRadiusInputRequired signal if angle > threshold
            bool result = m_centerline->requestFixFlexiblePoint();
        }
    }
    return;
}
```

### 5. RollCageDock.h - Them member va method

```cpp
private:
    // Bend radius dialog handling
    void showBendRadiusDialog(int flexiblePointIndex, double bendAngle, double defaultRadius);

    // Bend Settings (Auto-Arc)
    QDoubleSpinBox* m_bendRadiusSpin;
    QCheckBox* m_autoArcCheck;
    QDoubleSpinBox* m_angleThresholdSpin;
    QCheckBox* m_applyRadiusToAllCheck;  // NEW
```

### 6. RollCageDock.cpp - setupUI() - Them checkbox

```cpp
// === Bend Settings ===
// ... existing code ...

// Apply Radius To All Checkbox
m_applyRadiusToAllCheck = new QCheckBox(tr("Apply Radius to All"), this);
m_applyRadiusToAllCheck->setChecked(false);
m_applyRadiusToAllCheck->setToolTip(tr("Use default bend radius for all bends without prompting"));
bendLayout->addWidget(m_applyRadiusToAllCheck);
```

### 7. RollCageDock.cpp - setupConnections()

```cpp
connect(m_applyRadiusToAllCheck, &QCheckBox::toggled,
        this, [this](bool checked) {
    if (m_activeCenterline) {
        m_activeCenterline->setApplyRadiusToAll(checked);
    }
});
```

### 8. RollCageDock.cpp - startCenterlineDrawing()

```cpp
// Apply current UI settings to the centerline
m_activeCenterline->setDefaultBendRadius(m_bendRadiusSpin->value());
m_activeCenterline->setAutoArcEnabled(m_autoArcCheck->isChecked());
m_activeCenterline->setAngleThreshold(m_angleThresholdSpin->value());
m_activeCenterline->setApplyRadiusToAll(m_applyRadiusToAllCheck->isChecked());  // NEW

// Connect bendRadiusInputRequired signal
connect(m_activeCenterline, &TubeCenterline::bendRadiusInputRequired,
        this, &RollCageDock::showBendRadiusDialog);
```

### 9. RollCageDock.cpp - showBendRadiusDialog()

```cpp
void RollCageDock::showBendRadiusDialog(int flexiblePointIndex, double bendAngle, double defaultRadius)
{
    // Create custom dialog
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Bend Radius Required"));

    QVBoxLayout* layout = new QVBoxLayout(&dialog);

    // Info label showing bend angle
    QLabel* infoLabel = new QLabel(
        tr("Bend angle: %1 degrees\nEnter bend radius for this junction:")
            .arg(bendAngle, 0, 'f', 1),
        &dialog);
    layout->addWidget(infoLabel);

    // Radius input
    QHBoxLayout* radiusLayout = new QHBoxLayout();
    radiusLayout->addWidget(new QLabel(tr("Bend Radius (mm):"), &dialog));
    QDoubleSpinBox* radiusSpin = new QDoubleSpinBox(&dialog);
    radiusSpin->setRange(10.0, 500.0);
    radiusSpin->setValue(defaultRadius);
    radiusSpin->setSingleStep(5.0);
    radiusLayout->addWidget(radiusSpin);
    layout->addLayout(radiusLayout);

    // Apply to All checkbox
    QCheckBox* applyToAllCheck = new QCheckBox(tr("Apply this radius to all future bends"), &dialog);
    applyToAllCheck->setChecked(false);
    layout->addWidget(applyToAllCheck);

    // Buttons
    QHBoxLayout* buttonLayout = new QHBoxLayout();
    QPushButton* okBtn = new QPushButton(tr("OK"), &dialog);
    QPushButton* cancelBtn = new QPushButton(tr("Cancel"), &dialog);
    buttonLayout->addStretch();
    buttonLayout->addWidget(okBtn);
    buttonLayout->addWidget(cancelBtn);
    layout->addLayout(buttonLayout);

    connect(okBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);

    if (dialog.exec() == QDialog::Accepted) {
        double radius = radiusSpin->value();
        bool applyToAll = applyToAllCheck->isChecked();

        // Update Apply to All setting if checked
        if (applyToAll && m_activeCenterline) {
            m_activeCenterline->setApplyRadiusToAll(true);
            m_activeCenterline->setDefaultBendRadius(radius);
            m_applyRadiusToAllCheck->setChecked(true);
            m_bendRadiusSpin->setValue(radius);
        }

        // Fix the flexible point with the specified radius
        if (m_activeCenterline) {
            m_activeCenterline->fixCurrentFlexiblePoint(true, radius);
        }
    } else {
        // User cancelled - point remains FLEXIBLE
        m_statusLabel->setText(tr("Bend radius input cancelled"));
    }
}
```

## Files Modified

| File | Changes |
|------|---------|
| `src/core/tube/TubeCenterline.h` | Added `m_applyRadiusToAll`, `requestFixFlexiblePoint()`, `bendRadiusInputRequired` signal |
| `src/core/tube/TubeCenterline.cpp` | Implemented `requestFixFlexiblePoint()`, modified `fixCurrentFlexiblePoint()` |
| `src/viewer/PointDragInteractorStyle.cpp` | Changed to call `requestFixFlexiblePoint()` instead of `fixCurrentFlexiblePoint()` |
| `src/ui/RollCageDock.h` | Added `m_applyRadiusToAllCheck`, `showBendRadiusDialog()` declaration |
| `src/ui/RollCageDock.cpp` | Added checkbox UI, signal connections, `showBendRadiusDialog()` implementation |

## UI Components

### Bend Settings Panel (RollCageDock)

```
+----------------------------------+
| Bend Settings                    |
+----------------------------------+
| Bend Radius (mm): [  75.0  ]     |
| [x] Auto-Insert Arcs             |
| Angle Threshold:  [ 10.0 ] deg   |
| [ ] Apply Radius to All          |  <-- NEW
+----------------------------------+
```

### Bend Radius Dialog

```
+----------------------------------+
| Bend Radius Required             |
+----------------------------------+
| Bend angle: 25.5 degrees         |
| Enter bend radius for this       |
| junction:                        |
|                                  |
| Bend Radius (mm): [  75.0  ]     |
|                                  |
| [ ] Apply this radius to all     |
|     future bends                 |
|                                  |
|              [OK]  [Cancel]      |
+----------------------------------+
```

## Testing Checklist

### Basic Functionality
- [x] Fix diem khi goc < threshold -> Khong hien dialog
- [x] Fix diem khi goc >= threshold va "Apply to All" chua check -> Hien dialog
- [x] Fix diem khi goc >= threshold va "Apply to All" da check -> Khong hien dialog, dung default radius
- [x] Dialog hien thi dung goc bend
- [x] Dialog cho phep nhap radius
- [x] OK -> Fix diem voi radius da nhap
- [x] Cancel -> Diem van la FLEXIBLE

### Apply to All Feature
- [x] Check "Apply to All" trong dialog -> Cap nhat checkbox tren UI
- [x] Check "Apply to All" trong dialog -> Cap nhat default radius tren UI
- [x] Sau khi check -> Cac diem tiep theo khong hien dialog

### Edge Cases
- [x] Diem dau tien sau ANCHOR -> Khong hien dialog (chua co goc)
- [x] Diem thu 2 sau ANCHOR -> Khong hien dialog (chua du 3 diem de tinh goc)
- [x] Auto-Arc disabled -> Khong hien dialog

## Logic Flow Diagram

```
User nhan Space/Enter
        |
        v
requestFixFlexiblePoint()
        |
        v
   Auto-Arc enabled? ─── No ──> fixCurrentFlexiblePoint(true, -1.0)
        |                              (no bend)
       Yes
        |
        v
   Apply to All? ─── Yes ──> fixCurrentFlexiblePoint(true, defaultRadius)
        |                         (use default, no prompt)
       No
        |
        v
   flexIdx >= 2? ─── No ──> fixCurrentFlexiblePoint(true, -1.0)
        |                        (not enough points)
       Yes
        |
        v
   Calculate bendAngle at (flexIdx - 1)
        |
        v
   bendAngle >= threshold? ─── No ──> fixCurrentFlexiblePoint(true, -1.0)
        |                                  (no arc needed)
       Yes
        |
        v
   emit bendRadiusInputRequired(...)
        |
        v
   showBendRadiusDialog()
        |
        v
   User chooses ─── Cancel ──> Point remains FLEXIBLE
        |
       OK
        |
        v
   If "Apply to All" checked:
     - setApplyRadiusToAll(true)
     - setDefaultBendRadius(radius)
     - Update UI checkboxes
        |
        v
   fixCurrentFlexiblePoint(true, radius)
        |
        v
   Point becomes FIXED with bend
```
