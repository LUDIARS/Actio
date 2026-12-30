cmake_minimum_required(VERSION 4.2)
project(actio_backend VERSION 1.0.0 LANGUAGES CXX)
# No C++ modules here. Without this Clang needs clang-scan-deps for every file.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
find_package(Lorica CONFIG REQUIRED COMPONENTS boundary contracts)
find_package(OpenSSL 3.0 REQUIRED COMPONENTS Crypto)
# portus::postgres needs libpq. The tests below also use its location to find libpq.dll.
find_package(PostgreSQL REQUIRED)

set(PORTUS_SOURCE_DIR "" CACHE PATH "Path to the Portus cpp source distribution")
# The PostgreSQL layer and the Augur contract runtime both come from Portus.
if(NOT EXISTS "${PORTUS_SOURCE_DIR}/include/portus/postgres.hpp"
        OR NOT EXISTS "${PORTUS_SOURCE_DIR}/include/portus/http_websocket.hpp"
        OR NOT EXISTS "${PORTUS_SOURCE_DIR}/include/augur/contract_runtime.hpp")
    message(FATAL_ERROR "Set PORTUS_SOURCE_DIR to the Portus cpp directory with portus/postgres.hpp, "
        "portus/http_websocket.hpp and augur/contract_runtime.hpp")
