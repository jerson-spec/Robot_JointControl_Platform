cmake_minimum_required(VERSION 3.16)
project(Robot_JointControl_Platform LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    add_compile_options(/utf-8 /W4)
else()
    add_compile_options(-Wall -Wextra -Wshadow)
endif()

add_library(motor_protocol STATIC src/motor_protocol.c src/motor_log.c)
target_include_directories(motor_protocol PUBLIC include)

if(CMAKE_CROSSCOMPILING)
    # 板端只链接真实 SocketCAN，避免将测试替身打进部署程序。
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
        message(FATAL_ERROR "Use cmake/rk3588-toolchain.cmake for the RK3588 build")
    endif()
    add_library(can_transport STATIC src/can.c src/can_print.c)
    target_include_directories(can_transport PUBLIC include)
    foreach(tool IN ITEMS test_can_send test_can_recv)
        add_executable(${tool} tests/board/${tool}.c)
        target_link_libraries(${tool} PRIVATE can_transport)
    endforeach()
else()
    enable_testing()
    foreach(kind IN ITEMS position speed)
        set(parser_test test_motor_${kind}_parse)
        add_executable(${parser_test} tests/offline/${parser_test}.c)
        target_link_libraries(${parser_test} PRIVATE motor_protocol)
        add_test(NAME ${kind}_parse COMMAND ${parser_test})
    endforeach()

    # 本机模拟查询仍依赖 Linux CAN 和 poll 的类型定义。
    include(CheckIncludeFiles)
    check_include_files("linux/can.h;poll.h" HAVE_QUERY_HEADERS)
    if(NOT HAVE_QUERY_HEADERS)
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            message(FATAL_ERROR "Install Linux development headers for linux/can.h and poll.h")
        endif()
        message(STATUS "Linux headers unavailable: building only the parser tests")
        return()
    endif()
    find_package(Python3 3.7 REQUIRED COMPONENTS Interpreter)
    add_library(can_transport STATIC tests/offline/query_fixture.c src/can_print.c)
    target_include_directories(can_transport PUBLIC include)
    target_compile_definitions(can_transport PUBLIC
        poll=query_test_poll clock_gettime=query_test_clock
        clock_nanosleep=query_test_sleep)
endif()

# 查询和控制共用单帧收发逻辑。模拟器只在本机构建中链接。
add_library(motor_exchange STATIC src/motor_exchange.c)
target_link_libraries(motor_exchange PUBLIC motor_protocol can_transport)
add_library(motor_query STATIC src/motor_query.c)
target_link_libraries(motor_query PUBLIC motor_exchange)
add_library(motor_control STATIC src/motor_control.c)
target_link_libraries(motor_control PUBLIC motor_exchange)

# 板端查询和采集入口在本机回归时也编译，复用同一份源码。
add_library(motor_query_cli STATIC tests/board/motor_query_cli.c)
target_link_libraries(motor_query_cli PUBLIC motor_query)

foreach(tool IN ITEMS test_motor_status test_motor_position test_motor_speed test_motor_feedback)
    add_executable(${tool} tests/board/${tool}.c)
    target_link_libraries(${tool} PRIVATE motor_query_cli)
endforeach()

if(NOT CMAKE_CROSSCOMPILING)
    set(check_dir "${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts")
    add_executable(test_motor_control tests/offline/test_motor_control.c)
    target_link_libraries(test_motor_control PRIVATE motor_control)
    add_test(NAME control_regression
        COMMAND Python3::Interpreter "${check_dir}/check_control.py"
                $<TARGET_FILE:test_motor_control>)
    add_executable(test_late_reply tests/offline/test_late_reply.c)
    target_link_libraries(test_late_reply PRIVATE motor_query)
    add_test(NAME late_reply
        COMMAND Python3::Interpreter "${check_dir}/check_late_reply.py"
                $<TARGET_FILE:test_late_reply>)
    add_executable(test_query_results tests/offline/test_query_results.c)
    target_link_libraries(test_query_results PRIVATE motor_query_cli)
    add_test(NAME query_results
        COMMAND Python3::Interpreter "${check_dir}/check_query_results.py"
                $<TARGET_FILE:test_query_results>)
    add_test(NAME query_regression
        COMMAND Python3::Interpreter "${check_dir}/check_queries.py"
                $<TARGET_FILE:test_motor_status>
                $<TARGET_FILE:test_motor_position>
                $<TARGET_FILE:test_motor_speed>)
    add_test(NAME feedback_regression
        COMMAND Python3::Interpreter "${check_dir}/check_feedback.py"
                $<TARGET_FILE:test_motor_feedback>)
endif()
