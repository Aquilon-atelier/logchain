#
# Copyright (c) 2026 Sylvain Ladoux
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     https://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

# The check of the format strings happens at compile time: each case below is
# compiled on its own by a test, and only CASE_VALID may succeed. The compiler
# is run directly, so that these tests can run in parallel.

function(add_format_case case)
    add_test(NAME FormatCheck.${case}
        COMMAND ${CMAKE_CXX_COMPILER} -std=c++26 -freflection -fsyntax-only -DCASE_${case}
                -I${PROJECT_SOURCE_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/format_cases.cpp
    )
endfunction()

add_format_case(VALID)

foreach(case IN ITEMS MISSING_ARGUMENT BAD_SPECIFIER NAMED_NOT_FORMATTED UNBALANCED_BRACE RUNTIME_STRING)
    add_format_case(${case})
    # The diagnostic must come from the check of the message, not from anything
    # else that would make the file fail to compile.
    set_tests_properties(FormatCheck.${case} PROPERTIES PASS_REGULAR_EXPRESSION "FormatMessage")
endforeach()
