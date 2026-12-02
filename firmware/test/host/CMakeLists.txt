# Testes de unidade do firmware que rodam no computador (sem placa).
# Usa o Unity e o cJSON que vêm no ESP-IDF; precisa de IDF_PATH definido.
# Rodar: firmware/test/host/run.sh (dentro do container espressif/idf).
cmake_minimum_required(VERSION 3.16)
project(firmware_host_tests C)

if(NOT DEFINED ENV{IDF_PATH})
    message(FATAL_ERROR "IDF_PATH não definido: rode dentro do container espressif/idf")
endif()
set(IDF_PATH $ENV{IDF_PATH})
set(COMPONENTS_DIR ${CMAKE_CURRENT_LIST_DIR}/../../components)

set(CMAKE_C_STANDARD 11)

add_library(unity STATIC ${IDF_PATH}/components/unity/unity/src/unity.c)
target_include_directories(unity PUBLIC ${IDF_PATH}/components/unity/unity/src)

add_library(cjson STATIC ${IDF_PATH}/components/json/cJSON/cJSON.c)
target_include_directories(cjson PUBLIC ${IDF_PATH}/components/json/cJSON)

add_library(schedule STATIC ${COMPONENTS_DIR}/schedule/schedule.c)
target_include_directories(schedule PUBLIC ${COMPONENTS_DIR}/schedule/include)
target_link_libraries(schedule PUBLIC cjson)
target_compile_options(schedule PRIVATE -Wall -Wextra -Werror)

add_executable(test_schedule test_schedule.c)
target_link_libraries(test_schedule PRIVATE schedule unity)
target_compile_options(test_schedule PRIVATE -Wall -Wextra -Werror)

enable_testing()
add_test(NAME schedule COMMAND test_schedule)

add_library(command STATIC ${COMPONENTS_DIR}/command/command.c)
target_include_directories(command PUBLIC ${COMPONENTS_DIR}/command/include)
target_link_libraries(command PUBLIC cjson)
target_compile_options(command PRIVATE -Wall -Wextra -Werror)

add_executable(test_command test_command.c)
target_link_libraries(test_command PRIVATE command unity)
target_compile_options(test_command PRIVATE -Wall -Wextra -Werror)
add_test(NAME command COMMAND test_command)

add_library(feed_report STATIC ${COMPONENTS_DIR}/feed_report/feed_report.c)
target_include_directories(feed_report PUBLIC ${COMPONENTS_DIR}/feed_report/include)
target_compile_options(feed_report PRIVATE -Wall -Wextra -Werror)

add_executable(test_feed_report test_feed_report.c)
target_link_libraries(test_feed_report PRIVATE feed_report unity)
target_compile_options(test_feed_report PRIVATE -Wall -Wextra -Werror)
add_test(NAME feed_report COMMAND test_feed_report)

add_library(telemetry STATIC ${COMPONENTS_DIR}/telemetry/telemetry.c)
target_include_directories(telemetry PUBLIC ${COMPONENTS_DIR}/telemetry/include)
target_compile_options(telemetry PRIVATE -Wall -Wextra -Werror)

add_executable(test_telemetry test_telemetry.c)
target_link_libraries(test_telemetry PRIVATE telemetry unity)
target_compile_options(test_telemetry PRIVATE -Wall -Wextra -Werror)
add_test(NAME telemetry COMMAND test_telemetry)

add_library(sensors STATIC ${COMPONENTS_DIR}/sensors/sensors.c)
target_include_directories(sensors PUBLIC ${COMPONENTS_DIR}/sensors/include)
target_compile_options(sensors PRIVATE -Wall -Wextra -Werror)

add_executable(test_sensors test_sensors.c)
target_link_libraries(test_sensors PRIVATE sensors unity)
target_compile_options(test_sensors PRIVATE -Wall -Wextra -Werror)
add_test(NAME sensors COMMAND test_sensors)

add_library(dispense STATIC ${COMPONENTS_DIR}/dispense/dispense.c)
target_include_directories(dispense PUBLIC ${COMPONENTS_DIR}/dispense/include)
target_compile_options(dispense PRIVATE -Wall -Wextra -Werror)

add_executable(test_dispense test_dispense.c)
target_link_libraries(test_dispense PRIVATE dispense unity)
target_compile_options(test_dispense PRIVATE -Wall -Wextra -Werror)
add_test(NAME dispense COMMAND test_dispense)
