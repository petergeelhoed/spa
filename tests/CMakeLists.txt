
# tests/CMakeLists.txt

# 1) Create input at configure time (exact content, including trailing newline)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/input_testnoon.txt " 1766401980 \n1766461980\n")

# cosine_fit: samples of 3 + 2*cos(2*pi*x/8)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/input_cosine_fit.txt
     "0 5\n2 3\n4 1\n6 3\n8 5\n10 3\n12 1\n14 3\n")

add_test(
  NAME cosine_fit_auto
  COMMAND /bin/sh -c
          "\"$<TARGET_FILE:cosine_fit>\" < \"${CMAKE_CURRENT_BINARY_DIR}/input_cosine_fit.txt\""
)
set_tests_properties(cosine_fit_auto PROPERTIES
  PASS_REGULAR_EXPRESSION "period += (8|8\\.000000[0-9]*|7\\.999999[0-9]*)\n")

# A wrong period must be kept, not refitted
add_test(
  NAME cosine_fit_fixed_period
  COMMAND /bin/sh -c
          "\"$<TARGET_FILE:cosine_fit>\" -p 5 < \"${CMAKE_CURRENT_BINARY_DIR}/input_cosine_fit.txt\""
)
set_tests_properties(cosine_fit_fixed_period PROPERTIES
  PASS_REGULAR_EXPRESSION "period += 5\n")

# 2) Single test: run noon and compare outputs (no newlines in -c string)
add_test(
  NAME testnoon
  COMMAND /bin/sh -c
          "set -e; \
           \"$<TARGET_FILE:noon>\" < \"${CMAKE_CURRENT_BINARY_DIR}/input_testnoon.txt\" > \"${CMAKE_CURRENT_BINARY_DIR}/actual_testnoon.txt\"; \
           \"${CMAKE_COMMAND}\" -E compare_files \"${CMAKE_CURRENT_BINARY_DIR}/actual_testnoon.txt\" \"${CMAKE_CURRENT_SOURCE_DIR}/expected_testnoon.txt\""
)

