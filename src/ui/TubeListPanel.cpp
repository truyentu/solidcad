/**
 * @file TubeListPanel.cpp
 * @brief Implementation of tube list panel
 */

#include "TubeListPanel.h"
#include "../core/occt/RollCageProject.h"
#include "../viewer/MultiTubeManager.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QToolBar>
#include <QMenu>
#include <QAction>
#include <QIcon>
#include <QMessageBox>

TubeListPanel::TubeListPanel(QWidget* parent)
    : QWidget(parent)
{
    setupUI();
    setupConnections();
    createContextMenu();
}

TubeListPanel::~TubeListPanel()
{
}

void TubeListPanel::setupUI()
{
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Toolbar
    m_toolbar = new QToolBar(this);
    m_toolbar->setIconSize(QSize(16, 16));

    m_addBtn = new QPushButton("+");
    m_addBtn->setToolTip(tr("Add New Tube (empty)"));
    m_addBtn->setFixedSize(24, 24);
    m_addBtn->setVisible(false);  // Hidden - use Pick workflow instead
    m_toolbar->addWidget(m_addBtn);

    m_drawBtn = new QPushButton("Pick");
    m_drawBtn->setToolTip(tr("Pick points on mesh to create tube centerline"));
    m_drawBtn->setFixedSize(40, 24);
    m_toolbar->addWidget(m_drawBtn);

    m_finishBtn = new QPushButton("Finish");
    m_finishBtn->setToolTip(tr("Finish drawing centerline (F key)"));
    m_finishBtn->setFixedSize(45, 24);
    m_finishBtn->setEnabled(false);
    m_toolbar->addWidget(m_finishBtn);

    m_toolbar->addSeparator();

    // Phase 2 buttons for tube sections
    m_straightBtn = new QPushButton("Str");
    m_straightBtn->setToolTip(tr("Add straight section between selected TANGENT points"));
    m_straightBtn->setFixedSize(32, 24);
    m_straightBtn->setEnabled(false);
    m_toolbar->addWidget(m_straightBtn);

    m_arcBtn = new QPushButton("Arc");
    m_arcBtn->setToolTip(tr("Add arc section between selected TANGENT points"));
    m_arcBtn->setFixedSize(32, 24);
    m_arcBtn->setEnabled(false);
    m_toolbar->addWidget(m_arcBtn);

    m_removeBtn = new QPushButton("-");
    m_removeBtn->setToolTip(tr("Remove Selected Tube"));
    m_removeBtn->setFixedSize(24, 24);
    m_removeBtn->setEnabled(false);
    m_toolbar->addWidget(m_removeBtn);

    m_toolbar->addSeparator();

    m_duplicateBtn = new QPushButton("D");
    m_duplicateBtn->setToolTip(tr("Duplicate Selected Tube"));
    m_duplicateBtn->setFixedSize(24, 24);
    m_duplicateBtn->setEnabled(false);
    m_toolbar->addWidget(m_duplicateBtn);

    m_toolbar->addSeparator();

    m_moveUpBtn = new QPushButton("^");
    m_moveUpBtn->setToolTip(tr("Move Up"));
    m_moveUpBtn->setFixedSize(24, 24);
    m_moveUpBtn->setEnabled(false);
    m_toolbar->addWidget(m_moveUpBtn);

    m_moveDownBtn = new QPushButton("v");
    m_moveDownBtn->setToolTip(tr("Move Down"));
    m_moveDownBtn->setFixedSize(24, 24);
    m_moveDownBtn->setEnabled(false);
    m_toolbar->addWidget(m_moveDownBtn);

    mainLayout->addWidget(m_toolbar);

    // List widget
    m_listWidget = new QListWidget(this);
    m_listWidget->setSelectionMode(QAbstractItemView::SingleSelection);
    m_listWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    m_listWidget->setAlternatingRowColors(true);

    mainLayout->addWidget(m_listWidget);
}

