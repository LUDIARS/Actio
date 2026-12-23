# cmake -P scripts/check.cmake: C++ 版を一時フォルダでビルドし、CTest を流し、配る形に置けることを確かめる。
# 終わると一時フォルダを消す。場所の選び方は native.cmake。
include("${CMAKE_CURRENT_LIST_DIR}/native.cmake")

actio_first(temp "$ENV{TEMP}" "$ENV{TMPDIR}" "/tmp")
string(RANDOM LENGTH 12 name)
set(folder "${temp}/actio-check-${name}")
actio_build("${folder}" ON)
actio_run("${CMAKE_CTEST_COMMAND}" --test-dir "${folder}/backend" -C Release --no-tests=error --output-on-failure)
actio_run("${CMAKE_COMMAND}" --install "${folder}/backend" --config Release --prefix "${folder}/stage")
if(NOT failure)
    # It answers how to use it only when every library it needs came along.
    find_program(admin actio_admin PATHS "${folder}/stage/bin" NO_DEFAULT_PATH)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=PATH "${admin}" RESULT_VARIABLE result ERROR_VARIABLE usage)
    if(NOT result EQUAL 2 OR NOT usage MATCHES "actio_admin db-apply")
        set(failure "actio_admin does not start from the installed folder: ${result} ${usage}")
    endif()
endif()
file(REMOVE_RECURSE "${folder}")
if(failure)
    message(FATAL_ERROR "${failure}")
endif()
