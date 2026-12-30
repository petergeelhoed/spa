
# tests/CMakeLists.txt

# 1) Create input at configure time (exact content, including trailing newline)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/input_testnoon.txt " 1766401980 \n1766461980\n")

# cosine_fit: samples of 3 + 2*cos(2*pi*x/8)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/input_cosine_fit.txt
     "0 5\n2 3\n4 1\n6 3\n8 5\n10 3\n12 1\n14 3\n")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/input_function_fit.txt
     "1 1\n4 2\n9 5\n16 10\n")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/input_function_fit_minimum.txt
     "0 0\n1 2\n")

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

add_test(
  NAME function_fit_expression
  COMMAND /bin/sh -c
          "\"$<TARGET_FILE:function_fit>\" --func='a+b*x-sqrt(cI*x)' < \"${CMAKE_CURRENT_BINARY_DIR}/input_function_fit.txt\""
)
set_tests_properties(function_fit_expression PROPERTIES
  PASS_REGULAR_EXPRESSION "cI = 3\\.99"
)

add_test(
  NAME function_fit_initial_values
  COMMAND /bin/sh -c
          "\"$<TARGET_FILE:function_fit>\" --func='a+b*x-sqrt(cI*x)' --initial=a=2,b=1,cI=4 < \"${CMAKE_CURRENT_BINARY_DIR}/input_function_fit.txt\""
)
set_tests_properties(function_fit_initial_values PROPERTIES
  PASS_REGULAR_EXPRESSION "cI = 4"
)

add_test(
  NAME function_fit_minimum_points
  COMMAND /bin/sh -c
          "\"$<TARGET_FILE:function_fit>\" --func='a*x' < \"${CMAKE_CURRENT_BINARY_DIR}/input_function_fit_minimum.txt\""
)
set_tests_properties(function_fit_minimum_points PROPERTIES
  PASS_REGULAR_EXPRESSION "a = 1\\.99"
)

add_test(
  NAME function_fit_cosine_local_minimum
  COMMAND /bin/sh -c
          "seq 1 40 | awk '{print $1,12+14*cos(2*3.1415*$1/5)}' | \"$<TARGET_FILE:function_fit>\" --func='a+c*cos(pi*2*x/f)' --initial=f=6 > /dev/null"
)
set_tests_properties(function_fit_cosine_local_minimum PROPERTIES
  PASS_REGULAR_EXPRESSION "f = 5\\.477"
)

# 2) Single test: run noon and compare outputs (no newlines in -c string)
add_test(
  NAME testnoon
  COMMAND /bin/sh -c
          "set -e; \
           \"$<TARGET_FILE:noon>\" < \"${CMAKE_CURRENT_BINARY_DIR}/input_testnoon.txt\" > \"${CMAKE_CURRENT_BINARY_DIR}/actual_testnoon.txt\"; \
           \"${CMAKE_COMMAND}\" -E compare_files \"${CMAKE_CURRENT_BINARY_DIR}/actual_testnoon.txt\" \"${CMAKE_CURRENT_SOURCE_DIR}/expected_testnoon.txt\""
)

