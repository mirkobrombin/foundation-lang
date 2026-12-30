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
file(COPY "${ROOT}/tests/fixtures/stage0/" DESTINATION "${OUTPUT}")
