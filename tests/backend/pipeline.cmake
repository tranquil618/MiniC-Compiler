set(program "${out}/program${CMAKE_EXECUTABLE_SUFFIX}")
if(WIN32)
    set(program "${out}/program.exe")
endif()
file(MAKE_DIRECTORY "${out}")

function(build_sample source level)
    execute_process(COMMAND "${driver}" "${source}" "${level}" -o "${out}"
        RESULT_VARIABLE status TIMEOUT 60)
    if(NOT status STREQUAL "0" OR NOT EXISTS "${program}")
        message(FATAL_ERROR "Failed to build ${source}")
    endif()
endfunction()

function(check_result input expected)
    file(WRITE "${out}/input.txt" "${input}\n")
    execute_process(COMMAND "${program}" INPUT_FILE "${out}/input.txt"
        RESULT_VARIABLE status OUTPUT_VARIABLE value ERROR_VARIABLE error TIMEOUT 5)
    if(NOT status STREQUAL "0" OR NOT value STREQUAL "${expected}\n" OR NOT error STREQUAL "")
        message(FATAL_ERROR "Input ${input}: got ${value} ${error}, expected ${expected}")
    endif()
endfunction()

build_sample(examples/sum_even.mc -O2)
check_result(10 30)
check_result(0 0)
build_sample(examples/abs_diff.mc -O0)
check_result("3 10" 7)
check_result("10 3" 7)
check_result("5 5" 0)

# 同一个除法表达式覆盖除零和溢出
file(WRITE "${out}/divide.mc" "int a; int b; read(a); read(b); write(a / b);")
build_sample("${out}/divide.mc" -O2)
check_result("-7 2" -3)
foreach(pair "10 0" "-2147483648 -1")
    file(WRITE "${out}/input.txt" "${pair}\n")
    execute_process(COMMAND "${program}" INPUT_FILE "${out}/input.txt"
        RESULT_VARIABLE status ERROR_VARIABLE error TIMEOUT 5)
    if(NOT status MATCHES "^[1-9][0-9]*$" OR NOT error MATCHES "division by zero or integer overflow")
        message(FATAL_ERROR "Missing division error for ${pair}")
    endif()
endforeach()

file(WRITE "${out}/invalid.mc" "write(missing);")
execute_process(COMMAND "${driver}" "${out}/invalid.mc" -O2 -o "${out}"
    RESULT_VARIABLE status ERROR_VARIABLE error)
if(NOT status STREQUAL "1" OR NOT error MATCHES "1:7 .*semantic" OR EXISTS "${program}" OR EXISTS "${out}/output.ll")
    message(FATAL_ERROR "Semantic failure or stale output: ${error}")
endif()
