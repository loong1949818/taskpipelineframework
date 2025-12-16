#include "task_framework.hpp"
#include <sstream>
#include <iomanip>
#include <ctime>
#include <iostream>
#include <algorithm>

namespace framework {

//============================================================================
// TaskExecutor 实现
//============================================================================

bool TaskExecutor::ExecuteStage(TaskContextPtr context, StageType stage) {
    if (!ValidateTaskContext(context)) {
        std::cerr << "Invalid task context for stage execution" << std::endl;
        return false;
    }

    return ExecuteSingleStage(context, stage);
}

std::vector<bool> TaskExecutor::ExecuteBatchStage(const std::vector<TaskContextPtr>& contexts, StageType stage) {
    if (contexts.empty()) return {};

    // 验证所有上下文
    for (const auto& context : contexts) {
        if (!ValidateTaskContext(context)) {
            std::cerr << "Invalid task context in batch for stage execution" << std::endl;
            return std::vector<bool>(contexts.size(), false);
        }
    }

    auto executor = executors_.GetExecutor(stage);
    if (!executor) {
        std::cerr << "No executor registered for stage " << static_cast<int>(stage)
                  << std::endl;
        return std::vector<bool>(contexts.size(), false);
    }

    // 批量执行
    return executor->ExecuteBatch(contexts);
}

TaskResultPtr TaskExecutor::ExecuteTask(TaskContextPtr context) {
    // 获取所有已注册的阶段并按顺序执行
    auto stages = executors_.GetRegisteredStages();

    // 按阶段类型排序（确保按序执行）
    std::sort(stages.begin(), stages.end(), [](StageType a, StageType b) {
        return static_cast<uint32_t>(a) < static_cast<uint32_t>(b);
    });

    return ExecuteTask(context, stages);
}

TaskResultPtr TaskExecutor::ExecuteTask(TaskContextPtr context,
                                        const std::vector<StageType>& stages) {
    if (!ValidateTaskContext(context)) {
        std::cerr << "Invalid task context for task execution" << std::endl;
        return nullptr;
    }

    std::cout << "Starting complete task execution for: " << context->task_id
              << std::endl;
    auto start_time = std::chrono::steady_clock::now();

    try {
        // 创建最终结果
        auto result = std::make_shared<TaskResult>();
        result->task_id = context->task_id;
        result->SetStartTime();

        // 按顺序执行各个阶段
        for (StageType stage : stages) {
            bool success = ExecuteSingleStage(context, stage);
            if (!success) {
                std::cerr << "Stage " << static_cast<int>(stage)
                          << " execution failed" << std::endl;
                result->status = TaskStatus::FAILED;
                result->error_message = "Stage execution failed";
                result->SetEndTime();
                return result;
            }
        }

        // 所有阶段执行成功
        result->status = TaskStatus::SUCCESS;
        result->SetEndTime();
        context->status.store(TaskStatus::SUCCESS);

        // 报告完成
        context->ReportCompletion();

        auto end_time = std::chrono::steady_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            end_time - start_time);

        std::cout << "Task " << context->task_id
                  << " completed successfully in " << duration.count() << "ms"
                  << std::endl;

        // 保存到上下文
        context->final_result = result;
        return result;

    } catch (const std::exception& e) {
        std::cerr << "Exception during task execution: " << e.what()
                  << std::endl;
        return CreateFailedResult(context->task_id, e.what());
    }
}

bool TaskExecutor::ValidateTaskContext(TaskContextPtr context) {
    return context && context->IsValid() && components_ &&
           components_->IsValid() && executors_.IsValid();
}

TaskResultPtr TaskExecutor::CreateFailedResult(const std::string& task_id,
                                               const std::string& error) {
    auto result = std::make_shared<TaskResult>();
    result->task_id = task_id;
    result->status = TaskStatus::FAILED;
    result->error_message = error;
    return result;
}

bool TaskExecutor::ExecuteSingleStage(TaskContextPtr context, StageType stage) {
    auto executor = executors_.GetExecutor(stage);
    if (!executor) {
        std::cerr << "No executor found for stage: " << static_cast<int>(stage)
                  << std::endl;
        return false;
    }

    // 检查是否可以执行该阶段
    if (!context->CanExecuteStage(stage)) {
        std::cerr << "Cannot execute stage " << static_cast<int>(stage)
                  << " in current state" << std::endl;
        return false;
    }

    std::cout << "Executing stage " << static_cast<int>(stage) << " for task "
              << context->task_id << std::endl;

    // 检查超时
    if (context->IsTimeout()) {
        std::cerr << "Task " << context->task_id << " timeout" << std::endl;
        context->status.store(TaskStatus::TIMEOUT);
        return false;
    }

    // 设置当前执行阶段
    context->SetCurrentStage(stage);

    // 创建阶段结果
    auto result = std::make_shared<StageResult>();
    result->stage_type = stage;
    result->status = StageStatus::RUNNING;
    result->start_time = std::chrono::steady_clock::now();
    context->SetStageResult(stage, result);

    // 执行阶段
    executor->OnStageStart(context);
    bool success = executor->Execute(context);

    // 更新阶段结果
    result->end_time = std::chrono::steady_clock::now();
    result->status = success ? StageStatus::COMPLETED : StageStatus::FAILED;

    executor->OnStageComplete(context, result);

    // 如果阶段执行失败，清除当前阶段
    if (!success) {
        context->SetCurrentStage(StageType::NONE);
    }

    return success;
}

//============================================================================
// 便利函数实现
//============================================================================

std::string GenerateTaskId() {
    static std::atomic<uint64_t> counter{0};

    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    auto count = counter++;

    std::ostringstream oss;
    oss << "task_" << std::put_time(std::localtime(&time_t), "%Y%m%d_%H%M%S")
        << "_" << count;
    return oss.str();
}

TaskContextPtr CreateTaskContext(const std::string& task_id,
                                 TaskInputPtr input,
                                 SharedComponentsPtr components,
                                 int device_id) {
    if (task_id.empty() || !input || !components) {
        return nullptr;
    }

    auto context =
        std::make_shared<TaskContext>(task_id, device_id, components);
    context->input = input;

    return context;
}

TaskExecutorPtr CreateTaskExecutor(SharedComponentsPtr components) {
    if (!components || !components->IsValid()) {
        return nullptr;
    }

    try {
        return std::make_shared<TaskExecutor>(components);
    } catch (const std::exception& e) {
        std::cerr << "Exception creating task executor: " << e.what()
                  << std::endl;
        return nullptr;
    }
}

}  // namespace framework
