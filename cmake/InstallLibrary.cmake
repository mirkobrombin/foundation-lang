# The part of the SDK that every compiler needs, with or without LLVM.
install(DIRECTORY runtime/include/ DESTINATION runtime/include FILES_MATCHING PATTERN "*.h")
install(FILES runtime/local/local.fn DESTINATION runtime/local)
install(DIRECTORY runtime/src/ DESTINATION runtime/src
        FILES_MATCHING PATTERN "*.c" PATTERN "*.h")
install(DIRECTORY std/ DESTINATION std
        FILES_MATCHING PATTERN "*.fn" PATTERN "LICENSE-UNICODE.txt")
install(DIRECTORY foundation/ DESTINATION foundation FILES_MATCHING PATTERN "*.fn")
install(FILES LICENSE-MIT LICENSE-APACHE README.md CONTRIBUTING.md SECURITY.md DESTINATION .)
