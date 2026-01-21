// libs/TubeCAD.App/src/MainWindow.cpp
#include <TubeCAD/App/MainWindow.h>
#include <TubeCAD/App/DocumentManager.h>
#include <TubeCAD/App/Commands/CommandManager.h>
#include <TubeCAD/Viewer/Core/ViewerWidget.h>
#include <TubeCAD/UI/Panels/FeatureTreePanel.h>
#include <TubeCAD/UI/Panels/PropertyPanel.h>
#include <TubeCAD/UI/Toolbars/TubeToolbar.h>
#include <TubeCAD/UI/Toolbars/SketchToolbar.h>
#include <TubeCAD/Model/Documents/PartDocument.h>

#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QToolBar>
#include <QStatusBar>
#include <QDockWidget>
#include <QFileDialog>
#include <QMessageBox>
#include <QCloseEvent>
#include <QSettings>

namespace TubeCAD::App {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    m_documentManager = std::make_unique<DocumentManager>(this);
    m_commandManager = std::make_unique<CommandManager>(this);

    setupUI();
    setupMenus();
    setupToolbars();
    setupDockWidgets();
    setupStatusBar();
    setupConnections();

    // Restore window state
    QSettings settings("TubeCAD", "TubeCAD");
    restoreGeometry(settings.value("geometry").toByteArray());
    restoreState(settings.value("windowState").toByteArray());

    updateWindowTitle();
}

MainWindow::~MainWindow() {
    // Save window state
    QSettings settings("TubeCAD", "TubeCAD");
    settings.setValue("geometry", saveGeometry());
    settings.setValue("windowState", saveState());
}

Model::PartDocument* MainWindow::currentDocument() const {
    return dynamic_cast<Model::PartDocument*>(m_documentManager->currentDocument());
}

void MainWindow::setCurrentDocument(Model::PartDocument* document) {
    m_documentManager->setCurrentDocument(document);
    if (m_viewer) {
        m_viewer->setDocument(document);
    }
    if (m_featureTree) {
        m_featureTree->setDocument(document);
    }
    updateWindowTitle();
}

