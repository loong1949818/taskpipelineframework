#include "../include/sync_executor.hpp"
#include "example_business.hpp"
#include <iostream>

using namespace framework;
using namespace example;

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "  Example: Sync Task Execution" << std::endl;
    std::cout << "========================================" << std::endl;

    // 1. 创建业务组件
    auto components = CreateExampleComponents(0);

    // 2. 创建同步执行器
    auto sync_executor = sync::CreateSyncTaskExecutor(components);
    if (!sync_executor) {
        std::cerr << "Failed to create sync executor" << std::endl;
        return -1;
    }

    // 3. 注册阶段执行器
    auto task_executor = sync_executor->GetTaskExecutor();
    task_executor->RegisterStageExecutor(
        StageType::STAGE_1, std::make_shared<PreprocessStageExecutor>());
    task_executor->RegisterStageExecutor(
        StageType::STAGE_2, std::make_shared<ProcessStageExecutor>());
    task_executor->RegisterStageExecutor(
        StageType::STAGE_3, std::make_shared<PostprocessStageExecutor>());

    // 4. 创建任务输入
    auto input = std::make_shared<ExampleTaskInput>();
    input->task_id = "sync_task_001";
    input->content = "Hello World";
    input->complexity = 1;

    std::cout << "\n>>> Submitting task: " << input->task_id << std::endl;
    std::cout << ">>> Input content: " << input->content << std::endl;

    // 5. 执行任务
    auto start_time = std::chrono::steady_clock::now();
    auto result = sync_executor->ExecuteTask(input);
    auto end_time = std::chrono::steady_clock::now();

    // 6. 检查结果
    if (result) {
        std::cout << "\n========================================" << std::endl;
        std::cout << "  Task Execution Result" << std::endl;
        std::cout << "========================================" << std::endl;
        std::cout << "Task ID: " << result->task_id << std::endl;
        std::cout << "Status: "
                  << (result->status == TaskStatus::SUCCESS ? "SUCCESS"
                                                            : "FAILED")
                  << std::endl;

        auto example_result =
            std::dynamic_pointer_cast<ExampleTaskResult>(result);
        if (example_result) {
            std::cout << "Processed Content: "
                      << example_result->processed_content << std::endl;
            std::cout << "Processing Steps: "
                      << example_result->processing_steps << std::endl;
        }

        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            end_time - start_time);
        std::cout << "Total Time: " << duration.count() << "ms" << std::endl;
        std::cout << "========================================" << std::endl;
    } else {
        std::cerr << "\nTask execution failed!" << std::endl;
        return -1;
    }

    // 7. 清理
    sync_executor->Shutdown();

    std::cout << "\nSync execution example completed successfully!"
              << std::endl;
    return 0;
}