void TubeListPanel::setupConnections()
{
    // List interactions
    connect(m_listWidget, &QListWidget::itemSelectionChanged,
            this, &TubeListPanel::onItemSelectionChanged);
    connect(m_listWidget, &QListWidget::itemDoubleClicked,
            this, &TubeListPanel::onItemDoubleClicked);
    connect(m_listWidget, &QListWidget::customContextMenuRequested,
            this, &TubeListPanel::onContextMenuRequested);

    // Buttons
    connect(m_addBtn, &QPushButton::clicked,
            this, &TubeListPanel::onAddTubeClicked);
    connect(m_drawBtn, &QPushButton::clicked,
            this, [this]() { emit drawTubeRequested(); });
    connect(m_finishBtn, &QPushButton::clicked,
            this, [this]() { emit finishTubeRequested(); });
    connect(m_straightBtn, &QPushButton::clicked,
            this, [this]() { emit addStraightSectionRequested(); });
    connect(m_arcBtn, &QPushButton::clicked,
            this, [this]() { emit addArcSectionRequested(); });
    connect(m_removeBtn, &QPushButton::clicked,
            this, &TubeListPanel::onRemoveTubeClicked);
    connect(m_duplicateBtn, &QPushButton::clicked,
            this, &TubeListPanel::onDuplicateTubeClicked);
    connect(m_moveUpBtn, &QPushButton::clicked,
            this, &TubeListPanel::onMoveUpClicked);
    connect(m_moveDownBtn, &QPushButton::clicked,
            this, &TubeListPanel::onMoveDownClicked);
}

void TubeListPanel::createContextMenu()
{
    m_contextMenu = new QMenu(this);

    QAction* editAction = m_contextMenu->addAction(tr("Edit"));
    connect(editAction, &QAction::triggered, [this]() {
        int id = selectedTubeId();
        if (id >= 0) emit editTubeRequested(id);
    });

    QAction* renameAction = m_contextMenu->addAction(tr("Rename"));
    connect(renameAction, &QAction::triggered, [this]() {
        int id = selectedTubeId();
        if (id >= 0) emit renameTubeRequested(id);
    });

    m_contextMenu->addSeparator();

    QAction* duplicateAction = m_contextMenu->addAction(tr("Duplicate"));
    connect(duplicateAction, &QAction::triggered, [this]() {
        int id = selectedTubeId();
        if (id >= 0) emit duplicateTubeRequested(id);
    });

    m_contextMenu->addSeparator();

    // Export submenu
    QMenu* exportMenu = m_contextMenu->addMenu(tr("Export"));

    QAction* exportStepAction = exportMenu->addAction(tr("Export as STEP..."));
    connect(exportStepAction, &QAction::triggered, [this]() {
        int id = selectedTubeId();
        if (id >= 0) emit exportTubeSTEPRequested(id);
    });

    QAction* exportStlAction = exportMenu->addAction(tr("Export as STL..."));
    connect(exportStlAction, &QAction::triggered, [this]() {
        int id = selectedTubeId();
        if (id >= 0) emit exportTubeSTLRequested(id);
    });

    QAction* exportIgesAction = exportMenu->addAction(tr("Export as IGES..."));
    connect(exportIgesAction, &QAction::triggered, [this]() {
        int id = selectedTubeId();
        if (id >= 0) emit exportTubeIGESRequested(id);
    });

    m_contextMenu->addSeparator();

    QAction* visibilityAction = m_contextMenu->addAction(tr("Toggle Visibility"));
    connect(visibilityAction, &QAction::triggered, [this]() {
        int id = selectedTubeId();
        if (id >= 0) emit toggleVisibilityRequested(id);
    });

    QAction* rebuildAction = m_contextMenu->addAction(tr("Rebuild"));
    connect(rebuildAction, &QAction::triggered, [this]() {
        int id = selectedTubeId();
        if (id >= 0) emit rebuildTubeRequested(id);
    });

    m_contextMenu->addSeparator();

    QAction* removeAction = m_contextMenu->addAction(tr("Remove"));
    connect(removeAction, &QAction::triggered, [this]() {
        int id = selectedTubeId();
        if (id >= 0) emit removeTubeRequested(id);
    });
}

