cmake_minimum_required(VERSION 3.25)
function(run)
  execute_process(COMMAND ${ARGV} COMMAND_ERROR_IS_FATAL ANY)
endfunction()

# Keep each run isolated and clean up even if its child script fails.
if(NOT DEFINED work)
  string(RANDOM LENGTH 20 token)
  set(work "${CMAKE_CURRENT_BINARY_DIR}/audit-${token}")
  if(EXISTS "${work}")
    message(FATAL_ERROR "Audit directory already exists")
  endif()
  file(MAKE_DIRECTORY "${work}")
  execute_process(COMMAND "${CMAKE_COMMAND}" "-Dwork=${work}" "-Dbuild=${build}"
                  "-Dvectors=${vectors}" "-Doptions=${options}" -P "${CMAKE_SCRIPT_MODE_FILE}"
                  RESULT_VARIABLE result)
  file(REMOVE_RECURSE "${work}")
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "Audit failed: ${result}")
  endif()
  set(finished TRUE)
endif()