endif()
set(PORTUS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PORTUS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
# Fail the configuration instead of silently skipping portus::postgres when libpq is missing.
set(PORTUS_WITH_POSTGRES ON CACHE STRING "" FORCE)
add_subdirectory("${PORTUS_SOURCE_DIR}" portus-build EXCLUDE_FROM_ALL)

# The connections between services. It uses the Portus and Lorica above.
include(FetchContent)
set(CELERITAS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(celeritas GIT_REPOSITORY https://github.com/LUDIARS/Celeritas.git
    GIT_TAG 5d125355e3b22c751a99a2fb29b551ed59417d58 EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(celeritas)

add_library(actio_health STATIC src/liveness.cpp)
target_compile_features(actio_health PUBLIC cxx_std_23)
target_include_directories(actio_health PUBLIC include)
target_link_libraries(actio_health PUBLIC portus::portus)
lorica_harden_target(actio_health)

# Actio's adapters over portus::postgres: its policy (C-29) and the DATABASE_URL pool factory.
add_library(actio_postgres STATIC
    src/db/postgres_policy.cpp
    src/db/postgres_pool_factory.cpp)
target_compile_features(actio_postgres PUBLIC cxx_std_23)
target_include_directories(actio_postgres PUBLIC include PRIVATE src/db contracts)
target_link_libraries(actio_postgres PUBLIC portus::postgres)
lorica_harden_target(actio_postgres)

# The judgment engine is the submodule lib/terpsichore, whose repository not every environment can fetch. Without its
# cpp/ the build leaves out areas/<name>/terpsichore/ and areas/<name>/tests/terpsichore/, and
# ACTIO_HAS_TERPSICHORE is 0, so register.cpp adds none of the routes that need it.
set(TERPSICHORE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../lib/terpsichore/cpp" CACHE PATH "Path to the Terpsichore cpp directory")
set(has_terpsichore 0)
if(EXISTS "${TERPSICHORE_SOURCE_DIR}/CMakeLists.txt")
    set(has_terpsichore 1)
    enable_testing()
    add_subdirectory("${TERPSICHORE_SOURCE_DIR}" terpsichore-build)
else()
    message(STATUS "Terpsichore C++ not found at ${TERPSICHORE_SOURCE_DIR}: building without the routes that need it")
endif()

# Migrated areas. Each cpp/areas/<name>/ holds register.cpp (void register_<name>(actio::Area&)), any other
# sources below it, and tests/*.cpp. Adding or changing an area never edits this file.
file(GLOB area_registers CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/areas" areas/*/register.cpp)
list(SORT area_registers)
set(area_sources "")
set(area_includes "")
set(area_tests "")
set(area_declarations "")
set(area_entries "")
foreach(area_register IN LISTS area_registers)
    get_filename_component(area "${area_register}" DIRECTORY)
    if(NOT area MATCHES "^[a-z][a-z0-9_]*$")
        message(FATAL_ERROR "Area directory names use lower case letters, digits and underscores: ${area}")
    endif()
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "areas/${area}/*.cpp")
    list(FILTER sources EXCLUDE REGEX "/areas/${area}/tests/")
    set(test_patterns "areas/${area}/tests/*.cpp")
    if(has_terpsichore)
        list(APPEND test_patterns "areas/${area}/tests/terpsichore/*.cpp")
    else()
        list(FILTER sources EXCLUDE REGEX "/areas/${area}/terpsichore/")
    endif()
    list(APPEND area_sources ${sources})
    file(GLOB tests CONFIGURE_DEPENDS ${test_patterns})
    foreach(test IN LISTS tests)
        list(APPEND area_tests "${area}|${test}")
    endforeach()
    # Headers other areas may use live in areas/<name>/include/actio/<name>/.
    if(IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/areas/${area}/include")
        list(APPEND area_includes "${CMAKE_CURRENT_SOURCE_DIR}/areas/${area}/include")
    endif()
    string(APPEND area_declarations "void register_${area}(Area&);\n")
    string(APPEND area_entries "        {\"${area}\", register_${area}},\n")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/area_entries.cpp" CONTENT [[
#include "actio/area.hpp"
namespace actio {
@area_declarations@const std::vector<AreaEntry>& areaEntries() {
    static const std::vector<AreaEntry> entries{
@area_entries@    };
    return entries;
}
}
]] @ONLY)

add_library(actio_concordia_http STATIC
    ${area_sources}
    "${CMAKE_CURRENT_BINARY_DIR}/area_entries.cpp"
    src/liveness.cpp
    src/app/app.cpp
    src/app/area.cpp
    src/app/caller.cpp
    src/app/jobs.cpp
    src/app/log.cpp
    src/app/outbound_limit.cpp
    src/app/services.cpp
    src/db/backlog_fingerprint.cpp
    src/db/backlog_group_create.cpp
    src/db/backlog_plan.cpp
    src/db/all_rows.cpp
    src/db/backlog_rows.cpp
    src/db/backlog_suggestions.cpp
    src/db/external_calendar.cpp
    src/db/external_input.cpp
    src/db/external_reminders.cpp
    src/db/external_schedules.cpp
    src/db/group_event_input.cpp
    src/db/group_events.cpp
    src/db/group_schedule.cpp
    src/db/issue_comments.cpp
    src/db/issue_fields.cpp
    src/db/issue_field_values.cpp
    src/db/issue_links.cpp
    src/db/issue_target.cpp
    src/db/pm_conflict_write.cpp
    src/db/pm_critical_path.cpp
    src/db/pm_decomposition.cpp
    src/db/pm_project_read.cpp
    src/db/public_issue_tasks.cpp
    src/db/planning_read.cpp
    src/db/planning_unicode.cpp
    src/db/sprint_impact.cpp
    src/db/pm_project_write.cpp
    src/db/pm_reminders.cpp
    src/db/pm_resource_read.cpp
    src/db/pm_source_config.cpp
    src/db/pm_task_validation.cpp
    src/db/pm_token_box.cpp
    src/db/pm_tracked_task.cpp
    src/db/sprint_write.cpp
    src/db/sprint_write_input.cpp
    src/db/task_categories.cpp
    src/db/task_cursor.cpp
    src/db/task_critical_path.cpp
    src/db/task_delete.cpp
    src/db/task_list_query.cpp
    src/db/task_projection.cpp
    src/db/task_read.cpp
    src/db/task_read_sql.cpp
    src/db/task_sprint_view.cpp
    src/db/task_notifications.cpp
    src/db/task_write.cpp
    src/db/task_write_input.cpp
    src/db/task_write_rules.cpp
    src/db/team_admin.cpp
    src/db/team_settings.cpp
    src/http/api_client_auth.cpp
    src/http/bcrypt_verify.cpp
    src/http/external_routes.cpp
    src/http/local_access.cpp
    src/http/local_owner.cpp
    src/http/concordia_catalog.cpp
    src/http/concordia_public_get.cpp
    src/http/core_routes.cpp
    src/http/group_event_routes.cpp
    src/http/issue_routes.cpp
    src/http/pm_routes.cpp
    src/http/sprint_plan_routes.cpp
    src/http/task_routes.cpp
    src/http/team_routes.cpp
    src/http/comment_events.cpp
    src/http/public_issue_routes.cpp
    src/http/public_issue_view.cpp
    src/http/timetable.cpp
    src/http/write_body.cpp
    src/ws/group_commands.cpp
    src/ws/protocol.cpp
    src/ws/service.cpp
    src/ws/sessions.cpp
    src/ws/upgrade.cpp)
if(MSVC)
    target_compile_options(actio_concordia_http PRIVATE /utf-8)
endif()
target_compile_features(actio_concordia_http PUBLIC cxx_std_23)
target_include_directories(actio_concordia_http PUBLIC include ${area_includes} PRIVATE contracts src/db src/http src/ws)
# Write transactions use portus::run_postgres_transaction. It goes through DbConnection only, so the
# fake connections in the tests below need no libpq.
target_link_libraries(actio_concordia_http PUBLIC portus::portus PRIVATE portus::postgres Lorica::boundary OpenSSL::Crypto)
target_compile_definitions(actio_concordia_http PUBLIC ACTIO_HAS_TERPSICHORE=${has_terpsichore})
if(has_terpsichore)
    target_link_libraries(actio_concordia_http PUBLIC terpsichore::terpsichore)
endif()
if(WIN32)
    target_link_libraries(actio_concordia_http PRIVATE icu)
else()
    find_package(ICU REQUIRED COMPONENTS uc i18n)
    target_link_libraries(actio_concordia_http PRIVATE ICU::uc ICU::i18n)
endif()
lorica_harden_target(actio_concordia_http)

# The entrance for other services. Only this library and the backend see Celeritas.
add_library(actio_service_link STATIC src/wire/concordia_desk.cpp src/wire/desk.cpp src/wire/operations.cpp src/wire/service_link.cpp)
target_include_directories(actio_service_link PRIVATE src/wire)
target_link_libraries(actio_service_link PUBLIC actio_concordia_http PRIVATE Celeritas::celeritas)
if(MSVC)
    target_compile_options(actio_service_link PRIVATE /utf-8)
endif()
lorica_harden_target(actio_service_link)

# Windows finds a library beside the program that loads it. Without this one the program stops before main().
function(actio_place_libraries target)
    if(WIN32)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:Lorica::contracts>" "$<TARGET_FILE_DIR:${target}>")
    endif()
endfunction()

add_executable(actio_backend src/main.cpp)
target_compile_definitions(actio_backend PRIVATE ACTIO_VERSION=${PROJECT_VERSION})
target_link_libraries(actio_backend PRIVATE actio_health actio_concordia_http actio_postgres actio_service_link Lorica::boundary)
lorica_harden_target(actio_backend)
actio_place_libraries(actio_backend)

# Maintenance commands: seal the local config, create and update the tables.
add_library(actio_admin_schema STATIC admin/schema.cpp)
target_include_directories(actio_admin_schema PUBLIC admin PRIVATE include)
target_compile_features(actio_admin_schema PUBLIC cxx_std_23)
target_link_libraries(actio_admin_schema PUBLIC portus::portus)
lorica_harden_target(actio_admin_schema)
add_executable(actio_admin admin/main.cpp)
target_link_libraries(actio_admin PRIVATE actio_admin_schema actio_concordia_http portus::postgres)
lorica_harden_target(actio_admin)
# Replays the recorded answers of the Node version (golden/) against actio_backend. It links none of the backend's code.
add_library(actio_replay STATIC replay/normalize.cpp replay/stand_in.cpp replay/socket.cpp replay/backend.cpp replay/process.cpp replay/sign.cpp replay/suite.cpp)
target_include_directories(actio_replay PUBLIC replay PRIVATE include)
target_link_libraries(actio_replay PUBLIC actio_admin_schema PRIVATE OpenSSL::Crypto)
lorica_harden_target(actio_replay)
add_executable(actio_golden replay/main.cpp)
target_include_directories(actio_golden PRIVATE include)
target_link_libraries(actio_golden PRIVATE actio_replay portus::postgres)
lorica_harden_target(actio_golden)
if(LINUX)
    # Loaded into the programs of a replay by scripts/cpp-cloud.sh golden.
    add_library(actio_clock MODULE replay/clock.cpp)
    target_link_libraries(actio_clock PRIVATE ${CMAKE_DL_LIBS})
endif()
if(MSVC)
    target_compile_options(actio_admin_schema PUBLIC /utf-8)
endif()

# Prints "METHOD path" for every registered route.
add_executable(actio_route_list tools/route_list.cpp)
target_link_libraries(actio_route_list PRIVATE actio_concordia_http)
lorica_harden_target(actio_route_list)

# The frontend's web server. It relays to actio_backend over HTTP, so it links none of the backend's code.
add_library(actio_web_server STATIC web/config.cpp web/routing.cpp web/server.cpp)
target_compile_features(actio_web_server PUBLIC cxx_std_23)
target_include_directories(actio_web_server PUBLIC web PRIVATE . include)
target_link_libraries(actio_web_server PUBLIC portus::portus)
lorica_harden_target(actio_web_server)
add_executable(actio_web web/main.cpp)
target_link_libraries(actio_web PRIVATE actio_web_server)
lorica_harden_target(actio_web)

# What a machine needs to run Actio: the programs, the libraries they load and the files of the screens.
set(actio_programs actio_backend actio_web actio_admin)
if(WIN32)
    # libpq brings its own libcrypto. The tests run with that one too, so it is looked for first.
    install(TARGETS ${actio_programs} RUNTIME_DEPENDENCIES
        DIRECTORIES "${PostgreSQL_LIBRARY_DIRS}/../bin" "${OPENSSL_INCLUDE_DIR}/../bin" "$<TARGET_FILE_DIR:Lorica::contracts>"
        PRE_EXCLUDE_REGEXES "^api-ms-" "^ext-ms-" POST_EXCLUDE_REGEXES "[Ss]ystem32"
        RUNTIME DESTINATION bin)
else()
    set_target_properties(${actio_programs} PROPERTIES INSTALL_RPATH "$ORIGIN")
    install(TARGETS ${actio_programs} RUNTIME DESTINATION bin)
    install(IMPORTED_RUNTIME_ARTIFACTS Lorica::contracts LIBRARY DESTINATION bin)
endif()
install(DIRECTORY web/public DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
    add_executable(actio_admin_schema_test admin/tests/schema.cpp)
    target_link_libraries(actio_admin_schema_test PRIVATE actio_admin_schema)
    lorica_harden_target(actio_admin_schema_test)
    add_executable(actio_replay_test replay/tests/normalize.cpp)
    target_link_libraries(actio_replay_test PRIVATE actio_replay)
    lorica_harden_target(actio_replay_test)
    add_test(NAME actio_replay COMMAND actio_replay_test)
    # scripts/cpp-cloud.sh golden runs this with a PostgreSQL and the clocks it needs. Here it reports itself as skipped.
    set(golden "${CMAKE_CURRENT_SOURCE_DIR}/golden")
    if(EXISTS "${TERPSICHORE_SOURCE_DIR}/golden")
        list(APPEND golden "${TERPSICHORE_SOURCE_DIR}/golden")
    endif()
    add_test(NAME actio_golden COMMAND actio_golden $<TARGET_FILE:actio_backend> "${CMAKE_CURRENT_SOURCE_DIR}/sql" ${golden})
    set_tests_properties(actio_golden PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    add_test(NAME actio_admin_schema COMMAND actio_admin_schema_test "${CMAKE_CURRENT_SOURCE_DIR}/sql")
    add_executable(actio_web_test web/tests/web.cpp)
    target_link_libraries(actio_web_test PRIVATE actio_web_server)
    lorica_harden_target(actio_web_test)
    add_test(NAME actio_web_boundary COMMAND actio_web_test)
    # Needs Chromium, Chrome or Edge and reports itself as skipped without one.
    add_executable(actio_ui_test web/tests/ui.cpp)
    target_link_libraries(actio_ui_test PRIVATE actio_replay)
    lorica_harden_target(actio_ui_test)
    add_test(NAME actio_ui COMMAND actio_ui_test "${CMAKE_CURRENT_SOURCE_DIR}/web/public/ui.js" "${CMAKE_CURRENT_SOURCE_DIR}/web/tests/ui_test.js")
    set_tests_properties(actio_ui PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    add_executable(actio_health_test tests/liveness.cpp)
    target_link_libraries(actio_health_test PRIVATE actio_health)
    lorica_harden_target(actio_health_test)
    add_test(NAME actio_health_response COMMAND actio_health_test)

    add_executable(actio_postgres_test tests/postgres.cpp)
    target_include_directories(actio_postgres_test PRIVATE src/db)
    target_link_libraries(actio_postgres_test PRIVATE actio_postgres)
    lorica_harden_target(actio_postgres_test)
    add_test(NAME actio_postgres_boundary COMMAND actio_postgres_test)
    add_executable(actio_all_rows_test tests/all_rows.cpp)
    target_include_directories(actio_all_rows_test PRIVATE src/db)
    target_link_libraries(actio_all_rows_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_all_rows_test)
    add_test(NAME actio_all_rows COMMAND actio_all_rows_test)
    add_executable(actio_log_test tests/log.cpp)
    target_link_libraries(actio_log_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_log_test)
    add_test(NAME actio_log COMMAND actio_log_test)
    add_executable(actio_concordia_http_test tests/concordia_http.cpp)
    target_link_libraries(actio_concordia_http_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_concordia_http_test)
    add_test(NAME actio_concordia_http_boundary COMMAND actio_concordia_http_test)
    add_executable(actio_task_read_test tests/task_read.cpp)
    target_link_libraries(actio_task_read_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_task_read_test)
    add_test(NAME actio_task_read_boundary COMMAND actio_task_read_test)
    add_executable(actio_task_write_test tests/task_write.cpp)
    target_link_libraries(actio_task_write_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_task_write_test)
    add_test(NAME actio_task_write_boundary COMMAND actio_task_write_test)
    add_executable(actio_team_critical_path_test tests/team_critical_path.cpp)
    target_link_libraries(actio_team_critical_path_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_team_critical_path_test)
    add_test(NAME actio_team_critical_path_boundary COMMAND actio_team_critical_path_test)
    add_executable(actio_stage5_http_test tests/stage5_http.cpp)
    target_include_directories(actio_stage5_http_test PRIVATE src/db)
    target_link_libraries(actio_stage5_http_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_stage5_http_test)
    add_test(NAME actio_stage5_http_boundary COMMAND actio_stage5_http_test)
    add_executable(actio_task_organization_test tests/task_organization.cpp)
    target_link_libraries(actio_task_organization_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_task_organization_test)
    add_test(NAME actio_task_organization_boundary COMMAND actio_task_organization_test)
    add_executable(actio_team_admin_test tests/team_admin.cpp)
    target_link_libraries(actio_team_admin_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_team_admin_test)
    add_test(NAME actio_team_admin_boundary COMMAND actio_team_admin_test)
    add_executable(actio_backlog_plan_test tests/backlog_plan.cpp)
    target_link_libraries(actio_backlog_plan_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_backlog_plan_test)
    add_test(NAME actio_backlog_plan_boundary COMMAND actio_backlog_plan_test)
    add_executable(actio_planning_read_group_test tests/planning_read_group.cpp)
    if(MSVC)
        target_compile_options(actio_planning_read_group_test PRIVATE /utf-8)
    endif()
    target_link_libraries(actio_planning_read_group_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_planning_read_group_test)
    add_test(NAME actio_planning_read_group_boundary COMMAND actio_planning_read_group_test)
    set_tests_properties(actio_planning_read_group_boundary PROPERTIES ENVIRONMENT "TZ=Asia/Tokyo")
    add_executable(actio_group_events_test tests/group_events.cpp)
    target_include_directories(actio_group_events_test PRIVATE src/ws src/db)
    target_link_libraries(actio_group_events_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_group_events_test)
    add_test(NAME actio_group_events_boundary COMMAND actio_group_events_test)
    add_executable(actio_websocket_test tests/websocket.cpp)
    target_include_directories(actio_websocket_test PRIVATE src/ws)
    target_link_libraries(actio_websocket_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_websocket_test)
    add_test(NAME actio_websocket_boundary COMMAND actio_websocket_test)
    add_executable(actio_external_api_test tests/external_api.cpp)
    target_include_directories(actio_external_api_test PRIVATE src/http)
    target_link_libraries(actio_external_api_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_external_api_test)
    add_test(NAME actio_external_api_boundary COMMAND actio_external_api_test)
    add_executable(actio_issue_extensions_test tests/issue_extensions.cpp)
    target_link_libraries(actio_issue_extensions_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_issue_extensions_test)
    add_test(NAME actio_issue_extensions_boundary COMMAND actio_issue_extensions_test)
    foreach(link_test service_link delegation_link)
        add_executable(actio_${link_test}_test tests/${link_test}.cpp)
        target_include_directories(actio_${link_test}_test PRIVATE src/wire areas/access/tests)
        target_link_libraries(actio_${link_test}_test PRIVATE actio_service_link Celeritas::celeritas OpenSSL::Crypto)
        if(MSVC)
            target_compile_options(actio_${link_test}_test PRIVATE /utf-8)
        endif()
        lorica_harden_target(actio_${link_test}_test)
        actio_place_libraries(actio_${link_test}_test)
        add_test(NAME actio_${link_test} COMMAND actio_${link_test}_test)
        set_tests_properties(actio_${link_test} PROPERTIES TIMEOUT 300)
    endforeach()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(actio_service_link_test PRIVATE OpenSSL::SSL)
        add_test(NAME actio_v4_ipc COMMAND actio_service_link_test ipc)
        set_tests_properties(actio_v4_ipc PROPERTIES TIMEOUT 180)
    endif()
    add_executable(actio_areas_test tests/areas.cpp)
    target_include_directories(actio_areas_test PRIVATE src/db)
    target_link_libraries(actio_areas_test PRIVATE actio_concordia_http)
    lorica_harden_target(actio_areas_test)
    add_test(NAME actio_areas_boundary COMMAND actio_areas_test)
    foreach(entry IN LISTS area_tests)
        string(REPLACE "|" ";" entry "${entry}")
        list(GET entry 0 area)
        list(GET entry 1 source)
        get_filename_component(name "${source}" NAME_WE)
        set(target "actio_area_${area}_${name}")
        add_executable(${target} "${source}")
        if(MSVC)
            target_compile_options(${target} PRIVATE /utf-8)
        endif()
        target_include_directories(${target} PRIVATE "areas/${area}" tests src/db src/http src/ws contracts)
        target_link_libraries(${target} PRIVATE actio_concordia_http portus::postgres Lorica::boundary OpenSSL::Crypto)
        lorica_harden_target(${target})
        add_test(NAME ${target} COMMAND ${target})
        set_tests_properties(${target} PROPERTIES ENVIRONMENT "TZ=UTC")
    endforeach()
    if(WIN32)
        find_path(ACTIO_LIBPQ_DLL_DIR NAMES libpq.dll HINTS "${PostgreSQL_LIBRARY_DIRS}/../bin" REQUIRED)
        set_tests_properties(actio_postgres_boundary PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${ACTIO_LIBPQ_DLL_DIR}")
    endif()
endif()