void TubeListPanel::setProject(RollCageProject* project)
{
    if (m_project) {
        disconnect(m_project, nullptr, this, nullptr);
    }

    m_project = project;

    if (m_project) {
        connect(m_project, &RollCageProject::tubeAdded,
                this, &TubeListPanel::onTubeAdded);
        connect(m_project, &RollCageProject::tubeRemoved,
                this, &TubeListPanel::onTubeRemoved);
        connect(m_project, &RollCageProject::tubeModified,
                this, &TubeListPanel::onTubeModified);

        refreshList();
    } else {
        m_listWidget->clear();
    }
}

void TubeListPanel::setMultiTubeManager(MultiTubeManager* manager)
{
    if (m_tubeManager) {
        disconnect(m_tubeManager, nullptr, this, nullptr);
    }

    m_tubeManager = manager;

    if (m_tubeManager) {
        connect(m_tubeManager, &MultiTubeManager::selectionChanged,
                this, &TubeListPanel::onManagerSelectionChanged);
    }
}

int TubeListPanel::selectedTubeId() const
{
    QListWidgetItem* item = m_listWidget->currentItem();
    if (item) {
        return getTubeIdFromItem(item);
    }
    return -1;
}

void TubeListPanel::selectTube(int tubeId)
{
    m_updatingSelection = true;

    if (tubeId < 0) {
        m_listWidget->clearSelection();
    } else {
        QListWidgetItem* item = findItemByTubeId(tubeId);
        if (item) {
            m_listWidget->setCurrentItem(item);
        }
    }

    m_updatingSelection = false;
}

void TubeListPanel::setFinishEnabled(bool enabled)
{
    m_finishBtn->setEnabled(enabled);
}

void TubeListPanel::setPhase2Enabled(bool enabled)
{
    m_straightBtn->setEnabled(enabled);
    m_arcBtn->setEnabled(enabled);
}

void TubeListPanel::setDrawButtonEnabled(bool enabled)
{
    m_drawBtn->setEnabled(enabled);
}

void TubeListPanel::refreshList()
{
    m_listWidget->clear();

    if (!m_project) {
        return;
    }

    for (const TubeMember& tube : m_project->tubes()) {
        QListWidgetItem* item = new QListWidgetItem();
        item->setData(Qt::UserRole, tube.id);
        updateItemAppearance(item, tube.id);
        m_listWidget->addItem(item);
    }
}

void TubeListPanel::updateTubeItem(int tubeId)
{
    QListWidgetItem* item = findItemByTubeId(tubeId);
    if (item) {
        updateItemAppearance(item, tubeId);
    }
}

void TubeListPanel::onItemSelectionChanged()
{
    if (m_updatingSelection) {
        return;
    }

    int tubeId = selectedTubeId();

    // Update button states
    bool hasSelection = (tubeId >= 0);
    m_removeBtn->setEnabled(hasSelection);
    m_duplicateBtn->setEnabled(hasSelection);
    m_moveUpBtn->setEnabled(hasSelection && m_listWidget->currentRow() > 0);
    m_moveDownBtn->setEnabled(hasSelection &&
                              m_listWidget->currentRow() < m_listWidget->count() - 1);

    // Sync with manager
    if (m_tubeManager && !m_updatingSelection) {
        m_tubeManager->selectTube(tubeId);
    }

    emit tubeSelected(tubeId);
}

void TubeListPanel::onItemDoubleClicked(QListWidgetItem* item)
{
    if (item) {
        int tubeId = getTubeIdFromItem(item);
        emit editTubeRequested(tubeId);
    }
}

void TubeListPanel::onContextMenuRequested(const QPoint& pos)
{
    QListWidgetItem* item = m_listWidget->itemAt(pos);
    if (item) {
        m_listWidget->setCurrentItem(item);
        m_contextMenu->exec(m_listWidget->mapToGlobal(pos));
    }
}

