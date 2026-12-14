file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${FIXTURE}/" DESTINATION "${WORK}/fixture")

set(PROJECT "${WORK}/fixture/app")
set(REGISTRY "default=${WORK}/fixture/registry")
set(PACKAGE_HOME "${WORK}/home")
set(PACKAGE_CACHE "${PACKAGE_HOME}/store")

execute_process(
    COMMAND "${PROGRAM}" package requirements "${PROJECT}" --target linux
    RESULT_VARIABLE requirements_result
    OUTPUT_VARIABLE requirements_output
    ERROR_VARIABLE requirements_error
)
if(NOT requirements_result EQUAL 0 OR
   NOT requirements_output STREQUAL
       "format foundation.package.requirements/v1\nregistry default example.greeting ^1.0.0\n")
    message(FATAL_ERROR
        "package requirements report is invalid: ${requirements_error}${requirements_output}")
endif()

execute_process(
    COMMAND "${PROGRAM}" package select "^1.0.0" "1.0.0" "2.0.0" "1.4.2"
    RESULT_VARIABLE select_result
    OUTPUT_VARIABLE select_output
    ERROR_VARIABLE select_error
)
if(NOT select_result EQUAL 0 OR NOT select_output STREQUAL "1.4.2\n")
    message(FATAL_ERROR
        "package version selection failed: ${select_error}${select_output}")
endif()

execute_process(
    COMMAND "${PROGRAM}" package resolve "${PROJECT}" --registry "${REGISTRY}"
    RESULT_VARIABLE resolve_result
    OUTPUT_VARIABLE resolve_output
    ERROR_VARIABLE resolve_error
)
if(NOT resolve_result EQUAL 0)
    message(FATAL_ERROR "package resolve failed: ${resolve_error}")
endif()
if(NOT resolve_output MATCHES "changed .*foundation.lock" OR
   NOT resolve_output MATCHES "resolved 2 packages")
    message(FATAL_ERROR "package resolve did not report its mutation: ${resolve_output}")
endif()

execute_process(
    COMMAND "${PROGRAM}" package locked "${PROJECT}"
    RESULT_VARIABLE locked_result
    OUTPUT_VARIABLE locked_output
    ERROR_VARIABLE locked_error
)
string(CONCAT expected_locked_output
    "format foundation.package.locked/v1\n"
    "target ${HOST_TARGET}\n"
    "registry default example.greeting 1.0.0 "
    "sha256:0bc682288bc50e8572e3deba8ff889750aeabcb836ab65dd5e0e1ccd121daa71\n")
if(NOT locked_result EQUAL 0 OR NOT locked_output STREQUAL expected_locked_output)
    message(FATAL_ERROR
        "package lock report is invalid: ${locked_error}${locked_output}")
endif()

execute_process(
    COMMAND "${PROGRAM}" package fetch "${PROJECT}" --cache "${PACKAGE_CACHE}"
            --registry "${REGISTRY}"
    RESULT_VARIABLE fetch_result
    OUTPUT_VARIABLE fetch_output
    ERROR_VARIABLE fetch_error
)
if(NOT fetch_result EQUAL 0)
    message(FATAL_ERROR "package fetch failed: ${fetch_error}")
endif()
if(NOT fetch_output MATCHES "changed .*sha256/")
    message(FATAL_ERROR "package fetch did not report its mutation: ${fetch_output}")
endif()

execute_process(
    COMMAND "${PROGRAM}" package fetch "${PROJECT}" --cache "${PACKAGE_CACHE}"
            --registry "${REGISTRY}"
    RESULT_VARIABLE repeated_fetch_result
    OUTPUT_VARIABLE repeated_fetch_output
    ERROR_VARIABLE repeated_fetch_error
)
if(NOT repeated_fetch_result EQUAL 0)
    message(FATAL_ERROR "repeated package fetch failed: ${repeated_fetch_error}")
endif()
if(NOT repeated_fetch_output MATCHES "verified .*sha256/")
    message(FATAL_ERROR "repeated package fetch was not idempotent: ${repeated_fetch_output}")
endif()

