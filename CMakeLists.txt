cmake_minimum_required(VERSION 3.10)

project(hsm_demo C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(hsm_demo
    main.c
    HSM.c
    HSM_cfg.c
)

target_compile_options(hsm_demo PRIVATE -Wall)
