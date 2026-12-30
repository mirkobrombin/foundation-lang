# Copies the sources that stage0 reads to OUTPUT, without those in the list of newer sources.
file(REMOVE_RECURSE "${OUTPUT}")
foreach(directory IN ITEMS examples foundation providers runtime std tests/cases tests/projects)
    get_filename_component(parent "${OUTPUT}/${directory}" DIRECTORY)
    file(COPY "${ROOT}/${directory}" DESTINATION "${parent}")
endforeach()
file(STRINGS "${ROOT}/tests/fixtures/selfhost-sources.txt" newer_sources)
foreach(source IN LISTS newer_sources)
    file(REMOVE_RECURSE "${OUTPUT}/${source}")
endforeach()
# Library sources in a form that stage0 reads, in place of those that need a newer source.
# A copy leaves out a file whose date is the same, so the newer ones go first.
file(GLOB_RECURSE older_sources RELATIVE "${ROOT}/tests/fixtures/stage0" "${ROOT}/tests/fixtures/stage0/*")
foreach(source IN LISTS older_sources)
    file(REMOVE "${OUTPUT}/${source}")
endforeach()
file(COPY "${ROOT}/tests/fixtures/stage0/" DESTINATION "${OUTPUT}")