set(NEWER_REGISTRY_ROOT "${WORK}/newer-registry")
file(COPY "${WORK}/fixture/registry/" DESTINATION "${NEWER_REGISTRY_ROOT}")
file(COPY "${WORK}/fixture/registry/example.greeting/1.0.0/"
     DESTINATION "${NEWER_REGISTRY_ROOT}/example.greeting/1.1.0")
file(READ "${NEWER_REGISTRY_ROOT}/example.greeting/1.1.0/foundation.package" newer_manifest)
string(REPLACE "version 1.0.0" "version 1.1.0" newer_manifest "${newer_manifest}")
file(WRITE "${NEWER_REGISTRY_ROOT}/example.greeting/1.1.0/foundation.package" "${newer_manifest}")
file(READ "${PROJECT}/foundation.lock" lock_before_newer_release)
execute_process(
    COMMAND "${PROGRAM}" package fetch "${PROJECT}" --cache "${PACKAGE_CACHE}"
            --registry "default=${NEWER_REGISTRY_ROOT}"
    RESULT_VARIABLE newer_fetch_result
    OUTPUT_VARIABLE newer_fetch_output
    ERROR_VARIABLE newer_fetch_error
)
file(READ "${PROJECT}/foundation.lock" lock_after_newer_release)
if(NOT newer_fetch_result EQUAL 0 OR
   NOT lock_before_newer_release STREQUAL lock_after_newer_release)
    message(FATAL_ERROR
        "a newer release made a valid lock stale: ${newer_fetch_error}${newer_fetch_output}")
endif()

file(READ "${PROJECT}/foundation.package" project_manifest)
string(REPLACE "dependency example.greeting ^1.0.0" "dependency example.greeting ^1.1.0"
       raised_manifest "${project_manifest}")
if(raised_manifest STREQUAL project_manifest)
    message(FATAL_ERROR "the workflow project does not require example.greeting ^1.0.0")
endif()
file(WRITE "${PROJECT}/foundation.package" "${raised_manifest}")
execute_process(
    COMMAND "${PROGRAM}" package fetch "${PROJECT}" --cache "${PACKAGE_CACHE}"
            --registry "default=${NEWER_REGISTRY_ROOT}"
    RESULT_VARIABLE stale_fetch_result
    OUTPUT_VARIABLE stale_fetch_output
    ERROR_VARIABLE stale_fetch_error
)
file(WRITE "${PROJECT}/foundation.package" "${project_manifest}")
if(stale_fetch_result EQUAL 0 OR
   NOT stale_fetch_error MATCHES
       "FDN4105: package lock is stale: example.greeting is locked at 1.0.0 but example.app requires \\^1.1.0; run package resolve")
    message(FATAL_ERROR
        "a stale lock does not name the package that changed: ${stale_fetch_error}${stale_fetch_output}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_HOME=${PACKAGE_HOME}"
            "${PROGRAM}" format --check "${PROJECT}"
    RESULT_VARIABLE format_result
    OUTPUT_VARIABLE format_output
    ERROR_VARIABLE format_error
)
if(NOT format_result EQUAL 0)
    message(FATAL_ERROR "locked project format check failed: ${format_error}${format_output}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env
            "FOUNDATION_HOME=${WORK}/missing-format-home"
            "${PROGRAM}" format --check "${PROJECT}"
    RESULT_VARIABLE offline_format_result
    OUTPUT_VARIABLE offline_format_output
    ERROR_VARIABLE offline_format_error
)
if(offline_format_result EQUAL 0 OR NOT offline_format_error MATCHES "FDN4070")
    message(FATAL_ERROR
        "offline formatting without locked content did not fail clearly: ${offline_format_error}")
endif()

execute_process(
    COMMAND "${PROGRAM}" package verify "${PROJECT}" --cache "${PACKAGE_CACHE}"
    RESULT_VARIABLE verify_result
    OUTPUT_VARIABLE verify_output
    ERROR_VARIABLE verify_error
)
if(NOT verify_result EQUAL 0)
    message(FATAL_ERROR "package verify failed: ${verify_error}")
endif()
if(NOT verify_output MATCHES "verified .*sha256/" OR
   NOT verify_output MATCHES "verified .*local")
    message(FATAL_ERROR "package verify omitted a locked package: ${verify_output}")
endif()

