#include "../include/async_pipeline.hpp"
#include "example_business.hpp"
#include <iostream>
#include <vector>

using namespace framework;
using namespace example;

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "  Example: Async Pipeline Execution" << std::endl;
    std::cout << "========================================" << std::endl;

    // 1. 创建业务组件
    auto components = CreateExampleComponents(0);

    // 2. 创建任务执行器并注册阶段
    auto task_executor = CreateExampleTaskExecutor(components);
    if (!task_executor) {
        std::cerr << "Failed to create task executor" << std::endl;
        return -1;
    }

    // 3. 配置流水线
    async::PipelineConfig config;
    config.default_workers = 2;
    config.input_queue_size = 50;
    config.default_stage_queue_size = 10;
    config.enable_statistics = true;
    config.enable_cleanup = true;

    // 设置各阶段的工作线程数
    config.SetStageWorkers(StageType::STAGE_1, 2);  // 预处理
    config.SetStageWorkers(StageType::STAGE_2, 1);  // 处理（可能受资源限制）
    config.SetStageWorkers(StageType::STAGE_3, 2);  // 后处理

    // 4. 定义流水线阶段顺序
    std::vector<StageType> pipeline_stages = {
        StageType::STAGE_1,  // 预处理
        StageType::STAGE_2,  // 处理
        StageType::STAGE_3   // 后处理
    };

    // 5. 创建异步流水线执行器
    auto async_executor = async::CreateAsyncPipelineExecutor(
        components, task_executor, pipeline_stages, config);

    if (!async_executor) {
        std::cerr << "Failed to create async pipeline executor" << std::endl;
        return -1;
    }

    std::cout << "\nAsync pipeline started with 3 stages" << std::endl;
    std::cout << "Pipeline configuration:" << std::endl;
    std::cout << "  Stage 1 (Preprocess) workers: "
              << config.GetStageWorkers(StageType::STAGE_1) << std::endl;
    std::cout << "  Stage 2 (Process) workers: "
              << config.GetStageWorkers(StageType::STAGE_2) << std::endl;
    std::cout << "  Stage 3 (Postprocess) workers: "
              << config.GetStageWorkers(StageType::STAGE_3) << std::endl;

    // 6. 提交多个任务
    std::vector<std::future<TaskResultPtr>> futures;
    const int num_tasks = 5;

    std::cout << "\n>>> Submitting " << num_tasks << " tasks..." << std::endl;

    for (int i = 0; i < num_tasks; ++i) {
        auto input = std::make_shared<ExampleTaskInput>();
        input->task_id = "async_task_" +
                         std::string(3 - std::to_string(i + 1).length(), '0') +
                         std::to_string(i + 1);
        input->content = "Task Data " + std::to_string(i + 1);
        input->complexity = 1 + (i % 3);

        std::cout << "  Submitting: " << input->task_id
                  << " (content: " << input->content << ")" << std::endl;

        // 设置优先级（演示）
        async::TaskPriority priority =
            (i == 0) ? async::TaskPriority::HIGH : async::TaskPriority::NORMAL;

        auto future = async_executor->SubmitTask(input, priority);
        futures.push_back(std::move(future));
    }

    std::cout << "\nAll tasks submitted. Active tasks: "
              << async_executor->GetActiveTaskCount() << std::endl;

    // 7. 等待所有任务完成
    std::cout << "\n>>> Waiting for tasks to complete..." << std::endl;

    for (size_t i = 0; i < futures.size(); ++i) {
        auto& future = futures[i];

        // 等待任务完成
        auto result = future.get();

        if (result) {
            std::cout << "\n--- Task " << (i + 1) << " Result ---" << std::endl;
            std::cout << "  Task ID: " << result->task_id << std::endl;
            std::cout << "  Status: "
                      << (result->status == TaskStatus::SUCCESS ? "SUCCESS"
                                                                : "FAILED")
                      << std::endl;

            auto example_result =
                std::dynamic_pointer_cast<ExampleTaskResult>(result);
            if (example_result) {
                std::cout << "  Processed Content: "
                          << example_result->processed_content << std::endl;
                std::cout << "  Processing Steps: "
                          << example_result->processing_steps << std::endl;
            }
        } else {
            std::cerr << "  Task " << (i + 1) << " failed!" << std::endl;
        }
    }

    // 8. 显示统计信息
    std::cout << "\n========================================" << std::endl;
    std::cout << "  Pipeline Statistics" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << async_executor->GetStatisticsString() << std::endl;

    // 9. 测试同步提交
    std::cout << "\n>>> Testing synchronous task submission..." << std::endl;
    auto sync_input = std::make_shared<ExampleTaskInput>();
    sync_input->task_id = "sync_task_in_async";
    sync_input->content = "Synchronous Task";
    sync_input->complexity = 1;

    auto sync_result =
        async_executor->SubmitTaskSync(sync_input, std::chrono::seconds(10));
    if (sync_result && sync_result->status == TaskStatus::SUCCESS) {
        std::cout << "Synchronous task completed successfully!" << std::endl;
        auto example_result =
            std::dynamic_pointer_cast<ExampleTaskResult>(sync_result);
        if (example_result) {
            std::cout << "  Processed Content: "
                      << example_result->processed_content << std::endl;
        }
    } else {
        std::cerr << "Synchronous task failed!" << std::endl;
    }

    // 10. 等待一下，确保所有任务都完成
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    // 11. 清理
    std::cout << "\n>>> Cleaning up..." << std::endl;
    size_t cleaned = async_executor->CleanupCompletedTasks();
    std::cout << "Cleaned up " << cleaned << " completed tasks" << std::endl;

    // 12. 停止流水线
    async_executor->Stop();

    std::cout << "\n========================================" << std::endl;
    std::cout << "Async pipeline execution example completed successfully!"
              << std::endl;
    std::cout << "========================================" << std::endl;

    return 0;
}
