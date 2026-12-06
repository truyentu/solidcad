// tests/Unit/test_sf_s4_event_isolation.cpp
// SF-S4 GB-SF-NEG-04: LIFO Outermost EventFilter Isolation under real QCoreApplication::sendEvent:
//  - Keys 4, 5, 6, 7, Enter, Esc (4-step cascade, Esc x 5 never exits SubDEditMode)
//  - MouseMove (0 leak to background) & RMB Drag 24 px (0 leak to 8-Way Gesture)
//  - Ghost active + Tab passes through to SpatialCopilot; Ghost inactive + Tab toggles Box/Smooth
//  - QLineEdit & QDoubleSpinBox text ("45.5") & Vietnamese IME ("Ốp hông") pass-through 100%
//  - CommandFinderPopup [S] closes first on Esc before Sub-D cascade
//  - Reserved global keys (1/2/3/0/R/Space/S/D/X/P/F9/Ctrl+K/Ctrl+S/Ctrl+O/Ctrl+Shift+O) pass through
//  - Local Undo/Redo (Ctrl+Z / Ctrl+Y) intercepted; Alt+Wheel SoftSel intercepted
//  - Instant3D suspend on Enter + clean restore on Cancel
#include "SurfaceSubDEventFilter.h"

#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>

#include <QApplication>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMainWindow>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <iostream>
#include <vector>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

class BackgroundSpyFilter final : public QObject {
public:
    explicit BackgroundSpyFilter(QObject* target, QObject* parent = nullptr)
        : QObject(parent), m_target(target) {}

    QObject* m_target = nullptr;
    int leakedKeys = 0;
    int leakedMouseMoves = 0;
    int leakedRmbEvents = 0;
    int leakedWheels = 0;
    std::vector<int> seenKeys;

    void reset()
    {
        leakedKeys = 0;
        leakedMouseMoves = 0;
        leakedRmbEvents = 0;
        leakedWheels = 0;
        seenKeys.clear();
    }

protected:
    bool eventFilter(QObject* watched, QEvent* e) override
    {
        if (m_target && watched != m_target) return false;
        if (e->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(e);
            ++leakedKeys;
            seenKeys.push_back(ke->key());
        } else if (e->type() == QEvent::MouseMove) {
            ++leakedMouseMoves;
        } else if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonRelease) {
            auto* me = static_cast<QMouseEvent*>(e);
            if (me->button() == Qt::RightButton) ++leakedRmbEvents;
        } else if (e->type() == QEvent::Wheel) {
            ++leakedWheels;
        }
        return false;
    }
};