execute_process(
    COMMAND "${PROGRAM}" package resolve
            "${WORK}/fixture/registry/example.greeting/1.0.0" --target linux
    RESULT_VARIABLE package_check_resolve_result
    OUTPUT_VARIABLE package_check_resolve_output
    ERROR_VARIABLE package_check_resolve_error
)
if(NOT package_check_resolve_result EQUAL 0)
    message(FATAL_ERROR
        "library package resolve failed: ${package_check_resolve_error}${package_check_resolve_output}")
endif()
execute_process(
    COMMAND "${PROGRAM}" package check
            "${WORK}/fixture/registry/example.greeting/1.0.0" --target linux
    RESULT_VARIABLE package_check_result
    OUTPUT_VARIABLE package_check_output
    ERROR_VARIABLE package_check_error
)
if(NOT package_check_result EQUAL 0)
    message(FATAL_ERROR
        "library package check failed: ${package_check_error}${package_check_output}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_HOME=${PACKAGE_HOME}"
            "${PROGRAM}" check "${PROJECT}"
    RESULT_VARIABLE check_result
    OUTPUT_VARIABLE check_output
    ERROR_VARIABLE check_error
)
if(NOT check_result EQUAL 0)
    message(FATAL_ERROR "locked project check failed: ${check_error}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "FOUNDATION_HOME=${PACKAGE_HOME}"
            "${PROGRAM}" run "${PROJECT}"
    RESULT_VARIABLE run_result
    OUTPUT_VARIABLE run_output
    ERROR_VARIABLE run_error
)
if(NOT run_result EQUAL 0 OR NOT run_output STREQUAL "hello from cache\n42\n")
    message(FATAL_ERROR "locked project run failed: ${run_error}${run_output}")
endif()

execute_process(
    COMMAND "${PROGRAM}" package verify "${PROJECT}" --cache "${WORK}/missing-cache"
    RESULT_VARIABLE offline_result
    OUTPUT_VARIABLE offline_output
    ERROR_VARIABLE offline_error
)
if(offline_result EQUAL 0 OR NOT offline_error MATCHES "FDN4070")
    message(FATAL_ERROR "missing offline artifact did not fail clearly: ${offline_error}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env
            "FOUNDATION_HOME=${WORK}/missing-build-home"
            "${PROGRAM}" check "${PROJECT}"
    RESULT_VARIABLE offline_check_result
    OUTPUT_VARIABLE offline_check_output
    ERROR_VARIABLE offline_check_error
)
if(offline_check_result EQUAL 0 OR NOT offline_check_error MATCHES "FDN4070")
    message(FATAL_ERROR
        "offline compilation without locked content did not fail clearly: ${offline_check_error}")
endif()

file(MAKE_DIRECTORY "${PACKAGE_CACHE}/sha256/.tmp-interrupted")
file(WRITE "${PACKAGE_CACHE}/sha256/.tmp-interrupted/partial" "partial")
execute_process(
    COMMAND "${PROGRAM}" package prune "${PROJECT}" --cache "${PACKAGE_CACHE}"
    RESULT_VARIABLE prune_result
    OUTPUT_VARIABLE prune_output
    ERROR_VARIABLE prune_error
)
if(NOT prune_result EQUAL 0)
    message(FATAL_ERROR "package prune failed: ${prune_error}")
endif()
if(NOT prune_output MATCHES "changed .*[.]tmp-interrupted")
    message(FATAL_ERROR "package prune omitted interrupted staging: ${prune_output}")
endif()

execute_process(
    COMMAND "${PROGRAM}" package inspect "${PROJECT}"
    RESULT_VARIABLE inspect_result
    OUTPUT_VARIABLE inspect_output
    ERROR_VARIABLE inspect_error
)
if(NOT inspect_result EQUAL 0 OR
   NOT inspect_output MATCHES "format foundation.package/v1" OR
   NOT inspect_output MATCHES "format foundation.lock/v1")
    message(FATAL_ERROR "package inspect failed: ${inspect_error}${inspect_output}")
endif()

set(SNAPSHOT "${WORK}/snapshot")
execute_process(
    COMMAND "${PROGRAM}" package snapshot "${PROJECT}" -o "${SNAPSHOT}"
    RESULT_VARIABLE snapshot_result
    OUTPUT_VARIABLE snapshot_output
    ERROR_VARIABLE snapshot_error
)
if(NOT snapshot_result EQUAL 0 OR
   NOT snapshot_output MATCHES "name example.app" OR
   NOT snapshot_output MATCHES "version 1.0.0" OR
   NOT snapshot_output MATCHES "digest sha256:" OR
   NOT snapshot_output MATCHES "files 2")
    message(FATAL_ERROR "package snapshot failed: ${snapshot_error}${snapshot_output}")
