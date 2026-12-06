#include "TubeConversionSession.h"

namespace TubeCAD::App {

int TubeConversionSession::sessionRevision() const {
    return m_revision;
}

ConversionStatus TubeConversionSession::status() const {
    return m_status;
}

void TubeConversionSession::setSource(
    const TubeCAD::Import::StepLoadResult& loaded) {
    ++m_revision;
    invalidateResult();
    m_datumEndIndex = 0;
    m_datumConfirmed = false;
    if (!loaded.success) {
        m_sourceShape.Nullify();
        m_status = ConversionStatus::Failed;
        return;
    }
    m_sourceShape = loaded.shape;
    m_status = ConversionStatus::Imported;
}

void TubeConversionSession::setDatumEnd(int endIndex) {
    if (endIndex != 0 && endIndex != 1) {
        return;
    }
    ++m_revision;
    m_datumEndIndex = endIndex;
    m_datumConfirmed = false;
    invalidateResult();
    m_status = m_sourceShape.IsNull()
        ? ConversionStatus::Empty
        : ConversionStatus::NeedsDatumConfirmation;
}

void TubeConversionSession::setTolerances(
    const TubeCAD::Tube::ToleranceProfile& tolerance) {
    ++m_revision;
    m_tolerances = tolerance;
    invalidateResult();
    if (!m_sourceShape.IsNull()) {
        m_status = m_datumConfirmed
            ? ConversionStatus::ReadyToConvert
            : ConversionStatus::NeedsDatumConfirmation;
    }
}

void TubeConversionSession::confirmDatum(bool confirmed) {
    m_datumConfirmed = confirmed;
    if (m_sourceShape.IsNull()) {
        m_status = ConversionStatus::Empty;
    } else {
        m_status = confirmed
            ? ConversionStatus::ReadyToConvert
            : ConversionStatus::NeedsDatumConfirmation;
    }
}

void TubeConversionSession::beginAnalysis() {
    if (!m_sourceShape.IsNull() || m_status == ConversionStatus::Imported) {
        m_status = ConversionStatus::Analyzing;
    }
}

bool TubeConversionSession::applyAnalysisOutcome(
    int producedAtRevision, ConversionStatus outcome) {
    if (producedAtRevision != m_revision) {
        return false;
    }
    switch (outcome) {
    case ConversionStatus::NeedsDatumConfirmation:
    case ConversionStatus::Unsupported:
    case ConversionStatus::Ambiguous:
    case ConversionStatus::Failed:
        break;
    default:
        return false;
    }
    m_status = outcome;
    m_datumConfirmed = false;
    return true;
}

bool TubeConversionSession::exportAllowed() const {
    return !m_straightShape.IsNull() &&
        (m_status == ConversionStatus::ConvertedComplete ||
         m_status == ConversionStatus::ConvertedWithWarnings);
}

bool TubeConversionSession::acceptResult(
    int producedAtRevision,
    const TubeCAD::Export::StraightSurfaceOutput& output) {
    if (producedAtRevision != m_revision) {
        return false;
    }
    if (output.shape.IsNull()) {
        m_status = ConversionStatus::Failed;
        return false;
    }
    m_straightShape = output.shape;
    if (output.laserExportEligible) {
        m_status = ConversionStatus::ConvertedComplete;
    } else if (output.complete) {
        m_status = ConversionStatus::ConvertedWithWarnings;
    } else {
        m_status = ConversionStatus::Incomplete;
    }
    return true;
}

const TopoDS_Shape& TubeConversionSession::sourceShape() const {
    return m_sourceShape;
}

const TopoDS_Shape& TubeConversionSession::straightShape() const {
    return m_straightShape;
}

bool TubeConversionSession::datumConfirmed() const {
    return m_datumConfirmed;
}

void TubeConversionSession::invalidateResult() {
    m_straightShape.Nullify();
}

} // namespace TubeCAD::App
