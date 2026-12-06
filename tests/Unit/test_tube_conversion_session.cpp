#include <app/TubeConversionSession.h>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using namespace TubeCAD::App;

static int testReverseInvalidatesStaleResult() {
    TubeConversionSession session;
    TubeCAD::Import::StepLoadResult loaded;
    loaded.success = true;
    session.setSource(loaded);
    const int revision = session.sessionRevision();
    session.setDatumEnd(1);
    EXPECT_TRUE(session.sessionRevision() > revision);

    TubeCAD::Export::StraightSurfaceOutput stale;
    stale.laserExportEligible = true;
    EXPECT_TRUE(!session.acceptResult(revision, stale));
    EXPECT_TRUE(session.straightShape().IsNull());
    return 0;
}

static int testDatumConfirmationGatesReadyState() {
    TubeConversionSession session;
    TubeCAD::Import::StepLoadResult loaded;
    loaded.success = true;
    session.setSource(loaded);
    EXPECT_TRUE(session.status() == ConversionStatus::Imported);
    EXPECT_TRUE(!session.datumConfirmed());
    session.confirmDatum(true);
    EXPECT_TRUE(session.datumConfirmed());
    return 0;
}

static int testToleranceChangeBumpsRevision() {
    TubeConversionSession session;
    const int revision = session.sessionRevision();
    session.setTolerances(TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(session.sessionRevision() > revision);
    return 0;
}

static int testAnalysisOutcomeLocksExportWhenUnsupported() {
    TubeConversionSession session;
    TubeCAD::Import::StepLoadResult loaded;
    loaded.success = true;
    session.setSource(loaded);
    const int revision = session.sessionRevision();
    session.beginAnalysis();
    EXPECT_TRUE(session.status() == ConversionStatus::Analyzing);
    EXPECT_TRUE(session.sessionRevision() == revision);

    EXPECT_TRUE(session.applyAnalysisOutcome(revision, ConversionStatus::Unsupported));
    EXPECT_TRUE(session.status() == ConversionStatus::Unsupported);
    EXPECT_TRUE(!session.exportAllowed());
    return 0;
}

static int testAnalysisOutcomeRejectsStaleRevision() {
    TubeConversionSession session;
    TubeCAD::Import::StepLoadResult loaded;
    loaded.success = true;
    session.setSource(loaded);
    const int revision = session.sessionRevision();
    session.beginAnalysis();
    session.setSource(loaded);
    EXPECT_TRUE(!session.applyAnalysisOutcome(revision, ConversionStatus::Ambiguous));
    EXPECT_TRUE(session.status() == ConversionStatus::Imported);
    return 0;
}

static int testAnalysisSuccessNeedsDatumConfirmation() {
    TubeConversionSession session;
    TubeCAD::Import::StepLoadResult loaded;
    loaded.success = true;
    session.setSource(loaded);
    const int revision = session.sessionRevision();
    session.beginAnalysis();
    EXPECT_TRUE(session.applyAnalysisOutcome(
        revision, ConversionStatus::NeedsDatumConfirmation));
    EXPECT_TRUE(session.status() == ConversionStatus::NeedsDatumConfirmation);
    // Only analysis outcomes are accepted by applyAnalysisOutcome.
    EXPECT_TRUE(!session.applyAnalysisOutcome(
        revision, ConversionStatus::ConvertedComplete));
    return 0;
}

int main() {
    if (int result = testAnalysisOutcomeLocksExportWhenUnsupported()) return result;
    if (int result = testAnalysisOutcomeRejectsStaleRevision()) return result;
    if (int result = testAnalysisSuccessNeedsDatumConfirmation()) return result;
    if (int result = testReverseInvalidatesStaleResult()) return result;
    if (int result = testDatumConfirmationGatesReadyState()) return result;
    if (int result = testToleranceChangeBumpsRevision()) return result;
    std::cout << "test_tube_conversion_session OK" << std::endl;
    return 0;
}
