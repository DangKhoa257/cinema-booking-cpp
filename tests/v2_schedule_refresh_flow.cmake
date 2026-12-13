# Mỗi lượt chạy là một tiến trình Qt riêng với cùng thư mục bản lưu.
string(RANDOM LENGTH 10 ALPHABET 0123456789abcdef runId)
set(directory "${DATA_DIR}/${runId}")
foreach(mode seed refresh reopen)
    execute_process(COMMAND "${APP}" "${mode}" "${directory}"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${mode} failed: ${result}\n${output}\n${error}")
    endif()
    message(STATUS "${mode}: ${output}")
endforeach()
