if(NOT DEFINED PROGRAM OR NOT DEFINED FIXTURE OR NOT DEFINED WORK)
    message(FATAL_ERROR "package store assertion requires PROGRAM, FIXTURE, and WORK")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${FIXTURE}/" DESTINATION "${WORK}/fixture")

set(APP "${WORK}/fixture/app")
set(REGISTRY "${WORK}/registry")
set(HOME_ROOT "${WORK}/home")
set(STORE "${HOME_ROOT}/store/sha256")
set(LOCKED_DIGEST "0bc682288bc50e8572e3deba8ff889750aeabcb836ab65dd5e0e1ccd121daa71")
set(user_environment
    "HOME=${WORK}/user"
    "XDG_CACHE_HOME=${WORK}/user/cache"
    "LOCALAPPDATA=${WORK}/user/appdata")
if(CMAKE_HOST_APPLE)
    set(platform_cache "Library/Caches/Foundation")
elseif(CMAKE_HOST_WIN32)
    set(platform_cache "appdata/Foundation")
else()
    set(platform_cache "cache/foundation")
endif()
file(COPY "${WORK}/fixture/registry/" DESTINATION "${REGISTRY}")

# Runs the compiler with the given Foundation home and an isolated user
# directory, so no configuration outside the work directory is read.
function(run_store label home)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
                "FOUNDATION_HOME=${home}"
                ${user_environment}
                "${PROGRAM}" ${ARGN}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
    )
    set(store_status "${status}" PARENT_SCOPE)
    set(store_output "${output}" PARENT_SCOPE)
    set(store_error "${error}" PARENT_SCOPE)
endfunction()

function(require_store label home)
    run_store("${label}" "${home}" ${ARGN})
    if(NOT store_status EQUAL 0)
        message(FATAL_ERROR "${label} failed:\n${store_output}${store_error}")
    endif()
    set(store_output "${store_output}" PARENT_SCOPE)
endfunction()

function(require_store_failure label code home)
    run_store("${label}" "${home}" ${ARGN})
    if(store_status EQUAL 0 OR NOT store_error MATCHES "${code}")
        message(FATAL_ERROR "${label} did not report ${code}:\n${store_output}${store_error}")
    endif()
    set(store_error "${store_error}" PARENT_SCOPE)
endfunction()

function(write_registries home)
    file(MAKE_DIRECTORY "${home}")
    file(WRITE "${home}/registries.conf"
        "format foundation.registries/v1\n"
        "registry default ${REGISTRY}\n")
endfunction()

function(count_store_entries home output)
    file(GLOB entries LIST_DIRECTORIES true "${home}/store/sha256/*")
    list(LENGTH entries count)
    set(${output} "${count}" PARENT_SCOPE)
endfunction()

write_registries("${HOME_ROOT}")
file(REMOVE "${APP}/foundation.lock")
require_store("resolve with the configured registry" "${HOME_ROOT}" package resolve "${APP}")
if(NOT store_output MATCHES "resolved 2 packages")
    message(FATAL_ERROR "configured registry was not used:\n${store_output}")
endif()
file(READ "${APP}/foundation.lock" pinned_lock)
if(NOT pinned_lock MATCHES "package example.greeting 1.0.0 sha256:${LOCKED_DIGEST}")
    message(FATAL_ERROR "resolution did not lock example.greeting 1.0.0:\n${pinned_lock}")
endif()

file(COPY "${REGISTRY}/example.greeting/1.0.0/" DESTINATION "${REGISTRY}/example.greeting/1.1.0")
file(READ "${REGISTRY}/example.greeting/1.1.0/foundation.package" newer_manifest)
string(REPLACE "version 1.0.0" "version 1.1.0" newer_manifest "${newer_manifest}")
file(WRITE "${REGISTRY}/example.greeting/1.1.0/foundation.package" "${newer_manifest}")

foreach(name IN ITEMS second shared)
    file(COPY "${APP}/" DESTINATION "${WORK}/fixture/${name}")
endforeach()
file(REMOVE "${WORK}/fixture/second/foundation.lock")
require_store("resolve a second project" "${HOME_ROOT}" package resolve "${WORK}/fixture/second")
file(READ "${WORK}/fixture/second/foundation.lock" second_lock)
if(NOT second_lock MATCHES "package example.greeting 1.1.0 ")
    message(FATAL_ERROR "the second project did not select the newer release:\n${second_lock}")
endif()
require_store("fetch the newer release" "${HOME_ROOT}" package fetch "${WORK}/fixture/second")

require_store("fetch a lock pinning the older release" "${HOME_ROOT}" package fetch "${APP}")
file(READ "${APP}/foundation.lock" fetched_lock)
if(NOT fetched_lock STREQUAL pinned_lock OR
   NOT store_output MATCHES "changed [^\n]*/store/sha256/${LOCKED_DIGEST}")
    message(FATAL_ERROR "a newer release made the lock stale:\n${store_output}")
endif()
require_store("run with the older release" "${HOME_ROOT}" run "${APP}")
if(NOT store_output STREQUAL "hello from cache\n42\n")
    message(FATAL_ERROR "locked project output is invalid:\n${store_output}")