void MainWindow::setMode(AppMode mode) {
    if (m_currentMode != mode) {
        m_currentMode = mode;
        updateToolbarsForMode(mode);

        if (m_viewer) {
            switch (mode) {
                case AppMode::Normal:
                    m_viewer->setMode(Viewer::ViewerWidget::ViewerModeType::Normal);
                    break;
                case AppMode::Sketch:
                    m_viewer->setMode(Viewer::ViewerWidget::ViewerModeType::Sketch);
                    break;
                case AppMode::TubeDrawing:
                    m_viewer->setMode(Viewer::ViewerWidget::ViewerModeType::TubeDrawing);
                    break;
            }
        }

        onModeChanged(mode);
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (checkUnsavedChanges()) {
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::setupUI() {
    setWindowTitle("TubeCAD");
    resize(1280, 800);

    m_viewer = new Viewer::ViewerWidget(this);
    setCentralWidget(m_viewer);
}

void MainWindow::setupMenus() {
    // File menu
    m_fileMenu = menuBar()->addMenu(tr("&File"));

    auto* newAction = m_fileMenu->addAction(tr("&New Part"), this, &MainWindow::onNewPart);
    newAction->setShortcut(QKeySequence::New);

    auto* openAction = m_fileMenu->addAction(tr("&Open..."), this, &MainWindow::onOpen);
    openAction->setShortcut(QKeySequence::Open);

    m_recentFilesMenu = m_fileMenu->addMenu(tr("Recent Files"));

    m_fileMenu->addSeparator();

    auto* saveAction = m_fileMenu->addAction(tr("&Save"), this, &MainWindow::onSave);
    saveAction->setShortcut(QKeySequence::Save);

    auto* saveAsAction = m_fileMenu->addAction(tr("Save &As..."), this, &MainWindow::onSaveAs);
    saveAsAction->setShortcut(QKeySequence::SaveAs);

    m_fileMenu->addSeparator();

    m_fileMenu->addAction(tr("Export &STEP..."), this, &MainWindow::onExportSTEP);
    m_fileMenu->addAction(tr("Export ST&L..."), this, &MainWindow::onExportSTL);

    m_fileMenu->addSeparator();

    auto* exitAction = m_fileMenu->addAction(tr("E&xit"), this, &QMainWindow::close);
    exitAction->setShortcut(QKeySequence::Quit);

    // Edit menu
    m_editMenu = menuBar()->addMenu(tr("&Edit"));

    auto* undoAction = m_editMenu->addAction(tr("&Undo"), this, &MainWindow::onUndo);
    undoAction->setShortcut(QKeySequence::Undo);

    auto* redoAction = m_editMenu->addAction(tr("&Redo"), this, &MainWindow::onRedo);
    redoAction->setShortcut(QKeySequence::Redo);

    m_editMenu->addSeparator();

    auto* deleteAction = m_editMenu->addAction(tr("&Delete"), this, &MainWindow::onDelete);
    deleteAction->setShortcut(QKeySequence::Delete);

    // View menu
    m_viewMenu = menuBar()->addMenu(tr("&View"));

    auto* fitAllAction = m_viewMenu->addAction(tr("Fit &All"), this, &MainWindow::onFitAll);
    fitAllAction->setShortcut(Qt::Key_F);

    m_viewMenu->addSeparator();

    auto* toggleMeshAction = m_viewMenu->addAction(tr("Show &Mesh"), this, &MainWindow::onToggleMesh);
    toggleMeshAction->setCheckable(true);
    toggleMeshAction->setChecked(true);

    auto* toggleDatumAction = m_viewMenu->addAction(tr("Show &Datum"), this, &MainWindow::onToggleDatum);
    toggleDatumAction->setCheckable(true);
    toggleDatumAction->setChecked(true);

    // Tube menu
    m_tubeMenu = menuBar()->addMenu(tr("&Tube"));

    m_tubeMenu->addAction(tr("&New Tube"), this, &MainWindow::onNewTube);
    m_tubeMenu->addAction(tr("&Edit Tube"), this, &MainWindow::onEditTube);
    m_tubeMenu->addSeparator();
    m_tubeMenu->addAction(tr("&Build All"), this, &MainWindow::onBuildAll);
    m_tubeMenu->addAction(tr("&Trim Intersections"), this, &MainWindow::onTrimIntersections);
    m_tubeMenu->addAction(tr("&Detect Nodes"), this, &MainWindow::onDetectNodes);
    m_tubeMenu->addSeparator();
    m_tubeMenu->addAction(tr("E&xport Bend Data..."), this, &MainWindow::onExportBendData);

    // Help menu
    m_helpMenu = menuBar()->addMenu(tr("&Help"));
    m_helpMenu->addAction(tr("&About TubeCAD"), this, [this]() {
        QMessageBox::about(this, tr("About TubeCAD"),
            tr("TubeCAD - Tube Design Application\n\n"
               "7-Layer Parametric CAD Architecture"));
    });
}

void MainWindow::setupToolbars() {
    // File toolbar
    m_fileToolbar = addToolBar(tr("File"));
    m_fileToolbar->addAction(tr("New"), this, &MainWindow::onNewPart);
    m_fileToolbar->addAction(tr("Open"), this, &MainWindow::onOpen);
    m_fileToolbar->addAction(tr("Save"), this, &MainWindow::onSave);

    // View toolbar
    m_viewToolbar = addToolBar(tr("View"));
    m_viewToolbar->addAction(tr("Fit All"), this, &MainWindow::onFitAll);

    // Tube toolbar
    m_tubeToolbar = new UI::TubeToolbar(this);
    addToolBar(m_tubeToolbar);

    connect(m_tubeToolbar, &UI::TubeToolbar::newTubeRequested, this, &MainWindow::onNewTube);
    connect(m_tubeToolbar, &UI::TubeToolbar::finishTubeRequested, this, &MainWindow::onFinishTube);
    connect(m_tubeToolbar, &UI::TubeToolbar::cancelTubeRequested, this, &MainWindow::onCancelTube);
    connect(m_tubeToolbar, &UI::TubeToolbar::buildAllRequested, this, &MainWindow::onBuildAll);

    // Sketch toolbar
    m_sketchToolbar = new UI::SketchToolbar(this);
    addToolBar(m_sketchToolbar);
    m_sketchToolbar->hide();  // Hidden by default
}

void MainWindow::setupDockWidgets() {
    // Feature tree
    m_featureTree = new UI::FeatureTreePanel(this);
    addDockWidget(Qt::LeftDockWidgetArea, m_featureTree);

    connect(m_featureTree, &UI::FeatureTreePanel::featureSelected,
            this, &MainWindow::onSelectionChanged);

    // Property panel
    m_propertyPanel = new UI::PropertyPanel(this);
    addDockWidget(Qt::RightDockWidgetArea, m_propertyPanel);
}

void MainWindow::setupStatusBar() {
    statusBar()->showMessage(tr("Ready"));
}

void MainWindow::setupConnections() {
    connect(m_documentManager.get(), &DocumentManager::currentDocumentChanged,
            this, [this](Model::IDocument* doc) {
        auto* partDoc = dynamic_cast<Model::PartDocument*>(doc);
        if (m_viewer) m_viewer->setDocument(partDoc);
        if (m_featureTree) m_featureTree->setDocument(partDoc);
        updateWindowTitle();
    });

    connect(m_commandManager.get(), &CommandManager::undoAvailableChanged,
            this, [this](bool available) {
        // Update undo action state
        Q_UNUSED(available);
    });
}

void MainWindow::updateWindowTitle() {
    QString title = "TubeCAD";
    if (auto* doc = currentDocument()) {
        title = doc->name() + " - TubeCAD";
        if (doc->isModified()) {
            title = "* " + title;
        }
    }
    setWindowTitle(title);
}

void MainWindow::updateToolbarsForMode(AppMode mode) {
    switch (mode) {
        case AppMode::Normal:
            m_tubeToolbar->show();
            m_sketchToolbar->hide();
            break;
        case AppMode::Sketch:
            m_tubeToolbar->hide();
            m_sketchToolbar->show();
            break;
        case AppMode::TubeDrawing:
            m_tubeToolbar->show();
            m_tubeToolbar->setDrawingMode(true);
            m_sketchToolbar->hide();
            break;
    }
}

bool MainWindow::checkUnsavedChanges() {
    for (auto* doc : m_documentManager->documents()) {
        if (doc->isModified()) {
            auto result = QMessageBox::question(this, tr("Unsaved Changes"),
                tr("Document '%1' has unsaved changes. Save before closing?").arg(doc->name()),
                QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

            if (result == QMessageBox::Cancel) {
                return false;
            } else if (result == QMessageBox::Save) {
                if (!m_documentManager->save(doc)) {
                    return false;
                }
            }
        }
    }
    return true;
}

// Slot implementations
void MainWindow::onNewPart() {
    m_documentManager->newPart();
    updateWindowTitle();
}

void MainWindow::onOpen() {
    QString path = QFileDialog::getOpenFileName(this, tr("Open File"),
        QString(), tr("TubeCAD Files (*.tcpart *.json);;All Files (*)"));
    if (!path.isEmpty()) {
        m_documentManager->open(path);
    }
}

void MainWindow::onSave() {
    if (auto* doc = currentDocument()) {
        if (doc->filePath().isEmpty()) {
            onSaveAs();
        } else {
            m_documentManager->save(doc);
        }
    }
}

void MainWindow::onSaveAs() {
    if (auto* doc = currentDocument()) {
        QString path = QFileDialog::getSaveFileName(this, tr("Save File"),
            QString(), tr("TubeCAD Files (*.tcpart);;All Files (*)"));
        if (!path.isEmpty()) {
            m_documentManager->saveAs(doc, path);
        }
    }
}

void MainWindow::onExportSTEP() {
    if (auto* doc = currentDocument()) {
        QString path = QFileDialog::getSaveFileName(this, tr("Export STEP"),
            QString(), tr("STEP Files (*.step *.stp)"));
        if (!path.isEmpty()) {
            doc->exportSTEP(path);
        }
    }
}

void MainWindow::onExportSTL() {
    if (auto* doc = currentDocument()) {
        QString path = QFileDialog::getSaveFileName(this, tr("Export STL"),
            QString(), tr("STL Files (*.stl)"));
        if (!path.isEmpty()) {
            doc->exportSTL(path);
        }
    }
}

void MainWindow::onRecentFile() {
    if (auto* action = qobject_cast<QAction*>(sender())) {
        m_documentManager->open(action->data().toString());
    }
}

void MainWindow::onUndo() {
    m_commandManager->undo();
}

void MainWindow::onRedo() {
    m_commandManager->redo();
}

void MainWindow::onDelete() {
    if (m_featureTree) {
        int featureId = m_featureTree->selectedFeatureId();
        if (featureId >= 0) {
            if (auto* doc = currentDocument()) {
                doc->removeFeature(featureId);
            }
        }
    }
}

void MainWindow::onNewTube() {
    if (auto* doc = currentDocument()) {
        doc->addTube();
        setMode(AppMode::TubeDrawing);
    }
}

void MainWindow::onEditTube() {
    setMode(AppMode::TubeDrawing);
}

void MainWindow::onFinishTube() {
    setMode(AppMode::Normal);
    m_tubeToolbar->setDrawingMode(false);
}

void MainWindow::onCancelTube() {
    setMode(AppMode::Normal);
    m_tubeToolbar->setDrawingMode(false);
}

void MainWindow::onBuildAll() {
    if (auto* doc = currentDocument()) {
        doc->buildAllTubes();
        if (m_viewer) m_viewer->refresh();
    }
}

void MainWindow::onTrimIntersections() {
    // TODO: Implement
    statusBar()->showMessage(tr("Trim intersections not yet implemented"));
}

void MainWindow::onDetectNodes() {
    // TODO: Implement
    statusBar()->showMessage(tr("Detect nodes not yet implemented"));
}

void MainWindow::onExportBendData() {
    // TODO: Implement
    QString path = QFileDialog::getSaveFileName(this, tr("Export Bend Data"),
        QString(), tr("CSV Files (*.csv)"));
    if (!path.isEmpty()) {
        statusBar()->showMessage(tr("Export bend data not yet implemented"));
    }
}

void MainWindow::onFitAll() {
    if (m_viewer) {
        m_viewer->fitAll();
    }
}

void MainWindow::onSetView(int viewIndex) {
    if (!m_viewer) return;

    switch (viewIndex) {
        case 0: m_viewer->setViewFront(); break;
        case 1: m_viewer->setViewBack(); break;
        case 2: m_viewer->setViewLeft(); break;
        case 3: m_viewer->setViewRight(); break;
        case 4: m_viewer->setViewTop(); break;
        case 5: m_viewer->setViewBottom(); break;
        case 6: m_viewer->setViewIsometric(); break;
    }
}

void MainWindow::onToggleMesh() {
    if (m_viewer) {
        m_viewer->setMeshVisible(!m_viewer->isMeshVisible());
    }
}

void MainWindow::onToggleDatum() {
    if (m_viewer) {
        m_viewer->setDatumVisible(!m_viewer->isDatumVisible());
    }
}

void MainWindow::onModeChanged(AppMode mode) {
    QString modeStr;
    switch (mode) {
        case AppMode::Normal: modeStr = tr("Normal"); break;
        case AppMode::Sketch: modeStr = tr("Sketch"); break;
        case AppMode::TubeDrawing: modeStr = tr("Tube Drawing"); break;
    }
    statusBar()->showMessage(tr("Mode: %1").arg(modeStr));
}

void MainWindow::onDocumentModified() {
    updateWindowTitle();
}

void MainWindow::onSelectionChanged() {
    if (m_featureTree && m_propertyPanel) {
        int featureId = m_featureTree->selectedFeatureId();
        if (auto* doc = currentDocument()) {
            auto* feature = doc->feature(featureId);
            m_propertyPanel->setFeature(feature);
        }
    }
}

} // namespace TubeCAD::App
