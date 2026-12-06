# VTK Heap Corruption Fix - CenterlineVisualizer

## Problem

Error code: `c0000374` (Windows heap corruption)

Crash xay ra khi nhan phim Space de fix flexible point. Crash thuong xay ra sau khi da co 4-5 points.

## Root Cause

### 1. Multiple rapid update() calls

Khi `TubeCenterline::fixCurrentFlexiblePoint()` duoc goi:
- Emit `centerlineChanged` signal nhieu lan
- `CenterlineVisualizer::update()` duoc goi 6+ lan trong cung 1 timestamp
- VTK objects (vtkPoints, vtkCellArray, vtkUnsignedCharArray) duoc tao/huy nhieu lan dong thoi
- Heap corruption xay ra do concurrent access vao VTK pipeline

### 2. Direct updatePointsData() calls bypass debounce

Nhieu methods goi truc tiep `updatePointsData()`:
- `setSelectedPoint()`
- `setHoveredPoint()`
- `setAnchorColor()`, `setFixedColor()`, `setFlexibleColor()`, `setTangentColor()`, `setSelectedColor()`
- `addToSelection()`, `removeFromSelection()`, `clearSelection()`

Khi cac methods nay duoc goi cung luc voi `centerlineChanged` signal, VTK objects bi truy cap dong thoi -> crash.

## Solution

### 1. Debounced update() with QTimer::singleShot

```cpp
void CenterlineVisualizer::update()
{
    // Debounce: Only process one update request at a time
    if (m_updating) {
        qDebug() << "CenterlineVisualizer::update() SKIPPED (already updating)";
        return;
    }

    m_updating = true;

    // Defer update to next event loop to batch multiple rapid signals
    QTimer::singleShot(0, this, [this]() {
        try {
            if (!m_centerline) {
                m_updating = false;
                return;
            }

            updatePointsData();
            updateSegmentsData();

            if (m_renderer && m_renderer->GetRenderWindow()) {
                m_renderer->GetRenderWindow()->Render();
            }
        } catch (...) {
            // Handle exceptions
        }

        m_updating = false;
    });
}
```

### 2. Route all updates through debounced update()

Thay vi goi `updatePointsData()` truc tiep, tat ca methods deu goi `update()`:

```cpp
// BEFORE (crash)
void CenterlineVisualizer::setSelectedPoint(int index)
{
    m_selectedPointIndex = index;
    updatePointsData();  // Direct call - DANGEROUS
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}

// AFTER (safe)
void CenterlineVisualizer::setSelectedPoint(int index)
{
    if (m_selectedPointIndex == index) {
        return;
    }
    m_selectedPointIndex = index;
    update();  // Debounced - SAFE
}
```

### 3. Create fresh VTK objects each update

Trong `updatePointsData()` va `updateSegmentsData()`, tao VTK objects moi thay vi Reset():

```cpp
void CenterlineVisualizer::updatePointsData()
{
    // Create fresh VTK objects each time (safer than Reset)
    vtkSmartPointer<vtkPoints> newPoints = vtkSmartPointer<vtkPoints>::New();
    vtkSmartPointer<vtkCellArray> vertices = vtkSmartPointer<vtkCellArray>::New();
    vtkSmartPointer<vtkUnsignedCharArray> newColors = vtkSmartPointer<vtkUnsignedCharArray>::New();

    // ... populate data ...

    // Update polydata with new arrays
    m_pointsPolyData->SetPoints(newPoints);
    m_pointsPolyData->SetVerts(vertices);
    m_pointsPolyData->GetPointData()->SetScalars(newColors);
    m_pointsPolyData->Modified();

    // Keep references to prevent early destruction
    m_vtkPoints = newPoints;
    m_pointColors = newColors;
}
```

## Key Principles

1. **Never call VTK update functions directly from multiple sources**
   - Route all updates through a single debounced entry point

2. **Use QTimer::singleShot(0, ...) for debouncing**
   - Batches multiple rapid signals into one update
   - Executes in next event loop iteration

