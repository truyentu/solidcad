#pragma once

#include <core/export/StraightSurfaceService.h>
#include <core/import/step/StepUnitNormalizer.h>
#include <core/tube/ToleranceProfile.h>

namespace TubeCAD::App {

enum class ConversionStatus {
    Empty,
    Imported,
    Analyzing,
    NeedsDatumConfirmation,
    ReadyToConvert,
    Converting,
    ConvertedComplete,
    ConvertedWithWarnings,
    Incomplete,
    Ambiguous,
    Unsupported,
    Failed,
    Cancelled
};

class TubeConversionSession {
public:
    int sessionRevision() const;
    ConversionStatus status() const;

    void setSource(const TubeCAD::Import::StepLoadResult& loaded);
    void setDatumEnd(int endIndex);
    void setTolerances(const TubeCAD::Tube::ToleranceProfile& tolerance);
    void confirmDatum(bool confirmed);

    // Background analysis (Tasks 8-11) lifecycle. beginAnalysis does not bump
    // the revision; the job carries the revision it started at.
    void beginAnalysis();
    // Accepts only analysis outcomes: NeedsDatumConfirmation, Unsupported,
    // Ambiguous, Failed. Rejects stale revisions.
    bool applyAnalysisOutcome(int producedAtRevision, ConversionStatus outcome);
    bool exportAllowed() const;

    bool acceptResult(int producedAtRevision,
                      const TubeCAD::Export::StraightSurfaceOutput& output);

    const TopoDS_Shape& sourceShape() const;
    const TopoDS_Shape& straightShape() const;
    bool datumConfirmed() const;
    const TubeCAD::Tube::ToleranceProfile& tolerances() const { return m_tolerances; }

private:
    void invalidateResult();

    int m_revision = 0;
    ConversionStatus m_status = ConversionStatus::Empty;
    int m_datumEndIndex = 0;
    bool m_datumConfirmed = false;
    TubeCAD::Tube::ToleranceProfile m_tolerances =
        TubeCAD::Tube::ToleranceProfile::defaults();
    TopoDS_Shape m_sourceShape;
    TopoDS_Shape m_straightShape;
};

} // namespace TubeCAD::App
