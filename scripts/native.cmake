# check.cmake と deploy.cmake が共に使う、C++ 版の構成とビルド。
#   LUDIARS_WORKSPACE  Portus と Lorica がある場所。既定は Windows が E:/Document/Ars、ほかはこのリポジトリの隣
#   PORTUS_SOURCE_DIR、LORICA_SOURCE_DIR、Lorica_DIR、PostgreSQL_ROOT  その部品だけ別の場所から取るとき
cmake_minimum_required(VERSION 4.2)
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

function(actio_first out)
    foreach(value IN LISTS ARGN)
        if(NOT value STREQUAL "")
            cmake_path(SET value NORMALIZE "${value}")
            set(${out} "${value}" PARENT_SCOPE)
            return()
        endif()
    endforeach()
endfunction()

# Runs a command and leaves "" or the reason in `failure`. Nothing runs once it holds one.
macro(actio_run)
    if(NOT failure)
        execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${root}" RESULT_VARIABLE result)
        if(NOT result EQUAL 0)
            string(JOIN " " failure "${result}:" ${ARGN})
        endif()
    endif()
endmacro()

# Configures and builds cpp/ in `folder`. `testing` is ON or OFF.
function(actio_build folder testing)
    set(failure "")
    set(workspace "${root}/..")
    set(generator "")
    set(parallel --parallel)
    if(WIN32)
        set(workspace "E:/Document/Ars")
        set(generator -G "Visual Studio 18 2026" -A x64)
        set(parallel "")
    else()
        find_program(ninja NAMES ninja ninja-build)
        if(ninja)
            set(generator -G Ninja)
        endif()
    endif()
    actio_first(workspace "$ENV{LUDIARS_WORKSPACE}" "${workspace}")
    actio_first(portus "$ENV{PORTUS_SOURCE_DIR}" "${workspace}/Portus/cpp")

    if(NOT "$ENV{Lorica_DIR}" STREQUAL "")
        actio_first(lorica "$ENV{Lorica_DIR}")
        set(lorica "-DLorica_DIR=${lorica}")
    else()
        actio_first(source "$ENV{LORICA_SOURCE_DIR}" "${workspace}/Lorica")
        actio_run("${CMAKE_COMMAND}" -S "${source}" -B "${folder}/lorica" ${generator} -DLORICA_BUILD_PROTECTION=OFF
            -DLORICA_BUILD_CONTRACTS=OFF -DLORICA_BUILD_TESTS=OFF "-DCMAKE_INSTALL_PREFIX=${folder}/prefix")
        actio_run("${CMAKE_COMMAND}" --install "${folder}/lorica" --config Release)
        set(lorica "-DCMAKE_PREFIX_PATH=${folder}/prefix")
    endif()

    # CMake's FindPostgreSQL does not search every installed version on Windows; point it at the newest one.
    set(postgres "")
    if(WIN32 AND "$ENV{PostgreSQL_ROOT}" STREQUAL "")
        file(GLOB versions "$ENV{ProgramFiles}/PostgreSQL/*/include/libpq-fe.h")
        if(versions)
            list(SORT versions COMPARE NATURAL ORDER DESCENDING)
            list(GET versions 0 newest)
            cmake_path(GET newest PARENT_PATH newest)
            cmake_path(GET newest PARENT_PATH newest)
            set(postgres "-DPostgreSQL_ROOT=${newest}")
        endif()
    endif()

    actio_run("${CMAKE_COMMAND}" -S cpp -B "${folder}/backend" ${generator} "-DBUILD_TESTING=${testing}" -DCMAKE_BUILD_TYPE=Release
        "-DPORTUS_SOURCE_DIR=${portus}" "${lorica}" ${postgres})
    actio_run("${CMAKE_COMMAND}" --build "${folder}/backend" --config Release ${parallel})
    set(failure "${failure}" PARENT_SCOPE)
endfunction()