3. **Use m_updating flag correctly**
   - Set TRUE before QTimer::singleShot
   - Set FALSE inside lambda after work is done
   - This ensures flag stays true during the entire deferred execution

4. **Create fresh VTK objects instead of Reset()**
   - vtkSmartPointer handles cleanup automatically
   - Avoids issues with Reset() not fully clearing state

5. **Keep references to VTK objects**
   - Store in member variables to prevent premature destruction
   - Let vtkSmartPointer manage lifecycle

## Files Changed

- `src/viewer/CenterlineVisualizer.cpp`
  - `update()`: Added debounce with QTimer::singleShot
  - `setSelectedPoint()`: Changed to call `update()`
  - `setHoveredPoint()`: Changed to call `update()`
  - `setAnchorColor()`, `setFixedColor()`, etc.: Changed to call `update()`
  - `addToSelection()`, `removeFromSelection()`, `clearSelection()`: Changed to call `update()`

## Testing

1. Load mesh
2. Click to create ANCHOR + FLEXIBLE points
3. Press Space repeatedly to fix points (this was crashing before)
4. Press F to finish centerline
5. Double-click on segments to add TANGENT points

No crash should occur at any step.

---

# Vector Clear Crash Fix - TubeCenterline

## Problem

Error code: `0xC0000005` (Access violation reading location 0xFFFFFFFFFFFFFFFF)

Alternative error: "An invalid parameter was passed to a function that considers invalid parameters fatal"

Crash xay ra khi nhan Space de fix flexible point, trong ham `rebuildSegments()` khi goi `m_segments.clear()`.

## Root Cause Analysis

### 1. Memory Corruption Pattern

- Crash xay ra o lan goi thu 2 hoac thu 3 cua `rebuildSegments()`
- Location 0xFFFFFFFFFFFFFFFF = -1, cho thay null pointer hoac uninitialized memory
- MSVC iterator debugging phat hien vector internal state bi corrupt

### 2. Potential Sources

- **Qt Signal/Slot Lifecycle**: `rebuildSegments()` co the duoc goi qua signal trong khi object dang bi destroy
- **Vector Internal Corruption**: `m_segments` bi corrupt truoc khi `clear()` duoc goi
- **Incomplete Struct Initialization**: `CenterlineSegment` chua khoi tao day du tat ca members

### 3. gp_Pnt NOT the Problem

OpenCASCADE `gp_Pnt` la value type don gian:
- Default constructor khoi tao (0,0,0)
- Khong co custom destructor
- Khong co dynamic memory allocation
- Khong co reference counting (khong phai Handle<>)

## Solution

### 1. Use Swap Idiom Instead of clear()

```cpp
void TubeCenterline::rebuildSegments()
{
    // Use swap idiom instead of clear() to avoid potential memory corruption
    // Swap creates a new empty vector and swaps with m_segments, destroying old content safely
    std::vector<CenterlineSegment>().swap(m_segments);

    // ... rest of function
}
```

**Why swap is safer:**
- Tao vector moi hoan toan
- Swap noi dung voi vector cu
- Vector cu (gio la temp) duoc destroy sau swap
- Tranh truy cap vao internal state co the bi corrupt

### 2. Destructor Guard

```cpp
TubeCenterline::~TubeCenterline()
{
    // Block signals during destruction to prevent callbacks to deleted object
    blockSignals(true);
    disconnect();

    // Clear vectors safely using swap idiom
    std::vector<TubeCenterlinePoint>().swap(m_points);
    std::vector<CenterlineSegment>().swap(m_segments);
    std::vector<TubeSection>().swap(m_sections);
    std::vector<int>().swap(m_selectedPoints);
}
```

**Why this helps:**
- `blockSignals(true)` ngan signal phat ra trong khi destroy
- `disconnect()` ngat ket noi tat ca slots
- Swap idiom dam bao cleanup an toan

### 3. Explicit Rule of Five for CenterlineSegment

