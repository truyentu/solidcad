// libs/TubeCAD.Model/src/Core/StepStaticMutex.h
// Shared process-wide mutex guarding OCCT global Interface_Static / STEPControl_Controller::Init().
#pragma once

#include <mutex>

namespace TubeCAD::Model {

inline std::mutex& occtStepInterfaceStaticMutex()
{
    static std::mutex s_stepStaticMutex;
    return s_stepStaticMutex;
}

} // namespace TubeCAD::Model