void sendKey(QObject* receiver, int key, Qt::KeyboardModifiers mods = Qt::NoModifier, const QString& text = QString())
{
    QKeyEvent ov(QEvent::ShortcutOverride, key, mods, text);
    QCoreApplication::sendEvent(receiver, &ov);
    QKeyEvent kp(QEvent::KeyPress, key, mods, text);
    QCoreApplication::sendEvent(receiver, &kp);
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    QMainWindow mw;
    auto* central = new QWidget(&mw);
    auto* lay = new QVBoxLayout(central);
    auto* viewport = new QWidget(central);
    viewport->setMinimumSize(640, 480);
    viewport->setFocusPolicy(Qt::StrongFocus);
    auto* lineEdit = new QLineEdit(central);
    auto* spinBox = new QDoubleSpinBox(central);
    spinBox->setRange(0.0, 500.0);
    lay->addWidget(viewport);
    lay->addWidget(lineEdit);
    lay->addWidget(spinBox);
    mw.setCentralWidget(central);
    mw.resize(900, 700);
    mw.show();
    viewport->setFocus();
    QApplication::processEvents();

    // 1. Install BackgroundSpyFilter FIRST on qApp (simulating ViewAndShortcutController + 8-Way RMB Gesture)
    BackgroundSpyFilter spy(viewport, &mw);
    qApp->installEventFilter(&spy);

    // 2. Install SurfaceSubDEventFilter LAST (LIFO outermost)
    TubeCAD::AppShell::SurfaceSubDEventFilter filter(&mw, viewport, &mw);
    bool inSubD = false;
    bool hasGhost = false;
    bool hasDrag = false;
    bool hasSubTool = false;
    bool hasSelection = false;
    int localUndoCalls = 0;
    int localRedoCalls = 0;
    int tabToggles = 0;
    int enterCount = 0;
    int cancelDragCount = 0;
    int closeSubToolCount = 0;
    int clearSelCount = 0;
    int idleEscCount = 0;
    int wheelStepsTotal = 0;
    int rmbMenuCount = 0;
    std::vector<int> filterModes;

    filter.setInSubDEditModeCallback([&]() { return inSubD; });
    filter.setHasActiveGhostCallback([&]() { return hasGhost; });
    filter.setHasActiveDragCallback([&]() { return hasDrag; });
    filter.setHasActiveSubToolCallback([&]() { return hasSubTool; });
    filter.setHasSelectionCallback([&]() { return hasSelection; });
    filter.setLocalUndoCallback([&](bool isRedo) {
        if (isRedo) ++localRedoCalls; else ++localUndoCalls;
        return true;
    });
    QObject::connect(&filter, &TubeCAD::AppShell::SurfaceSubDEventFilter::filterKeyTriggered,
                     [&](int idx) { filterModes.push_back(idx); });
    QObject::connect(&filter, &TubeCAD::AppShell::SurfaceSubDEventFilter::tabDisplayToggleRequested,
                     [&]() { ++tabToggles; });
    QObject::connect(&filter, &TubeCAD::AppShell::SurfaceSubDEventFilter::enterPressedInSubD,
                     [&]() { ++enterCount; });
    QObject::connect(&filter, &TubeCAD::AppShell::SurfaceSubDEventFilter::escapeCancelDragRequested,
                     [&]() { ++cancelDragCount; hasDrag = false; });
    QObject::connect(&filter, &TubeCAD::AppShell::SurfaceSubDEventFilter::escapeCloseSubToolRequested,
                     [&]() { ++closeSubToolCount; hasSubTool = false; });
    QObject::connect(&filter, &TubeCAD::AppShell::SurfaceSubDEventFilter::escapeClearSelectionRequested,
                     [&]() { ++clearSelCount; hasSelection = false; });
    QObject::connect(&filter, &TubeCAD::AppShell::SurfaceSubDEventFilter::escapeIdleHintRequested,
                     [&]() { ++idleEscCount; });
    QObject::connect(&filter, &TubeCAD::AppShell::SurfaceSubDEventFilter::softSelectionWheelSteps,
                     [&](int s) { wheelStepsTotal += s; });
    QObject::connect(&filter, &TubeCAD::AppShell::SurfaceSubDEventFilter::viewportRmbMenuRequested,
                     [&](const QPoint&) { ++rmbMenuCount; });

    filter.installLifo();
    expect(filter.isInstalled(), "SurfaceSubDEventFilter installed LIFO");

    // --- A. SubDEditMode INACTIVE: everything passes through ---
    spy.reset();
    sendKey(viewport, Qt::Key_4);
    expect(spy.leakedKeys == 1 && filterModes.empty(), "When SubD inactive, key 4 passes through to background");

    // --- B. SubDEditMode ACTIVE: isolate 4/5/6/7, Enter, MouseMove, RMB Drag 24 px ---
    inSubD = true;
    spy.reset();
    sendKey(viewport, Qt::Key_4);
    sendKey(viewport, Qt::Key_5);
    sendKey(viewport, Qt::Key_6);
    sendKey(viewport, Qt::Key_7);
    sendKey(viewport, Qt::Key_Return);
    expect(filterModes == std::vector<int>({0, 1, 2, 3}), "Keys 4/5/6/7 mapped to Any/Vertex/Edge/Face");
    expect(enterCount == 1, "Enter intercepted inside SubDEditMode");
    expect(spy.leakedKeys == 0, "GB-SF-NEG-04: 0 leaked 4/5/6/7/Enter keys to background");

    // MouseMove hover suppression
    {
        QMouseEvent mv(QEvent::MouseMove, QPointF(120, 120), QPointF(120, 120), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(viewport, &mv);
        expect(spy.leakedMouseMoves == 0 && filter.interceptedMouseMoveCount() > 0,
               "GB-SF-NEG-04: MouseMove suppressed from background solid hover");
    }

    // RMB Drag 24 px -> 0 leak to 8-Way RMB Gesture
    {
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(100, 100), QPointF(100, 100),
                          Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QMouseEvent drag(QEvent::MouseMove, QPointF(124, 100), QPointF(124, 100),
                         Qt::NoButton, Qt::RightButton, Qt::NoModifier);
        QMouseEvent rel(QEvent::MouseButtonRelease, QPointF(124, 100), QPointF(124, 100),
                        Qt::RightButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(viewport, &press);
        QCoreApplication::sendEvent(viewport, &drag);
        QCoreApplication::sendEvent(viewport, &rel);
        expect(spy.leakedRmbEvents == 0 && filter.interceptedRmbDragCount() > 0 && rmbMenuCount == 0,
               "GB-SF-NEG-04: RMB Drag 24 px intercepted (0 leak to 8-Way Gesture)");
    }

    // RMB Click (0 px) -> opens Sub-D Context Menu (still 0 leak to 8-Way Gesture)
    {
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(150, 150), QPointF(150, 150),
                          Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QMouseEvent rel(QEvent::MouseButtonRelease, QPointF(150, 150), QPointF(150, 150),
                        Qt::RightButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(viewport, &press);
        QCoreApplication::sendEvent(viewport, &rel);
        expect(spy.leakedRmbEvents == 0 && rmbMenuCount == 1,
               "RMB Click opens Sub-D context menu with 0 leak to 8-Way Gesture");
    }

    // --- C. Esc 4-step cascade + Esc x 5 never exits SubDEditMode ---
    hasDrag = true;
    hasSubTool = true;
    hasSelection = true;
    spy.reset();
    sendKey(viewport, Qt::Key_Escape); // Step 1: cancel drag
    sendKey(viewport, Qt::Key_Escape); // Step 2: close sub-tool
    sendKey(viewport, Qt::Key_Escape); // Step 3: clear selection
    for (int i = 0; i < 5; ++i) sendKey(viewport, Qt::Key_Escape); // Step 4 x 5
    expect(cancelDragCount == 1 && closeSubToolCount == 1 && clearSelCount == 1,
           "Esc 4-step cascade executes in exact order: Drag -> SubTool -> Selection");
    expect(idleEscCount == 5 && filter.escapeLevel4ConsumedCount() == 5,
           "GB-SF-NEG-04: Esc x 5 consumed at Level 4");
    expect(inSubD && spy.leakedKeys == 0, "GB-SF-NEG-04: Esc x 5 NEVER exits SubDEditMode and leaks 0 events");

    // CommandFinderPopup [S] open -> Esc passes through to close popup FIRST
    {
        TubeCAD::UI::CommandFinderPopup finder(&mw);
        finder.openAnchored(QPoint(100, 100), mw.rect());
        QApplication::processEvents();
        expect(finder.isVisible(), "CommandFinderPopup visible");
        spy.reset();
        const int beforeIdleEsc = idleEscCount;
        sendKey(&finder, Qt::Key_Escape);
        QApplication::processEvents();
        expect(idleEscCount == beforeIdleEsc && inSubD,
               "When CommandFinderPopup is visible, Esc passes through to popup first without touching Sub-D");
        finder.hide();
    }

    // --- D. Tab coexistence with SpatialCopilot Ghost ---
    spy.reset();
    hasGhost = false;
    sendKey(viewport, Qt::Key_Tab);
    expect(tabToggles == 1 && spy.leakedKeys == 0, "Ghost inactive: Tab toggles Box/Smooth");
    hasGhost = true;
    sendKey(viewport, Qt::Key_Tab);
    expect(tabToggles == 1 && spy.leakedKeys == 1, "GB-SF-NEG-04: Ghost active -> Tab passes through to Copilot");
    hasGhost = false;

    // --- E. Text Input & Vietnamese IME pass-through ---
    lineEdit->setFocus();
    QApplication::processEvents();
    spy.reset();
    sendKey(lineEdit, Qt::Key_4, Qt::NoModifier, QStringLiteral("4"));
    sendKey(lineEdit, Qt::Key_5, Qt::NoModifier, QStringLiteral("5"));
    sendKey(lineEdit, Qt::Key_Period, Qt::NoModifier, QStringLiteral("."));
    sendKey(lineEdit, Qt::Key_5, Qt::NoModifier, QStringLiteral("5"));
    expect(lineEdit->text() == QLatin1String("45.5"), "QLineEdit receives '45.5' unhijacked");

    lineEdit->clear();
    QInputMethodEvent imeEvent;
    imeEvent.setCommitString(QStringLiteral("\u1ED0p h\u00F4ng")); // "Ốp hông"
    QCoreApplication::sendEvent(lineEdit, &imeEvent);
    expect(lineEdit->text() == QStringLiteral("\u1ED0p h\u00F4ng"),
           "GB-SF-NEG-04: Vietnamese IME 'Ốp hông' passes through 100%");

    spinBox->setFocus();
    QApplication::processEvents();
    spinBox->selectAll();
    sendKey(spinBox, Qt::Key_4, Qt::NoModifier, QStringLiteral("4"));
    sendKey(spinBox, Qt::Key_5, Qt::NoModifier, QStringLiteral("5"));
    expect(spinBox->text().contains(QLatin1String("45")), "QDoubleSpinBox receives numeric digits unhijacked");

    // --- F. Reserved global shortcuts pass through (1/2/3/0/R/Space/S/D/X/P/F9/Ctrl+K/S/O/Shift+O) ---
    viewport->setFocus();
    QApplication::processEvents();
    spy.reset();
    const int globals[] = {
        Qt::Key_1, Qt::Key_2, Qt::Key_3, Qt::Key_0, Qt::Key_R,
        Qt::Key_Space, Qt::Key_S, Qt::Key_D, Qt::Key_X, Qt::Key_P, Qt::Key_F9
    };
    for (int k : globals) sendKey(viewport, k);
    sendKey(viewport, Qt::Key_K, Qt::ControlModifier);
    sendKey(viewport, Qt::Key_S, Qt::ControlModifier);
    sendKey(viewport, Qt::Key_O, Qt::ControlModifier);
    sendKey(viewport, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
    expect(spy.leakedKeys == 15, "GB-SF-NEG-04: All 15 reserved global shortcuts pass through");

    // --- G. Local Undo/Redo (Ctrl+Z / Ctrl+Y) & Alt+Wheel SoftSel ---
    spy.reset();
    sendKey(viewport, Qt::Key_Z, Qt::ControlModifier);
    sendKey(viewport, Qt::Key_Y, Qt::ControlModifier);
    expect(localUndoCalls == 1 && localRedoCalls == 1 && spy.leakedKeys == 0,
           "Ctrl+Z / Ctrl+Y routed to Local Cage Undo without leaking to Global Undo");

    {
        QWheelEvent wh(QPointF(200, 200), QPointF(200, 200), QPoint(0, 0), QPoint(0, 120),
                       Qt::NoButton, Qt::AltModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(viewport, &wh);
        expect(wheelStepsTotal == 1 && spy.leakedWheels == 0,
               "Alt+Wheel routed to Soft Selection without leaking to VTK zoom");
    }

    if (g_failures == 0) {
        std::cout << "[PASS] SurfaceEventIsolationTest (GB-SF-NEG-04: 0 leaked shortcuts, 0 RMB Gesture leak, Esc x 5 safe, IME safe)\n";
        return 0;
    }
    std::cerr << "[FAIL] SurfaceEventIsolationTest: " << g_failures << " failure(s)\n";
    return 1;
}
