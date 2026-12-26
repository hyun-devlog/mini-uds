# STM32F407VET6 펌웨어 빌드
cmake_minimum_required(VERSION 3.22)
set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/cmake/gcc-arm-none-eabi.cmake)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
project(mini_uds_firmware LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ST가 제공한 코드 (수정하지 않음)
set(HAL st/hal/Src/stm32f4xx_hal)
add_library(st_hal OBJECT
    ${HAL}.c ${HAL}_adc.c ${HAL}_adc_ex.c ${HAL}_can.c ${HAL}_cortex.c ${HAL}_dma.c
    ${HAL}_gpio.c ${HAL}_pwr_ex.c ${HAL}_rcc.c
    st/system_stm32f4xx.c st/syscalls.c st/sysmem.c st/startup_stm32f407xx.s)
target_compile_definitions(st_hal PUBLIC USE_HAL_DRIVER STM32F407xx)
target_include_directories(st_hal SYSTEM PUBLIC st st/hal/Inc st/cmsis)

# 직접 작성한 코드
add_executable(mini_uds
    main.cpp board.cpp board_init.cpp ../ecu/diag_server.cpp ../common/uds.cpp)
target_compile_options(mini_uds PRIVATE -Wall -Wextra)
target_link_libraries(mini_uds st_hal)

add_custom_command(TARGET mini_uds POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:mini_uds> mini_uds.bin)
