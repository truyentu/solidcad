cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED REPO_ROOT OR NOT DEFINED WORK_ROOT)
    message(FATAL_ERROR "REPO_ROOT and WORK_ROOT are required")
endif()

set(GUARDRAIL_SCRIPT "${REPO_ROOT}/.agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1")
set(BASELINE_FILE "${REPO_ROOT}/.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json")

if(NOT EXISTS "${GUARDRAIL_SCRIPT}")
    message(FATAL_ERROR "Guardrail script missing: ${GUARDRAIL_SCRIPT}")
endif()
if(NOT EXISTS "${BASELINE_FILE}")
    message(FATAL_ERROR "Guardrail baseline missing: ${BASELINE_FILE}")
endif()

find_program(PWSH_EXE NAMES powershell.exe pwsh.exe REQUIRED)

# -------------------------------------------------------------------------
# 1. Positive Check: Real Repository Must Pass Current Guardrails Baseline
# -------------------------------------------------------------------------
execute_process(
    COMMAND "${PWSH_EXE}" -NoProfile -ExecutionPolicy Bypass -File "${GUARDRAIL_SCRIPT}"
            -RepoRoot "${REPO_ROOT}" -BaselinePath "${BASELINE_FILE}"
    RESULT_VARIABLE real_code
    OUTPUT_VARIABLE real_out
    ERROR_VARIABLE real_err
)
if(NOT real_code EQUAL 0)
    message(FATAL_ERROR "Real repository failed ArchitectureGuardrailsTest (exit=${real_code}):\n${real_out}\n${real_err}")
endif()
message(STATUS "PASS [real-repo]: ${real_out}")

# -------------------------------------------------------------------------
# 2. Negative Self-Tests: Prove Guardrails Actually Block All 4 Violation Classes
# -------------------------------------------------------------------------
file(REMOVE_RECURSE "${WORK_ROOT}")
file(MAKE_DIRECTORY "${WORK_ROOT}")

function(run_negative_case case_name expected_token)
    set(case_root "${WORK_ROOT}/${case_name}")
    file(MAKE_DIRECTORY "${case_root}/src/app" "${case_root}/src/core/newmod" "${case_root}/libs/TubeCAD.Model/src/Features")

    set(case_baseline "${case_root}/baseline.json")
    file(WRITE "${case_baseline}" [[
{
  "schemaVersion": 1,
  "limits": { "maxCppLines": 10, "maxHeaderLines": 5 },
  "excludedSubpaths": [ "/thirdparty/" ],
  "strictNoGuiOrVtkPrefixes": [ "libs/TubeCAD.Model/" ],
  "strictNoQtWidgetsPrefixes": [ "src/core/" ],
  "legacyCoreVtkAllowlist": [],
  "oversizedFileRatchet": { "src/app/MainWindow.cpp": 12 },
  "stubCheckPrefixes": [ "libs/TubeCAD.Model/src/Features/" ]
}
]])

    if(case_name STREQUAL "new-oversized-cpp")
        file(WRITE "${case_root}/src/app/NewBigFile.cpp"
            "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n")
    elseif(case_name STREQUAL "ratchet-regressed")
        file(WRITE "${case_root}/src/app/MainWindow.cpp"
            "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n")
    elseif(case_name STREQUAL "kernel-includes-vtk")
        file(WRITE "${case_root}/libs/TubeCAD.Model/src/Features/BadKernel.cpp"
            "#include <vtkPolyData.h>\nint f() { return 0; }\n")
    elseif(case_name STREQUAL "core-includes-qtwidget")
        file(WRITE "${case_root}/src/core/newmod/BadCore.h"
            "#include <QWidget>\nstruct Bad {};\n")
    elseif(case_name STREQUAL "kernel-includes-qpushbutton")
        file(WRITE "${case_root}/libs/TubeCAD.Model/src/Features/BadBtn.cpp"
            "#include <QPushButton>\nint b() { return 0; }\n")
    elseif(case_name STREQUAL "dead-stub-marker")
        file(WRITE "${case_root}/libs/TubeCAD.Model/src/Features/StubFeat.cpp"
            "// TODO_STUB\nint stub() { return 0; }\n")
    else()
        message(FATAL_ERROR "Unknown negative case: ${case_name}")
    endif()

    execute_process(
        COMMAND "${PWSH_EXE}" -NoProfile -ExecutionPolicy Bypass -File "${GUARDRAIL_SCRIPT}"
                -RepoRoot "${case_root}" -BaselinePath "${case_baseline}"
        RESULT_VARIABLE neg_code
        OUTPUT_VARIABLE neg_out
        ERROR_VARIABLE neg_err
    )
    if(neg_code EQUAL 0)
        message(FATAL_ERROR "Negative guardrail case '${case_name}' unexpectedly PASSED!\n${neg_out}")
    endif()
    if(NOT neg_out MATCHES "${expected_token}")
        message(FATAL_ERROR "Negative case '${case_name}' exited ${neg_code} without expected token '${expected_token}':\n${neg_out}\n${neg_err}")
    endif()
    message(STATUS "PASS [negative:${case_name}]: blocked with ${expected_token}")
endfunction()

run_negative_case("new-oversized-cpp" "FILE_SIZE_VIOLATION")
run_negative_case("ratchet-regressed" "BASELINE_RATCHET_VIOLATION")
run_negative_case("kernel-includes-vtk" "LAYER_BOUNDARY_VIOLATION")
run_negative_case("core-includes-qtwidget" "LAYER_BOUNDARY_VIOLATION")
run_negative_case("kernel-includes-qpushbutton" "LAYER_BOUNDARY_VIOLATION")
run_negative_case("dead-stub-marker" "DEAD_STUB_VIOLATION")

file(REMOVE_RECURSE "${WORK_ROOT}")
message(STATUS "ALL ArchitectureGuardrailsTest checks (1 positive + 6 negative self-tests) PASSED.")
