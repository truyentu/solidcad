// src/app/SketchGapMagnifierOverlay.cpp
// Paints subtle open-endpoint markers while sketching and magnified red Gap Rings + [1-Click Close Gaps] pill.
#include "SketchGapMagnifierOverlay.h"

#include <TubeCAD/Model/Sketch/Sketch.h>

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

class SketchGapMagnifierOverlay::PaintOverlay final : public QWidget
{
public:
    struct RingMarker {
        QPointF pos;
        QString label;
        bool isMicroGap = false;
    };

    explicit PaintOverlay(QWidget* parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("SketchGapMagnifierPaintOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        if (parent) setGeometry(parent->rect());
        hide();
    }

    bool darkTheme = false;
    bool magnifierActive = false;
    std::vector<QPointF> passiveDots;
    std::vector<RingMarker> rings;

protected:
    void paintEvent(QPaintEvent*) override
    {
        if (passiveDots.empty() && (!magnifierActive || rings.empty())) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        // 1. Subtle Onshape/Fusion open-endpoint hollow dots
        const QColor dotRim = darkTheme ? QColor(56, 189, 248, 220) : QColor(29, 78, 216, 220);
        const QColor dotCore = darkTheme ? QColor(15, 23, 42, 235) : QColor(255, 255, 255, 240);
        p.setPen(QPen(dotRim, 1.5));
        p.setBrush(dotCore);
        for (const QPointF& pt : passiveDots) {
            p.drawEllipse(pt, 3.5, 3.5);
        }

        // 2. Magnifier alert rings (18 px crimson-orange ring + crosshair + label badge)
        if (!magnifierActive) return;
        const QColor ringCol(239, 68, 68, 242);
        const QColor ringGlow(239, 68, 68, 45);
        QFont f = font();
        f.setPointSize(9);
        f.setBold(true);
        p.setFont(f);
        const QFontMetrics fm(f);

        for (const auto& r : rings) {
            p.setPen(Qt::NoPen);
            p.setBrush(ringGlow);
            p.drawEllipse(r.pos, 22.0, 22.0);

            p.setPen(QPen(ringCol, 2.2));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(r.pos, 18.0, 18.0);

            // Crosshair ticks
            p.setPen(QPen(ringCol, 1.3));
            p.drawLine(r.pos + QPointF(-23.0, 0.0), r.pos + QPointF(-13.0, 0.0));
            p.drawLine(r.pos + QPointF(13.0, 0.0), r.pos + QPointF(23.0, 0.0));
            p.drawLine(r.pos + QPointF(0.0, -23.0), r.pos + QPointF(0.0, -13.0));
            p.drawLine(r.pos + QPointF(0.0, 13.0), r.pos + QPointF(0.0, 23.0));

            if (!r.label.isEmpty()) {
                const QRect tr = fm.boundingRect(r.label).adjusted(-7, -3, 7, 3);
                QRect badge(static_cast<int>(r.pos.x()) + 22,
                            static_cast<int>(r.pos.y()) - tr.height() / 2,
                            tr.width(), tr.height());
                badge.moveLeft(std::clamp(badge.left(), 6, std::max(6, width() - badge.width() - 6)));
                badge.moveTop(std::clamp(badge.top(), 6, std::max(6, height() - badge.height() - 6)));
                p.setPen(QPen(ringCol, 1.2));
                p.setBrush(darkTheme ? QColor(30, 15, 20, 238) : QColor(254, 242, 242, 245));
                p.drawRoundedRect(badge, 5, 5);
                p.setPen(darkTheme ? QColor(254, 202, 202) : QColor(153, 27, 27));
                p.drawText(badge, Qt::AlignCenter, r.label);
            }
        }
    }
};

SketchGapMagnifierOverlay::SketchGapMagnifierOverlay(QWidget* viewportHost,
                                                     RendererProvider rendererProvider,
                                                     ActiveSketchProvider sketchProvider,
                                                     QObject* parent)
    : QObject(parent)
    , m_viewportHost(viewportHost)
    , m_rendererProvider(std::move(rendererProvider))
    , m_sketchProvider(std::move(sketchProvider))
{
    if (m_viewportHost) {
        m_viewportHost->installEventFilter(this);
        m_overlay = new PaintOverlay(m_viewportHost);

        m_actionPill = new QFrame(m_viewportHost);
        m_actionPill->setObjectName(QStringLiteral("SketchGapActionPill"));
        auto* lay = new QHBoxLayout(m_actionPill);
        lay->setContentsMargins(10, 6, 10, 6);
        lay->setSpacing(8);

        m_pillLabel = new QLabel(m_actionPill);
        m_closeBtn = new QPushButton(QStringLiteral("Close Gaps (1-Click)"), m_actionPill);
        m_closeBtn->setObjectName(QStringLiteral("SketchGapCloseBtn"));
        m_closeBtn->setCursor(Qt::PointingHandCursor);
        m_dismissBtn = new QPushButton(QStringLiteral("Dismiss"), m_actionPill);
        m_dismissBtn->setObjectName(QStringLiteral("SketchGapDismissBtn"));
        m_dismissBtn->setCursor(Qt::PointingHandCursor);

        lay->addWidget(m_pillLabel);
        lay->addWidget(m_closeBtn);
        lay->addWidget(m_dismissBtn);
        m_actionPill->hide();

        connect(m_closeBtn, &QPushButton::clicked, this, &SketchGapMagnifierOverlay::closeGapsRequested);
        connect(m_dismissBtn, &QPushButton::clicked, this, [this]() {
            dismissMagnifierAlert();
            emit dismissed();
        });
        applyTheme(false);
    }
}

SketchGapMagnifierOverlay::~SketchGapMagnifierOverlay() = default;

void SketchGapMagnifierOverlay::applyTheme(bool dark)
{
    m_darkTheme = dark;
    if (m_overlay) {
        m_overlay->darkTheme = dark;
        m_overlay->update();
    }
    if (m_actionPill) {
        m_actionPill->setStyleSheet(dark
            ? QStringLiteral(
                "QFrame#SketchGapActionPill{background:rgba(30,15,20,242);border:1px solid #EF4444;border-radius:8px;}"
                "QLabel{color:#FECACA;font-size:11px;font-weight:600;background:transparent;}"
                "QPushButton#SketchGapCloseBtn{background:#16A34A;color:#FFFFFF;border:none;border-radius:5px;padding:4px 10px;font-weight:700;}"
                "QPushButton#SketchGapCloseBtn:hover{background:#15803D;}"
                "QPushButton#SketchGapDismissBtn{background:#334155;color:#E2E8F0;border:none;border-radius:5px;padding:4px 8px;}")
            : QStringLiteral(
                "QFrame#SketchGapActionPill{background:rgba(254,242,242,248);border:1px solid #DC2626;border-radius:8px;}"
                "QLabel{color:#991B1B;font-size:11px;font-weight:600;background:transparent;}"
                "QPushButton#SketchGapCloseBtn{background:#16A34A;color:#FFFFFF;border:none;border-radius:5px;padding:4px 10px;font-weight:700;}"
                "QPushButton#SketchGapCloseBtn:hover{background:#15803D;}"
                "QPushButton#SketchGapDismissBtn{background:#E2E8F0;color:#334155;border:none;border-radius:5px;padding:4px 8px;}"));
    }
}

bool SketchGapMagnifierOverlay::project2DToQt(double u, double v, QPointF& outQt) const
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    vtkRenderer* ren = m_rendererProvider ? m_rendererProvider() : nullptr;
    if (!sk || !ren || !m_viewportHost || m_viewportHost->height() <= 0) return false;
    const auto wp = sk->plane().toWorld3D(u, v) + sk->plane().normal() * 0.1;
    ren->SetWorldPoint(wp.x(), wp.y(), wp.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    ren->GetDisplayPoint(dp);
    const double dpr = std::max(0.5, m_viewportHost->devicePixelRatioF());
    outQt = QPointF(dp[0] / dpr, m_viewportHost->height() - dp[1] / dpr);
    return std::isfinite(outQt.x()) && std::isfinite(outQt.y());
}

void SketchGapMagnifierOverlay::rebuildProjectedMarkers()
{
    if (!m_overlay || !m_viewportHost) return;
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) { clearAll(); return; }