endif()
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E compare_files
            "${PROJECT}/src/main.fn" "${SNAPSHOT}/src/main.fn"
    RESULT_VARIABLE snapshot_source_result
)
if(NOT snapshot_source_result EQUAL 0 OR NOT EXISTS "${SNAPSHOT}/foundation.package" OR
   EXISTS "${SNAPSHOT}/foundation.lock")
    message(FATAL_ERROR "package snapshot did not preserve the canonical source set")
endif()
execute_process(
    COMMAND "${PROGRAM}" package snapshot "${PROJECT}" -o "${SNAPSHOT}"
    RESULT_VARIABLE repeated_snapshot_result
    ERROR_VARIABLE repeated_snapshot_error
)
if(repeated_snapshot_result EQUAL 0 OR NOT repeated_snapshot_error MATCHES "FDN4114")
    message(FATAL_ERROR "package snapshot replaced an existing output")
endif()

set(NATIVE_PROJECT "${WORK}/fixture/native")
set(NATIVE_SNAPSHOT "${WORK}/native-snapshot")
execute_process(
    COMMAND "${PROGRAM}" package snapshot "${NATIVE_PROJECT}" -o "${NATIVE_SNAPSHOT}"
    RESULT_VARIABLE native_snapshot_result
    OUTPUT_VARIABLE native_snapshot_output
    ERROR_VARIABLE native_snapshot_error
)
if(NOT native_snapshot_result EQUAL 0 OR
   NOT native_snapshot_output MATCHES "name example.native" OR
   NOT native_snapshot_output MATCHES "files 3")
    message(FATAL_ERROR
        "native package snapshot failed: ${native_snapshot_error}${native_snapshot_output}")
endif()
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E compare_files
            "${NATIVE_PROJECT}/foreign/native.c" "${NATIVE_SNAPSHOT}/foreign/native.c"
    RESULT_VARIABLE native_foreign_result
)
execute_process(
    COMMAND "${PROGRAM}" package resolve "${NATIVE_SNAPSHOT}" --target linux
    RESULT_VARIABLE native_resolve_result
    OUTPUT_VARIABLE native_resolve_output
    ERROR_VARIABLE native_resolve_error
)
if(NOT native_foreign_result EQUAL 0 OR NOT native_resolve_result EQUAL 0)
    message(FATAL_ERROR
        "native snapshot omitted its foreign source: ${native_resolve_error}${native_resolve_output}")
endif()
execute_process(
    COMMAND "${PROGRAM}" package resolve . --target linux
    WORKING_DIRECTORY "${NATIVE_SNAPSHOT}"
    RESULT_VARIABLE relative_resolve_result
    OUTPUT_VARIABLE relative_resolve_output
    ERROR_VARIABLE relative_resolve_error
)
execute_process(
    COMMAND "${PROGRAM}" package fetch . --cache "${WORK}/relative-cache"
    WORKING_DIRECTORY "${NATIVE_SNAPSHOT}"
    RESULT_VARIABLE relative_fetch_result
    OUTPUT_VARIABLE relative_fetch_output
    ERROR_VARIABLE relative_fetch_error
)
if(NOT relative_resolve_result EQUAL 0 OR NOT relative_fetch_result EQUAL 0)
    message(FATAL_ERROR
        "relative project path rejected its foreign source: "
        "${relative_resolve_error}${relative_fetch_error}")
endif()

execute_process(
    COMMAND "${PROGRAM}" package init "${WORK}/initialized" example.initialized
    RESULT_VARIABLE init_result
    OUTPUT_VARIABLE init_output
    ERROR_VARIABLE init_error
)
if(NOT init_result EQUAL 0)
    message(FATAL_ERROR "package init failed: ${init_error}")
endif()
if(NOT init_output MATCHES "changed .*foundation.package")
    message(FATAL_ERROR "package init omitted its manifest mutation: ${init_output}")
