if(NOT DEFINED COMPILER OR NOT DEFINED CC OR NOT DEFINED BACKEND OR NOT DEFINED WORK)
    message(FATAL_ERROR "missing GLib callback test input")
endif()

find_program(PKG_CONFIG pkg-config REQUIRED)
execute_process(COMMAND "${PKG_CONFIG}" --cflags gio-2.0
    RESULT_VARIABLE config_result OUTPUT_VARIABLE flags OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT config_result EQUAL 0)
    message(FATAL_ERROR "cannot locate GIO development headers")
endif()
separate_arguments(flags NATIVE_COMMAND "${flags}")
file(MAKE_DIRECTORY "${WORK}")
set(fixture "${WORK}/c_callback_glib.o")
execute_process(COMMAND "${CC}" -std=c11 -Wall -Wextra -Werror ${flags}
    -c "${CMAKE_CURRENT_LIST_DIR}/fixtures/c_callback_glib.c" -o "${fixture}"
    RESULT_VARIABLE compile_result)
if(NOT compile_result EQUAL 0)
    message(FATAL_ERROR "cannot build the GLib callback fixture")
endif()

set(source "${CMAKE_CURRENT_LIST_DIR}/cases/accept/c-callback-glib")
set(project "${WORK}/project")
file(MAKE_DIRECTORY "${project}/src")
configure_file("${source}.fn" "${project}/src/main.fn" COPYONLY)
file(WRITE "${project}/foundation.package"
    "format foundation.package/v1\nname sample.callback\nversion 1.0.0\nlanguage 1\nsource src\nnative_library c\nnative_name callback_glib\nnative_link gio-2.0\nnative_link gobject-2.0\nnative_link glib-2.0\n")
execute_process(COMMAND "${COMPILER}" package resolve "${project}" RESULT_VARIABLE resolve_result)
if(NOT resolve_result EQUAL 0)
    message(FATAL_ERROR "cannot resolve the GLib callback fixture")
endif()
execute_process(COMMAND "${COMPILER}" run "${project}" --backend "${BACKEND}"
    --native "${fixture}"
    RESULT_VARIABLE run_result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 20)
if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "GLib callback fixture failed with ${run_result}:\n${error}")
endif()
file(READ "${source}.out" expected)
if(NOT output STREQUAL expected)
    message(FATAL_ERROR "GLib callback output mismatch:\nexpected:\n${expected}actual:\n${output}")
endif()
