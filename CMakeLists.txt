# PC와 Raspberry Pi용 빌드. 아직 만들지 않은 파일은 건너뛴다.
cmake_minimum_required(VERSION 3.16)
project(mini_uds LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

set(DIAG_FILES common/uds.cpp)
if(EXISTS ${CMAKE_SOURCE_DIR}/ecu/diag_server.cpp)          # Day 2부터
    list(APPEND DIAG_FILES ecu/diag_server.cpp)
endif()
add_library(diag ${DIAG_FILES})

add_executable(run_tests tests/test.cpp)
target_link_libraries(run_tests diag)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")                      # SocketCAN은 Linux에만 있다
    if(EXISTS ${CMAKE_SOURCE_DIR}/ecu/sim_main.cpp)         # Day 4부터
        add_executable(ecu_sim ecu/sim_main.cpp tester/can_socket.cpp)
        target_link_libraries(ecu_sim diag)
    endif()
    if(EXISTS ${CMAKE_SOURCE_DIR}/tester/main.cpp)          # Day 5부터
        add_executable(uds_tester tester/main.cpp tester/can_socket.cpp)
        target_link_libraries(uds_tester diag)
    endif()
endif()

target_sources(diag PRIVATE common/isotp.cpp)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND EXISTS ${CMAKE_SOURCE_DIR}/tester/vin_main.cpp)
    add_executable(read_vin tester/vin_main.cpp tester/can_socket.cpp)
    target_link_libraries(read_vin diag)
endif()

target_sources(diag PRIVATE ecu/dtc_status.cpp)
add_executable(status_demo ecu/status_demo.cpp)
target_link_libraries(status_demo diag)