    m_overlay->setGeometry(m_viewportHost->rect());
    m_overlay->passiveDots.clear();
    m_overlay->rings.clear();
    m_overlay->magnifierActive = m_magnifierActive;

    for (const auto& ep : m_lastReport.openEndpoints) {
        QPointF qp;
        if (project2DToQt(ep.pos.x(), ep.pos.y(), qp)) m_overlay->passiveDots.push_back(qp);
    }

    if (m_magnifierActive) {
        std::vector<int> coveredPts;
        for (const auto& g : m_lastReport.microGaps) {
            QPointF qp;
            if (project2DToQt(g.midpoint.x(), g.midpoint.y(), qp)) {
                m_overlay->rings.push_back({qp, QStringLiteral("Gap %1 mm").arg(g.gapMm, 0, 'f', 2), true});
                coveredPts.push_back(g.pointAId);
                coveredPts.push_back(g.pointBId);
            }
        }
        for (const auto& ep : m_lastReport.openEndpoints) {
            if (std::find(coveredPts.begin(), coveredPts.end(), ep.pointId) != coveredPts.end()) continue;
            QPointF qp;
            if (project2DToQt(ep.pos.x(), ep.pos.y(), qp)) {
                m_overlay->rings.push_back({qp, QStringLiteral("Open End"), false});
            }
        }
    }