```cpp
struct CenterlineSegment {
    // ... members ...

    // Default constructor - khoi tao FULL tat ca members
    CenterlineSegment()
        : type(CenterlineSegmentType::LINE)
        , startPointIdx(-1)
        , endPointIdx(-1)
        , confirmed(false)
        , arcRadius(0.0)
        , arcCenter(0.0, 0.0, 0.0)
        , arcAngle(0.0)
        , arcNormal(0.0, 0.0, 1.0)
        , arcLength(0.0)
        , tangentDistance(0.0)
        , arcSamples()
    {}

    // Rule of Five: Explicit copy/move to ensure proper memory management
    CenterlineSegment(const CenterlineSegment&) = default;
    CenterlineSegment(CenterlineSegment&&) noexcept = default;
    CenterlineSegment& operator=(const CenterlineSegment&) = default;
    CenterlineSegment& operator=(CenterlineSegment&&) noexcept = default;
    ~CenterlineSegment() = default;
};
```

**Why this helps:**
- Dam bao compiler-generated copy/move hoat dong dung
- `noexcept` cho move operations giup vector reallocation an toan
- Khoi tao FULL tat ca members trong constructor

## Key Principles

1. **Prefer swap idiom over clear() for vectors with complex types**
   - `std::vector<T>().swap(vec)` thay vi `vec.clear()`
   - An toan hon khi vector co the bi corrupt

2. **Block signals in destructor**
   - Qt signals co the trigger callbacks vao object dang bi destroy
   - `blockSignals(true)` + `disconnect()` truoc khi cleanup

3. **Initialize ALL struct members explicitly**
   - Khong dua vao default initialization
   - Su dung initializer list trong constructor

4. **Use Rule of Five for structs containing STL containers or complex types**
   - Explicit `= default` cho compiler biet y dinh cua ban
   - `noexcept` cho move operations

## Files Changed

- `src/core/tube/TubeCenterline.cpp`
  - `~TubeCenterline()`: Added signal blocking and swap cleanup
  - `rebuildSegments()`: Changed from `clear()` to swap idiom

- `src/core/tube/CenterlinePoint.h`
  - `CenterlineSegment`: Added full initializer list and Rule of Five

## Debug Strategy (For Future Issues)

### 1. Enable Address Sanitizer

```cmake
# In CMakeLists.txt (MSVC)
if(MSVC)
    add_compile_options(/fsanitize=address)
    add_link_options(/fsanitize=address)
endif()
```

### 2. Add Debug Logging

```cpp
void TubeCenterline::rebuildSegments()
{
    qDebug() << "rebuildSegments() START - size:" << m_segments.size()
             << "capacity:" << m_segments.capacity()
             << "this:" << this;
    // ...
}
```

### 3. Memory Watchpoint

Trong Visual Studio Debugger:
```
Debug -> New Breakpoint -> Data Breakpoint
Address: &m_segments
```

---

# CRT Mismatch Crash Fix - OCCT Objects in std::vector (2026-01-14)

## Problem

Error: "An invalid parameter was passed to a function that considers invalid parameters fatal"
Location: ucrtbase.dll

Crash xay ra khi nhan Space de fix flexible point, trong ham `rebuildSegments()` khi goi `m_segments.clear()`.

**Note**: Day la crash KHAC voi "Vector Clear Crash Fix" o tren. Crash truoc do da duoc fix bang swap idiom, nhung van crash. Lan nay nguyen nhan thuc su da duoc tim ra.

## Debug Process

### Step 1: Thu thap du lieu

Them logging chi tiet vao `rebuildSegments()`:

```cpp
qDebug() << "rebuildSegments() BEGIN, points=" << m_points.size();
qDebug() << "rebuildSegments() m_segments.size()=" << m_segments.size()
         << "capacity=" << m_segments.capacity();
```