endif()
execute_process(
    COMMAND "${PROGRAM}" package locked "${WORK}/initialized"
    RESULT_VARIABLE absent_lock_result
    OUTPUT_VARIABLE absent_lock_output
    ERROR_VARIABLE absent_lock_error
)
if(NOT absent_lock_result EQUAL 0 OR NOT absent_lock_output STREQUAL
   "format foundation.package.locked/v1\nabsent\n")
    message(FATAL_ERROR
        "absent package lock report is invalid: ${absent_lock_error}${absent_lock_output}")
endif()
file(READ "${WORK}/initialized/foundation.package" initialized_manifest)
if(NOT initialized_manifest MATCHES "language 1")
    message(FATAL_ERROR "package init omitted the Foundation language level")
endif()
if(NOT initialized_manifest MATCHES "fcs standard")
    message(FATAL_ERROR "package init omitted the explicit Standard profile")
endif()
file(GLOB init_staging "${WORK}/initialized/.foundation.package.tmp-*")
if(init_staging)
    message(FATAL_ERROR "package init left staging content: ${init_staging}")
endif()

set(EXISTING_PROJECT "${WORK}/existing")
file(MAKE_DIRECTORY "${EXISTING_PROJECT}")
file(WRITE "${EXISTING_PROJECT}/foundation.package"
    "format foundation.package/v1\n"
    "name example.existing\n"
    "version 0.1.0\n"
    "sdk ^0.1.0\n"
    "source src\n")
execute_process(
    COMMAND "${PROGRAM}" package init "${EXISTING_PROJECT}" example.replacement
    RESULT_VARIABLE repeated_init_result
    OUTPUT_VARIABLE repeated_init_output
    ERROR_VARIABLE repeated_init_error
)
if(repeated_init_result EQUAL 0 OR NOT repeated_init_error MATCHES "FDN4103")
    message(FATAL_ERROR "package init replaced an existing manifest: ${repeated_init_error}")
endif()
if(EXISTS "${EXISTING_PROJECT}/src")
    message(FATAL_ERROR "package init mutated a project after finding an existing manifest")
endif()

file(COPY "${CMAKE_CURRENT_LIST_DIR}/projects/contract-constraint-package/"
     DESTINATION "${WORK}/path-refresh")
set(refresh_project "${WORK}/path-refresh/app")
set(refresh_dependency "${WORK}/path-refresh/api")
execute_process(COMMAND "${PROGRAM}" package resolve "${refresh_project}"
    RESULT_VARIABLE refresh_resolve_result ERROR_VARIABLE refresh_resolve_error)
if(NOT refresh_resolve_result EQUAL 0)
    message(FATAL_ERROR "could not resolve path refresh fixture: ${refresh_resolve_error}")
endif()
file(APPEND "${refresh_dependency}/src/api.fn" "\n// Modify the locked source.\n")
execute_process(COMMAND "${PROGRAM}" package digest "${refresh_dependency}"
    RESULT_VARIABLE refresh_digest_result OUTPUT_VARIABLE refresh_digest
    OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT refresh_digest_result EQUAL 0 OR NOT refresh_digest MATCHES "^sha256:[0-9a-f]+$")
    message(FATAL_ERROR "could not calculate path package digest: ${refresh_digest}")
endif()
execute_process(COMMAND "${PROGRAM}" package refresh-paths "${refresh_project}"
    RESULT_VARIABLE refresh_result ERROR_VARIABLE refresh_error)
file(READ "${refresh_project}/foundation.lock" refreshed_lock)
if(NOT refresh_result EQUAL 0 OR NOT refreshed_lock MATCHES "${refresh_digest}")
    message(FATAL_ERROR "path digest was not refreshed: ${refresh_error}")
endif()
file(APPEND "${refresh_dependency}/foundation.package"
    "dependency test.missing 1.0.0 path ../missing\n")
execute_process(COMMAND "${PROGRAM}" package refresh-paths "${refresh_project}"
    RESULT_VARIABLE refresh_stale_result)
file(READ "${refresh_project}/foundation.lock" lock_after_failed_refresh)
if(refresh_stale_result EQUAL 0 OR NOT lock_after_failed_refresh STREQUAL refreshed_lock)
    message(FATAL_ERROR "path refresh accepted a changed dependency graph")
endif()