void TubeListPanel::onAddTubeClicked()
{
    emit addTubeRequested();
}

void TubeListPanel::onRemoveTubeClicked()
{
    int tubeId = selectedTubeId();
    if (tubeId >= 0) {
        emit removeTubeRequested(tubeId);
    }
}

void TubeListPanel::onDuplicateTubeClicked()
{
    int tubeId = selectedTubeId();
    if (tubeId >= 0) {
        emit duplicateTubeRequested(tubeId);
    }
}

void TubeListPanel::onMoveUpClicked()
{
    int row = m_listWidget->currentRow();
    if (row > 0) {
        QListWidgetItem* item = m_listWidget->takeItem(row);
        m_listWidget->insertItem(row - 1, item);
        m_listWidget->setCurrentItem(item);
        // TODO: Update project order
    }
}

void TubeListPanel::onMoveDownClicked()
{
    int row = m_listWidget->currentRow();
    if (row < m_listWidget->count() - 1) {
        QListWidgetItem* item = m_listWidget->takeItem(row);
        m_listWidget->insertItem(row + 1, item);
        m_listWidget->setCurrentItem(item);
        // TODO: Update project order
    }
}

void TubeListPanel::onTubeAdded(int tubeId)
{
    if (!m_project) return;

    const TubeMember* tube = m_project->getTube(tubeId);
    if (!tube) return;

    QListWidgetItem* item = new QListWidgetItem();
    item->setData(Qt::UserRole, tubeId);
    updateItemAppearance(item, tubeId);
    m_listWidget->addItem(item);
}

void TubeListPanel::onTubeRemoved(int tubeId)
{
    QListWidgetItem* item = findItemByTubeId(tubeId);
    if (item) {
        delete m_listWidget->takeItem(m_listWidget->row(item));
    }
}

void TubeListPanel::onTubeModified(int tubeId)
{
    updateTubeItem(tubeId);
}

void TubeListPanel::onManagerSelectionChanged(int tubeId)
{
    if (!m_updatingSelection) {
        m_updatingSelection = true;
        selectTube(tubeId);
        m_updatingSelection = false;
    }
}

QListWidgetItem* TubeListPanel::findItemByTubeId(int tubeId) const
{
    for (int i = 0; i < m_listWidget->count(); ++i) {
        QListWidgetItem* item = m_listWidget->item(i);
        if (getTubeIdFromItem(item) == tubeId) {
            return item;
        }
    }
    return nullptr;
}

int TubeListPanel::getTubeIdFromItem(QListWidgetItem* item) const
{
    if (item) {
        return item->data(Qt::UserRole).toInt();
    }
    return -1;
}

void TubeListPanel::updateItemAppearance(QListWidgetItem* item, int tubeId)
{
    if (!item || !m_project) return;

    const TubeMember* tube = m_project->getTube(tubeId);
    if (!tube) return;

    // Build display text
    QString statusIcon = getTubeStatusIcon(tubeId);
    QString text = QString("%1 %2").arg(statusIcon).arg(tube->name);

    if (!tube->partNumber.isEmpty()) {
        text += QString(" [%1]").arg(tube->partNumber);
    }

    item->setText(text);

    // Set color based on status
    if (!tube->isBuilt) {
        item->setForeground(Qt::gray);
    } else if (tube->isTrimmed) {
        item->setForeground(Qt::darkGreen);
    } else {
        item->setForeground(Qt::black);
    }

    // Strike-through if hidden
    QFont font = item->font();
    font.setStrikeOut(!tube->isVisible);
    item->setFont(font);
}

QString TubeListPanel::getTubeStatusIcon(int tubeId) const
{
    if (!m_project) return "";

    const TubeMember* tube = m_project->getTube(tubeId);
    if (!tube) return "";

    if (!tube->isBuilt) {
        return "[?]";  // Not built
    } else if (tube->isTrimmed) {
        return "[T]";  // Trimmed
    } else {
        return "[B]";  // Built
    }
}
