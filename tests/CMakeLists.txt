add_executable(test_motion test_motion.cpp ../src/motion.cpp)
target_include_directories(test_motion PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
add_test(NAME test_motion COMMAND test_motion)

add_executable(test_protocol test_protocol.cpp ../src/protocol.cpp)
target_include_directories(test_protocol PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
add_test(NAME test_protocol COMMAND test_protocol)

# Both tests use assert; keep those checks active in Release builds too.
foreach(test_target IN ITEMS test_motion test_protocol)
    if(MSVC)
        target_compile_options(${test_target} PRIVATE /UNDEBUG)
    else()
        target_compile_options(${test_target} PRIVATE -UNDEBUG)
    endif()
endforeach()

add_library(firmware_led_host STATIC ../firmware/led_matrix.c)
target_compile_definitions(firmware_led_host PUBLIC MCU_HOST_TEST)
target_include_directories(firmware_led_host PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../firmware)
add_executable(test_motion_control test_motion_control.cpp)
target_include_directories(test_motion_control PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/../generated)
target_link_libraries(test_motion_control PRIVATE motion_control firmware_decoder firmware_led_host)
add_test(NAME test_motion_control COMMAND test_motion_control)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME test_control_cli COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/test_control_cli.py $<TARGET_FILE:MotionControl>
    ${CMAKE_CURRENT_SOURCE_DIR}/../docs/natural-language-plan.example.json)

# Link the actual embedded queue implementation into a host-side boundary test.
# Use explicit checks (not assert) so Release builds cannot skip validation.
add_executable(test_firmware_queue test_firmware_queue.c ../firmware/queue.c)
target_include_directories(test_firmware_queue PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../firmware)
add_test(NAME test_firmware_queue COMMAND test_firmware_queue)

# Real protocol.c / led_matrix.c / queue.c on the host. Explicit checks stay active in Release.
add_executable(test_firmware_protocol
    test_firmware_protocol.c
    ../firmware/protocol.c
    ../firmware/led_matrix.c
    ../firmware/queue.c)
target_compile_definitions(test_firmware_protocol PRIVATE MCU_HOST_TEST)
target_include_directories(test_firmware_protocol PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../firmware)
add_test(NAME test_firmware_protocol COMMAND test_firmware_protocol)

# MCU-08A-L1: real firmware/main.c with test-only HAL, real protocol/queue/LED.
add_executable(test_firmware_estop
    test_firmware_estop.c
    ../firmware/protocol.c
    ../firmware/queue.c
    ../firmware/led_matrix.c)
target_compile_definitions(test_firmware_estop PRIVATE MCU_HOST_TEST)
target_include_directories(test_firmware_estop PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../firmware)
add_test(NAME mcu08a_estop_idle COMMAND test_firmware_estop idle)
add_test(NAME mcu08a_estop_sticky COMMAND test_firmware_estop sticky)
foreach(case IN ITEMS before_uart before_ack continuous_uart)
    add_test(NAME mcu08a_xfail_${case} COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/check_mcu08a_xfail.py
        $<TARGET_FILE:test_firmware_estop> ${case})
    set_tests_properties(mcu08a_xfail_${case} PROPERTIES LABELS "mcu08a-known-race")
endforeach()

# MCU-08A-L3A host-only output trace and deterministic fault/order exploration.
add_executable(test_firmware_estop_l3a
    test_firmware_estop_l3a.c
    mcu08a_uart_macro.c
    ../firmware/protocol.c
    ../firmware/queue.c
    ../firmware/led_matrix.c)
target_compile_definitions(test_firmware_estop_l3a PRIVATE MCU_HOST_TEST)
target_include_directories(test_firmware_estop_l3a PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../firmware ${CMAKE_CURRENT_SOURCE_DIR}/mcu08a_8052)
add_test(NAME mcu08a_l3a_scan_before_stop COMMAND test_firmware_estop_l3a scan_before_stop)
foreach(case IN ITEMS tx_block_first tx_block_second scan_after_stop stop_after_blank stop_after_col)
    add_test(NAME mcu08a_l3a_xfail_${case} COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/check_mcu08a_xfail.py
        $<TARGET_FILE:test_firmware_estop_l3a> ${case})
    set_tests_properties(mcu08a_l3a_xfail_${case} PROPERTIES LABELS "mcu08a-known-race")
endforeach()

# MCU-08A-L3C-0: additive, host-only generated probes and independent oracle.
# Old L1/L3A diagnoses and expected exit codes remain unchanged.
set(l3c0_generated "${CMAKE_CURRENT_BINARY_DIR}/mcu08a_l3c0_generated")
add_custom_command(
    OUTPUT "${l3c0_generated}/l3c0_main.inc" "${l3c0_generated}/l3c0_hal.h"
    COMMAND ${Python3_EXECUTABLE}
        "${CMAKE_CURRENT_SOURCE_DIR}/instrument_mcu08a_l3c0.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/../firmware" "${l3c0_generated}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/instrument_mcu08a_l3c0.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/../firmware/main.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/../firmware/hal_map.h"
    VERBATIM)
add_executable(test_firmware_estop_l3c0
    test_firmware_estop_l3c0.c mcu08a_l3c0_uart.c
    "${l3c0_generated}/l3c0_main.inc" "${l3c0_generated}/l3c0_hal.h"
    ../firmware/protocol.c ../firmware/queue.c ../firmware/led_matrix.c)
target_compile_definitions(test_firmware_estop_l3c0 PRIVATE MCU_HOST_TEST)
target_include_directories(test_firmware_estop_l3c0 PRIVATE
    "${l3c0_generated}" "${CMAKE_CURRENT_SOURCE_DIR}/../firmware"
    "${CMAKE_CURRENT_SOURCE_DIR}/mcu08a_8052")
foreach(case IN ITEMS tx_block_first tx_block_second scan_before_stop scan_after_stop
                      stop_after_blank stop_after_col normal_ack_then_stop stop_at_tx_commit)
    add_test(NAME mcu08a_l3c0_${case} COMMAND ${Python3_EXECUTABLE}
        "${CMAKE_CURRENT_SOURCE_DIR}/mcu08a_trace_oracle.py"
        $<TARGET_FILE:test_firmware_estop_l3c0> ${case})
    set_tests_properties(mcu08a_l3c0_${case} PROPERTIES LABELS "mcu08a-oracle")
endforeach()
set_tests_properties(mcu08a_l3c0_tx_block_first mcu08a_l3c0_tx_block_second
    mcu08a_l3c0_scan_after_stop mcu08a_l3c0_stop_after_blank
    mcu08a_l3c0_stop_after_col mcu08a_l3c0_stop_at_tx_commit
    PROPERTIES LABELS "mcu08a-oracle;mcu08a-known-race")
add_test(NAME mcu08a_l3c0_mutations COMMAND ${Python3_EXECUTABLE}
    "${CMAKE_CURRENT_SOURCE_DIR}/test_mcu08a_trace_oracle.py"
    $<TARGET_FILE:test_firmware_estop_l3c0>)
set_tests_properties(mcu08a_l3c0_mutations PROPERTIES LABELS "mcu08a-oracle")