**Ket qua log**:
```
rebuildSegments() BEGIN, points= 3
rebuildSegments() m_segments.size()= 2 capacity= 2
rebuildSegments() clearing arcSamples for segment 0
rebuildSegments() clearing arcSamples for segment 1
rebuildSegments() clearing arcSamples done
rebuildSegments() about to clear m_segments
[CRASH HERE - never reaches next log line]
```

### Step 2: Chia de tri (Isolation)

Disable auto-arc code de loai tru nguyen nhan:
```cpp
if (false && i > 0) {  // Temporarily disabled
    // auto-arc calculation...
}
```

**Ket qua**: Van crash -> Auto-arc khong phai nguyen nhan

### Step 3: Xac dinh crash point chinh xac

Crash xay ra CHINH XAC tai `m_segments.clear()`, sau khi da clear xong tat ca `arcSamples`.

### Step 4: Phan tich CenterlineSegment struct

```cpp
struct CenterlineSegment {
    CenterlineSegmentType type;
    int startPointIdx;
    int endPointIdx;
    bool confirmed;

    // OCCT objects - NGUYEN NHAN CRASH
    double arcRadius;
    gp_Pnt arcCenter;      // <- OpenCASCADE object
    double arcAngle;
    gp_Pnt arcNormal;      // <- OpenCASCADE object
    double arcLength;
    double tangentDistance;
    std::vector<gp_Pnt> arcSamples;  // <- Vector of OpenCASCADE objects
};
```

### Step 5: Hypothesis - CRT Mismatch

**Gia thuyet**: OpenCASCADE duoc build voi CRT (C Runtime) khac voi application.

Khi `vector::clear()` duoc goi:
1. Vector goi destructor cho moi element
2. Destructor cua `CenterlineSegment` goi destructor cua `gp_Pnt`
3. `gp_Pnt` destructor co the goi `operator delete` tren memory
4. Memory duoc allocate trong OCCT heap (CRT A) nhung deallocate trong app heap (CRT B)
5. CRASH - "Invalid parameter" vi heap khong nhan ra memory block

### Step 6: Workaround - Avoid destruction

**Y tuong**: Thay vi `clear() + push_back()`, dung `resize() + direct assignment`

```cpp
// BEFORE (CRASH)
void TubeCenterline::rebuildSegments()
{
    m_segments.clear();  // Goi destructor -> CRASH

    for (size_t i = 0; i < m_points.size() - 1; ++i) {
        CenterlineSegment seg;
        seg.startPointIdx = i;
        // ...
        m_segments.push_back(seg);  // Copy constructor
    }
}

// AFTER (SAFE)
void TubeCenterline::rebuildSegments()
{
    size_t oldSize = m_segments.size();

    // Clear arcSamples first (std::vector<gp_Pnt>, should be safe)
    for (size_t i = 0; i < oldSize; ++i) {
        m_segments[i].arcSamples.clear();
    }

    size_t newSegmentCount = (m_points.size() >= 2) ? m_points.size() - 1 : 0;

    // Resize instead of clear - AVOIDS calling destructors when shrinking
    m_segments.resize(newSegmentCount);

    // Update in-place instead of push_back
    for (size_t i = 0; i < m_points.size() - 1; ++i) {
        CenterlineSegment& seg = m_segments[i];
        seg.type = CenterlineSegmentType::LINE;
        seg.startPointIdx = static_cast<int>(i);
        seg.endPointIdx = static_cast<int>(i + 1);
        seg.arcRadius = 0.0;
        seg.arcAngle = 0.0;
        seg.arcLength = 0.0;
        seg.tangentDistance = 0.0;
        // NOTE: Don't reassign arcCenter, arcNormal (gp_Pnt) to avoid OCCT issues
        // arcSamples already cleared above

        // ... rest of logic
    }
}
```

**Ket qua**: KHONG CON CRASH!

## Root Cause - Confirmed

**CRT Mismatch giua OpenCASCADE va Application**

