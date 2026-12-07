include_guard(GLOBAL)

# sbx_get_commit_hash(HASH <variable>): sets the variable in the caller's scope to the short hash of the checked-out commit, or "unknown" outside a git checkout.
function(sbx_get_commit_hash)
  cmake_parse_arguments(PARSE_ARGV 0 arg "" "HASH" "")

  if(NOT arg_HASH OR arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "sbx_get_commit_hash(HASH <variable>)")
  endif()

  set(hash "unknown")

  find_package(Git QUIET)

  if(GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
    execute_process(
      COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
      WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
      OUTPUT_VARIABLE hash
      OUTPUT_STRIP_TRAILING_WHITESPACE
    )
  endif()

  set(${arg_HASH} ${hash} PARENT_SCOPE)
endfunction()
