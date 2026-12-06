// libs/TubeCAD.UI/src/Widgets/FloatingCommandCardHelpers.h
#pragma once

#include <TubeCAD/App/Commands/PropertySchema.h>

#include <QComboBox>
#include <QHBoxLayout>
#include <QLocale>
#include <QScrollArea>
#include <QString>
#include <QStyle>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <utility>

namespace TubeCAD::UI::Detail {

constexpr int kSliderResolution = 1000;
constexpr int kComboOptionLimit = 4;
constexpr int kComboTotalCharsLimit = 28;

class ContentSizedScrollArea final : public QScrollArea {
public:
    using QScrollArea::QScrollArea;

    QSize sizeHint() const override {
        if (const QWidget* w = widget()) {
            const QSize cs = w->sizeHint();
            return QSize(cs.width() + 4, cs.height() + 4);
        }
        return QScrollArea::sizeHint();
    }

    QSize minimumSizeHint() const override { return QSize(220, 48); }
};

inline QString formatSelectionCount(int count) {
    return QStringLiteral("%1 selected").arg(std::max(0, count));
}

inline QString formatNumber(double value) {
    return QLocale::c().toString(value, 'g', 12);
}

inline void repolishWidget(QWidget* w) {
    if (!w) return;
    if (QStyle* s = w->style()) {
        s->unpolish(w);
        s->polish(w);
    }
    w->update();
}

inline QString severityPropertyValue(TubeCAD::App::DiagnosticSeverity severity) {
    switch (severity) {
    case TubeCAD::App::DiagnosticSeverity::Error: return QStringLiteral("error");
    case TubeCAD::App::DiagnosticSeverity::Warning: return QStringLiteral("warning");
    case TubeCAD::App::DiagnosticSeverity::Info: return QStringLiteral("info");
    }
    return QStringLiteral("info");
}

inline std::pair<QWidget*, QHBoxLayout*> makeFieldRow(QWidget* parent) {
    auto* row = new QWidget(parent);
    row->setProperty("cardContainer", true);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    return {row, layout};
}

inline bool hasComboBoxAncestor(const QWidget* widget) {
    for (const QWidget* p = widget ? widget->parentWidget() : nullptr; p != nullptr; p = p->parentWidget()) {
        if (qobject_cast<const QComboBox*>(p) != nullptr) return true;
    }
    return false;
}

inline void showLayoutChildrenSafely(QVBoxLayout* targetLayout) {
    if (!targetLayout) return;
    for (int i = 0; i < targetLayout->count(); ++i) {
        if (QWidget* rowWidget = targetLayout->itemAt(i)->widget()) {
            rowWidget->show();
            for (QWidget* child : rowWidget->findChildren<QWidget*>()) {
                if (!child->isWindow() && !hasComboBoxAncestor(child)) {
                    child->show();
                }
            }
        }
    }
}

} // namespace TubeCAD::UI::Detail
