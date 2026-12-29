cmake_minimum_required(VERSION 3.21)
if(NOT output)
  message(FATAL_ERROR "Specify -Doutput for the fixture directory")
endif()
file(MAKE_DIRECTORY "${output}")
set(base https://raw.githubusercontent.com/usnistgov/ACVP-Server/3adf0837732eab0f801b387692b2db2166687208/gen-val/json-files)
foreach(name ML-KEM-keyGen-FIPS203 ML-DSA-keyGen-FIPS204 ML-KEM-encapDecap-FIPS203
             ML-DSA-sigGen-FIPS204 ML-DSA-sigVer-FIPS204)
  execute_process(COMMAND curl --retry 3 -fsSL "${base}/${name}/internalProjection.json"
                  -o "${output}/${name}.json" COMMAND_ERROR_IS_FATAL ANY)
endforeach()
