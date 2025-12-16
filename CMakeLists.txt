cmake_minimum_required(VERSION 3.10)
project(TaskFramework)

# C++17标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 编译选项
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -pthread")

# 链接 dl 库 (用于动态加载 NVML)
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -ldl")

# 包含目录
include_directories(${PROJECT_SOURCE_DIR}/include)
include_directories(/usr/local/cuda/targets/x86_64-linux/include)

# 框架库源文件
set(FRAMEWORK_SOURCES
    src/task_framework.cpp
    src/sync_executor.cpp
    src/async_pipeline.cpp
    src/system_monitor.cpp
)

# 创建框架静态库
add_library(task_framework STATIC ${FRAMEWORK_SOURCES})
target_link_libraries(task_framework PUBLIC nvidia-ml)

# 示例程序
add_executable(sync_example 
    example/sync_example.cpp
)
target_link_libraries(sync_example task_framework pthread)

add_executable(async_example 
    example/async_example.cpp
)
target_link_libraries(async_example task_framework pthread)

add_executable(batch_example 
    example/batch_example.cpp
)
target_link_libraries(batch_example task_framework pthread)

add_executable(autoscale_example 
    example/autoscale_example.cpp
)
target_link_libraries(autoscale_example task_framework pthread)

add_executable(monitor_example 
    example/monitor_example.cpp
)
target_link_libraries(monitor_example task_framework pthread)

# 安装规则
install(TARGETS task_framework
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)

install(DIRECTORY include/
    DESTINATION include/task_framework
    FILES_MATCHING PATTERN "*.hpp"
)

# 打印信息
message(STATUS "Task Framework configured")
message(STATUS "  Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  C++ standard: ${CMAKE_CXX_STANDARD}")