    if (!m_overlay->passiveDots.empty() || (m_magnifierActive && !m_overlay->rings.empty())) {
        m_overlay->show();
        m_overlay->raise();
        m_overlay->update();
    } else {
        m_overlay->hide();
    }
    if (m_magnifierActive) repositionActionPill();
}

void SketchGapMagnifierOverlay::repositionActionPill()
{
    if (!m_actionPill || !m_viewportHost || !m_magnifierActive) return;
    m_actionPill->adjustSize();
    const int x = std::max(12, (m_viewportHost->width() - m_actionPill->width()) / 2);
    const int y = std::clamp(m_viewportHost->height() - m_actionPill->height() - 56, 56,
                             std::max(56, m_viewportHost->height() - m_actionPill->height() - 12));
    m_actionPill->move(x, y);
    m_actionPill->show();
    m_actionPill->raise();
}

void SketchGapMagnifierOverlay::refreshPassiveDots()
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) { clearAll(); return; }
    m_lastReport = TubeCAD::Model::SketchGapDiagnostics::diagnoseOpenContours(*sk);
    if (m_magnifierActive && !m_lastReport.hasIssues()) {
        dismissMagnifierAlert();
    }
    rebuildProjectedMarkers();
}

void SketchGapMagnifierOverlay::showMagnifierAlert(const TubeCAD::Model::GapDiagnosticReport& report,
                                                   const QString& pendingFeatureLabel)
{
    m_lastReport = report;
    m_pendingLabel = pendingFeatureLabel;
    m_magnifierActive = report.hasIssues();
    if (!m_magnifierActive) {
        dismissMagnifierAlert();
        return;
    }

    if (m_pillLabel && m_closeBtn) {
        const QString prefix = m_pendingLabel.isEmpty()
            ? QStringLiteral("Open contour:")
            : QStringLiteral("%1 needs closed contour:").arg(m_pendingLabel);
        QStringList details;
        if (!report.microGaps.empty()) {
            details << QStringLiteral("%1 micro-gap(s)").arg(report.microGaps.size());
        } else if (!report.openEndpoints.empty()) {
            details << QStringLiteral("%1 open endpoint(s)").arg(report.openEndpoints.size());
        }
        if (!report.microSegmentIds.empty()) details << QStringLiteral("%1 tiny seg").arg(report.microSegmentIds.size());
        if (!report.duplicateEntityIds.empty()) details << QStringLiteral("%1 overlap").arg(report.duplicateEntityIds.size());
        m_pillLabel->setText(QStringLiteral("%1 %2").arg(prefix, details.join(QStringLiteral(", "))));
        m_closeBtn->setVisible(report.canAutoRepair());
    }
    rebuildProjectedMarkers();
}

void SketchGapMagnifierOverlay::dismissMagnifierAlert()
{
    m_magnifierActive = false;
    if (m_actionPill) m_actionPill->hide();
    if (m_overlay) {
        m_overlay->magnifierActive = false;
        m_overlay->rings.clear();
        m_overlay->update();
    }
}

void SketchGapMagnifierOverlay::clearAll()
{
    m_magnifierActive = false;
    m_lastReport = {};
    if (m_actionPill) m_actionPill->hide();
    if (m_overlay) {
        m_overlay->passiveDots.clear();
        m_overlay->rings.clear();
        m_overlay->hide();
    }
}

bool SketchGapMagnifierOverlay::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_viewportHost && event) {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Wheel) {
            rebuildProjectedMarkers();
        }
    }
    return QObject::eventFilter(watched, event);
}
