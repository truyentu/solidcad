/**
 * @file BentStepPipelineHelpers.h
 * @brief Shared analysis, conversion, and STEP-only debug output helpers for BentStepWorkflowController
 */

#pragma once

#include "app/TubeConversionSession.h"
#include "core/export/StraightSurfaceService.h"
#include "core/import/step/OdBoundaryMapper.h"
#include "core/import/step/StepOnlyTubeUnfolder.h"
#include "core/tube/ToleranceProfile.h"
#include "core/tube/TubeReferenceTypes.h"
#include "core/tube/YbcCalculator.h"

#include <QDir>
#include <QString>
#include <QStringList>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::App::Detail {

struct BentStepAnalysis {
    TubeCAD::App::ConversionStatus outcome = TubeCAD::App::ConversionStatus::Failed;
    QString message;
    QStringList warnings;
    double outerRadiusMm = 0.0;
    double totalLengthMm = 0.0;
    std::vector<TubeCAD::Tube::ReferenceSegment> segments;
    TubeCAD::Tube::TubeDatum datum;
};

struct BentStepConversion {
    TubeCAD::App::ConversionStatus outcome = TubeCAD::App::ConversionStatus::Failed;
    QString message;
    QStringList warnings;
    std::vector<TubeCAD::Tube::ReferenceSegment> segments;
    TubeCAD::Tube::TubeDatum datum;
    TubeCAD::Import::OdMappingResult mapping;
    TubeCAD::Tube::YbcResult ybc;
    TubeCAD::Export::StraightSurfaceOutput output;
};

QDir findProjectRootForDebugOutput();
void writeStepOnlyUiDebugFiles(const QString& debugFolder,
                               const QString& originalInputPath,
                               const QString& packageInputPath,
                               const TubeCAD::Import::StepOnlyUnfoldResult& result);

BentStepAnalysis analyzeBentStep(const TopoDS_Shape& shape,
                                 const TubeCAD::Tube::ToleranceProfile& tol);
BentStepConversion convertBentStep(const TopoDS_Shape& shape,
                                   const TubeCAD::Tube::ToleranceProfile& tol,
                                   bool datumConfirmed);
QString conversionStatusName(TubeCAD::App::ConversionStatus status);

} // namespace TubeCAD::App::Detail
