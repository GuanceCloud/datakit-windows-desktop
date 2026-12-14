cmake_minimum_required(VERSION 3.20)

file(READ "${CMAKE_ARGV3}" config)
foreach(field IN ITEMS datawayUrl clientToken rumAppId)
    string(JSON value ERROR_VARIABLE error GET "${config}" "${field}")
    string(STRIP "${value}" value)
    if(error OR value STREQUAL "")
        message(FATAL_ERROR "Missing or invalid ${field} in the local DataWay configuration")
    endif()
    set(${field} "${value}")
endforeach()

set(ENV{GUANCE_RUM_DATAWAY_URL} "${datawayUrl}")
set(ENV{GUANCE_RUM_CLIENT_TOKEN} "${clientToken}")
set(ENV{GUANCE_RUM_APP_ID} "${rumAppId}")
unset(ENV{GUANCE_RUM_DATAKIT_URL})
set(args)
set(index 5)
while(index LESS CMAKE_ARGC)
    list(APPEND args "${CMAKE_ARGV${index}}")
    math(EXPR index "${index} + 1")
endwhile()
# START opens the interactive window even when CMake's child process is hidden.
# Use the build directory as the working directory to support paths with spaces.
get_filename_component(exe_dir "${CMAKE_ARGV4}" DIRECTORY)
get_filename_component(exe_name "${CMAKE_ARGV4}" NAME)
execute_process(COMMAND cmd.exe /D /C start "" /WAIT ".\\${exe_name}" ${args}
    WORKING_DIRECTORY "${exe_dir}" COMMAND_ERROR_IS_FATAL ANY)
