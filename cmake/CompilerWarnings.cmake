include_guard(GLOBAL)


# sbx_target_set_compiler_warnings(<target>): the warning set for libsbx and every project built on it.
function(sbx_target_set_compiler_warnings target)
  set(warning_options_gnu_clang
    -Wall
    -Wextra
    -Wpedantic
    -Wcast-align
    -Wconversion
    -Wdouble-promotion
    -Wformat=2
    -Wnon-virtual-dtor
    -Wnull-dereference
    -Wold-style-cast
    -Woverloaded-virtual
    -Wsign-conversion
    -Wunused
  )

  set(warning_options_gnu
    -Wduplicated-branches
    -Wduplicated-cond
    -Wlogical-op
    -Wuseless-cast
    -Winvalid-pch
  )

  set(warning_options_msvc
    /W4
    /permissive-
  )

  target_compile_options(
    ${target}
    PRIVATE
      "$<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:${warning_options_gnu_clang}>"
      "$<$<COMPILE_LANG_AND_ID:CXX,GNU>:${warning_options_gnu}>"
      "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:${warning_options_msvc}>"
  )
endfunction()
