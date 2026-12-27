# Requires Qt 6 Widgets + Network and OpenSSL 3.5 or newer.
# cmake -S . -B build -DCMAKE_PREFIX_PATH=<Qt kit> -DOPENSSL_ROOT_DIR=<OpenSSL>
# cmake --build build --config Release
# ctest --test-dir build -C Release --output-on-failure
# Start Carbonatite with --local on both instances for offline testing.
cmake_minimum_required(VERSION 3.21)
project(CarbonatiteVibecoded LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network)
find_package(OpenSSL 3.5 REQUIRED COMPONENTS Crypto)
set(CMAKE_AUTOMOC ON)
add_library(protocol crypto.cpp session.cpp)
target_link_libraries(protocol PUBLIC Qt6::Network OpenSSL::Crypto)
qt_add_executable(Carbonatite main.cpp)
target_link_libraries(Carbonatite PRIVATE protocol Qt6::Widgets)
include(CTest)
if(BUILD_TESTING)
  add_executable(audit_checks AuditTests/audit.cpp)
  target_include_directories(audit_checks PRIVATE .)
  target_link_libraries(audit_checks PRIVATE protocol)
  add_test(NAME audit_checks COMMAND audit_checks)
  set_tests_properties(audit_checks PROPERTIES TIMEOUT 20)
  add_executable(loopback tests.cpp)
  target_link_libraries(loopback PRIVATE protocol)
  add_test(NAME session COMMAND loopback)
  set_tests_properties(session PROPERTIES TIMEOUT 20)
endif()