endif()

require_store("fetch a project sharing the dependency" "${HOME_ROOT}"
    package fetch "${WORK}/fixture/shared")
if(NOT store_output MATCHES "verified [^\n]*/store/sha256/${LOCKED_DIGEST}")
    message(FATAL_ERROR "the shared dependency was stored again:\n${store_output}")
endif()
count_store_entries("${HOME_ROOT}" entries)
if(NOT entries EQUAL 2)
    message(FATAL_ERROR "the store holds ${entries} entries instead of 2")
endif()

file(COPY "${APP}/" DESTINATION "${WORK}/fixture/updated")
require_store("update one locked package" "${HOME_ROOT}"
    package update "${WORK}/fixture/updated" example.greeting)
file(READ "${WORK}/fixture/updated/foundation.lock" updated_lock)
if(NOT store_output MATCHES "changed [^\n]*/fixture/updated/foundation.lock" OR
   NOT updated_lock MATCHES "package example.greeting 1.1.0 ")
    message(FATAL_ERROR "package update did not select the newer release:\n${store_output}${updated_lock}")
endif()
require_store_failure("update a package that is not locked" "FDN4105" "${HOME_ROOT}"
    package update "${WORK}/fixture/updated" example.missing)
if(NOT store_error MATCHES "package example.missing is not a locked registry package")
    message(FATAL_ERROR "package update did not name the missing package:\n${store_error}")
endif()

file(READ "${APP}/foundation.package" app_manifest)
string(REPLACE "dependency example.greeting ^1.0.0" "dependency example.greeting ^2.0.0"
       raised_manifest "${app_manifest}")
file(WRITE "${APP}/foundation.package" "${raised_manifest}")
require_store_failure("fetch with a rejected locked version" "FDN4105" "${HOME_ROOT}"
    package fetch "${APP}")
file(WRITE "${APP}/foundation.package" "${app_manifest}")
if(NOT store_error MATCHES
   "package lock is stale: example.greeting is locked at 1.0.0 but example.app requires \\^2.0.0")
    message(FATAL_ERROR "the stale lock message does not name the requirement:\n${store_error}")
endif()

require_store("offline fetch with a complete store" "${HOME_ROOT}"
    package fetch "${APP}" --offline)
if(NOT store_output MATCHES "verified [^\n]*/store/sha256/${LOCKED_DIGEST}")
    message(FATAL_ERROR "offline fetch did not use the store:\n${store_output}")
endif()
write_registries("${WORK}/offline-home")
require_store_failure("offline fetch with a missing digest" "FDN4130" "${WORK}/offline-home"
    package fetch "${APP}" --offline)
if(NOT store_error MATCHES "sha256:${LOCKED_DIGEST}" OR EXISTS "${WORK}/offline-home/store/sha256")
    message(FATAL_ERROR "offline fetch did not name the missing digest:\n${store_error}")
endif()

require_store("vendor the locked releases" "${HOME_ROOT}"
    package vendor "${APP}" -o "${WORK}/vendor")
if(NOT store_output MATCHES "vendored default example.greeting 1.0.0 " OR
   NOT EXISTS "${WORK}/vendor/example.greeting/1.0.0/foundation.package" OR
   EXISTS "${WORK}/vendor/example.greeting/1.1.0")
    message(FATAL_ERROR "package vendor output is invalid:\n${store_output}")
endif()
require_store("repeat the vendor copy" "${HOME_ROOT}"
    package vendor "${APP}" -o "${WORK}/vendor")
require_store("fetch from the vendored registry" "${WORK}/vendor-home"
    package fetch "${APP}" --registry "default=${WORK}/vendor")
require_store("run from the vendored registry" "${WORK}/vendor-home" run "${APP}")
if(NOT store_output STREQUAL "hello from cache\n42\n")
    message(FATAL_ERROR "vendored project output is invalid:\n${store_output}")
endif()

write_registries("${WORK}/build-home")
require_store("run without a prior fetch" "${WORK}/build-home" run "${APP}")
if(NOT store_output STREQUAL "hello from cache\n42\n" OR
   NOT EXISTS "${WORK}/build-home/store/sha256/${LOCKED_DIGEST}/foundation.package")
    message(FATAL_ERROR "a build did not fetch the exact locked release:\n${store_output}")
endif()

set(legacy "${WORK}/user/${platform_cache}/packages")
require_store("populate a legacy cache" "${HOME_ROOT}"
    package fetch "${APP}" --cache "${legacy}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env --unset=FOUNDATION_HOME
            ${user_environment}
            "${PROGRAM}" package fetch "${APP}"
    RESULT_VARIABLE migrated_status
    OUTPUT_VARIABLE migrated_output
    ERROR_VARIABLE migrated_error
)
if(NOT migrated_status EQUAL 0 OR
   NOT migrated_output MATCHES
       "verified [^\n]*/user/${platform_cache}/store/sha256/${LOCKED_DIGEST}" OR
   migrated_output MATCHES "changed ")
    message(FATAL_ERROR
        "the legacy cache was not imported:\n${migrated_output}${migrated_error}")
endif()
