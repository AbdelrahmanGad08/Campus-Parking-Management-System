cmake_minimum_required(VERSION 3.16)
project(CampusParking CXX)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)   # password hashing is slow by design: an unoptimised build makes the tests take minutes
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB MODEL_SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_library(campus STATIC ${MODEL_SOURCES})
find_package(SQLite3 REQUIRED)
find_package(Threads REQUIRED)
target_include_directories(campus PUBLIC include)
target_link_libraries(campus PUBLIC SQLite::SQLite3 Threads::Threads)
target_compile_options(campus PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)

add_executable(campus_parking main.cpp)
target_link_libraries(campus_parking PRIVATE campus)

add_executable(campus_server server.cpp)   # web backend: HTTP + JSON API and the web page
target_link_libraries(campus_server PRIVATE campus)

add_executable(campus_cli cli.cpp)          # console for manual testing (requirement 4)
target_link_libraries(campus_cli PRIVATE campus)

enable_testing()
foreach(test_name point1_regression security_tests security_qr_audit_tests point2_account_tests point2_space_tests point3_storage_tests point5_acceptance_tests point7_web_tests)
  add_executable(${test_name} tests/automated/${test_name}.cpp)
  target_link_libraries(${test_name} PRIVATE campus)
  target_compile_options(${test_name} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
  add_test(NAME ${test_name} COMMAND ${test_name} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endforeach()
