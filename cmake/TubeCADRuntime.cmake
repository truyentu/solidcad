include_guard(GLOBAL)

function(tubecad_collect_executables directory output)
    get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    set(executables)
    foreach(target IN LISTS targets)
        get_target_property(type ${target} TYPE)
        if(type STREQUAL "EXECUTABLE")
            list(APPEND executables "${target}")
        endif()
    endforeach()
    get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    foreach(child IN LISTS children)
        tubecad_collect_executables("${child}" nested)
        list(APPEND executables ${nested})
    endforeach()
    set(${output} "${executables}" PARENT_SCOPE)
endfunction()

function(tubecad_add_runtime_deployment)
    if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "Private SDK deployment requires MSVC x64")
    endif()
    tubecad_collect_executables("${CMAKE_SOURCE_DIR}" executables)
    get_filename_component(compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(dumpbin "${compiler_dir}/dumpbin.exe")
    if(NOT EXISTS "${dumpbin}")
        message(FATAL_ERROR "dumpbin missing: ${dumpbin}")
    endif()
    set(runtime_dirs "${TUBECAD_SDK_ROOT}/qt/bin" "${TUBECAD_SDK_ROOT}/vtk/bin"
        "${OpenCASCADE_BINARY_DIR}")
    file(GLOB_RECURSE thirdparty_dlls LIST_DIRECTORIES FALSE "${OCCT_3RDPARTY_DIR}/*.dll")
    foreach(dll IN LISTS thirdparty_dlls)
        get_filename_component(directory "${dll}" DIRECTORY)
        list(APPEND runtime_dirs "${directory}")
    endforeach()
    list(REMOVE_DUPLICATES runtime_dirs)
    set(plugins "${TUBECAD_SDK_ROOT}/qt/plugins/platforms/qwindows.dll"
        "${TUBECAD_SDK_ROOT}/qt/plugins/platforms/qoffscreen.dll"
        "${TUBECAD_SDK_ROOT}/qt/plugins/styles/qmodernwindowsstyle.dll")
    foreach(plugin IN LISTS plugins)
        if(NOT EXISTS "${plugin}")
            message(FATAL_ERROR "Required Qt plugin missing: ${plugin}")
        endif()
    endforeach()
    set(content "set(TUBECAD_RUNTIME_EXES\n")
    foreach(target IN LISTS executables)
        string(APPEND content "  \"$<TARGET_FILE:${target}>\"\n")
        set_target_properties(${target} PROPERTIES VS_DEBUGGER_ENVIRONMENT
            "PATH=$<TARGET_FILE_DIR:${target}>;$ENV{SystemRoot}/System32;$ENV{SystemRoot}\nQT_PLUGIN_PATH=$<TARGET_FILE_DIR:${target}>")
    endforeach()
    string(APPEND content ")\nset(TUBECAD_CONFIG \"$<CONFIG>\")\n"
        "set(TUBECAD_OUTPUT_DIR \"$<TARGET_FILE_DIR:TubeCAD>\")\n"
        "set(TUBECAD_PRIVATE_ROOT \"${TUBECAD_SDK_ROOT}\")\n"
        "set(TUBECAD_RUNTIME_DIRS \"${runtime_dirs}\")\n"
        "set(TUBECAD_PLUGINS \"${plugins}\")\n"
        "set(CMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM windows+pe)\n"
        "set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL dumpbin)\n"
        "set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND \"${dumpbin}\")\n")
    set(config "${CMAKE_BINARY_DIR}/tubecad-runtime-$<CONFIG>.cmake")
    file(GENERATE OUTPUT "${config}" CONTENT "${content}")
    add_custom_target(tubecad_runtime ALL
        COMMAND "${CMAKE_COMMAND}" "-DTUBECAD_RUNTIME_CONFIG=${config}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/DeployTubeCADRuntime.cmake"
        DEPENDS ${executables}
        COMMENT "Deploying private SDK runtime closure for app, worker and tests"
        VERBATIM)
endfunction()