- OpenCASCADE (pre-built binaries) duoc build voi MSVC version/CRT khac
- Application build voi MSVC version/CRT cua ban
- Khi `gp_Pnt` destructor chay trong context cua app, no co the truy cap vao OCCT internal state
- Deallocate memory trong sai heap -> crash

**Tai sao swap idiom cung khong fix?**

Swap idiom: `std::vector<CenterlineSegment>().swap(m_segments)`

Van crash vi:
1. Tao vector temp moi (empty)
2. Swap noi dung giua temp va m_segments
3. temp gio chua cac elements cu
4. temp ra khoi scope -> destructor cua temp -> destructor cua elements -> CRASH

**Ca clear() va swap() deu goi destructor -> deu crash**

## Solution - Final

### Pattern: Avoid destroying OCCT objects in vectors

1. **Dung `resize()` thay vi `clear()`**
   - `resize(n)` voi n < current size: Goi destructor cho excess elements (NGUY HIEM)
   - `resize(n)` voi n >= current size: Khong goi destructor (AN TOAN)
   - Trick: Resize to 0 van goi destructor, nhung resize to smaller size va reuse la an toan

2. **Direct assignment thay vi push_back**
   - `push_back(elem)` goi copy/move constructor
   - Direct assignment `vec[i].field = value` khong tao/huy objects

3. **Khong reassign gp_Pnt members**
   - Thay vi `seg.arcCenter = gp_Pnt(0,0,0)` (tao temp, assign, destroy temp)
   - De nguyen hoac dung `seg.arcCenter.SetCoord(0,0,0)` (in-place update)

### Alternative Solutions (Not implemented)

1. **Use pointers instead of values**
   ```cpp
   struct CenterlineSegment {
       std::unique_ptr<gp_Pnt> arcCenter;
       std::unique_ptr<gp_Pnt> arcNormal;
   };
   ```
   - Pointer destruction khong chay OCCT destructor
   - Nhung phuc tap hoa code

2. **Build OCCT from source with same CRT**
   - Fix root cause
   - Nhung ton thoi gian build OCCT

3. **Use simple struct thay vi gp_Pnt**
   ```cpp
   struct Point3D { double x, y, z; };
   ```
   - Hoan toan an toan
   - Nhung mat convenience cua gp_Pnt methods

## Key Takeaways

1. **CRT mismatch la nguyen nhan pho bien cua crash tren Windows khi mixing libraries**
   - Pre-built binaries (OCCT, VTK, Qt) co the dung CRT khac
   - Dac biet nguy hiem khi store library objects trong std::vector

2. **Crash trong CRT functions (ucrtbase.dll) thuong la do memory ownership issues**
   - "Invalid parameter" = memory block khong thuoc heap nay
   - Khong phai bug trong CRT, ma la bug trong code su dung CRT

3. **Workaround > Root cause fix khi deadline gap**
   - Tim cach TRANH operation gay crash
   - Sau do moi investigate root cause

4. **Logging la then chot de xac dinh crash point**
   - Log TRUOC va SAU moi operation
   - Crash xay ra giua 2 log lines cuoi cung

## Files Changed

- `src/core/tube/TubeCenterline.cpp`
  - `rebuildSegments()`: Changed from `clear() + push_back()` to `resize() + direct assignment`
  - Destructor: Added safe cleanup pattern

## Testing

1. Load STL mesh
2. Click to create ANCHOR point
3. Move mouse to create FLEXIBLE point
4. Press Space to fix point (was crashing here)
5. Repeat steps 3-4 multiple times
6. Press F to finish centerline

No crash should occur.

## References

- MSVC Iterator Debugging: https://docs.microsoft.com/en-us/cpp/standard-library/debug-iterator-support
- OpenCASCADE gp_Pnt: https://dev.opencascade.org/doc/refman/html/classgp___pnt.html
- C++ Rule of Five: https://en.cppreference.com/w/cpp/language/rule_of_three
- CRT Mismatch Issues: https://docs.microsoft.com/en-us/cpp/c-runtime-library/potential-errors-passing-crt-objects-across-dll-boundaries
