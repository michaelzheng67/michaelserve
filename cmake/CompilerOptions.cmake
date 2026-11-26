# Warnings: treat the compiler as a free code reviewer.
function(michaelserve_set_warnings target)
  target_compile_options(${target} PRIVATE
    -Wall -Wextra -Wpedantic
    -Wshadow            # a local hiding a member is a classic bug source
    -Wno-sign-compare   # owner's call: int/size_t cast noise isn't worth it here
    -Wnon-virtual-dtor  # deleting via base pointer without virtual dtor = UB
    -Wold-style-cast
    -Woverloaded-virtual
    -Werror)
endfunction()

# Sanitizers apply globally (including gtest) so instrumented and
# non-instrumented code never mix.
if(MICHAELSERVE_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer
                      -fno-sanitize-recover=undefined)  # UB => test fails, not just a log line
  add_link_options(-fsanitize=address,undefined)
endif()

if(MICHAELSERVE_NATIVE)
  add_compile_options(-march=native)
endif()
