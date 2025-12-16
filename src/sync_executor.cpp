#include "sync_executor.hpp"
#include <iostream>

namespace framework {
namespace sync {

//============================================================================
// SyncTaskExecutor 实现
//============================================================================

bool SyncTaskExecutor::Init(SharedComponentsPtr components) {
    std::cout << "Initializing SyncTaskExecutor with device_id: "
              << components->device_id << std::endl;

    try {
        components_ = components;
        if (!components_) {
            std::cerr << "Failed to initialize: components is null"
                      << std::endl;
            return false;
        }

        // 创建任务执行器
        task_executor_ = CreateTaskExecutor(components_);
        if (!task_executor_) {
            std::cerr << "Failed to create task executor" << std::endl;
            return false;
        }

        std::cout << "SyncTaskExecutor initialized successfully" << std::endl;
        return true;

    } catch (const std::exception& e) {
        std::cerr << "Exception during SyncTaskExecutor initialization: "
                  << e.what() << std::endl;
        Shutdown();
        return false;
    }
}

TaskResultPtr SyncTaskExecutor::ExecuteTask(TaskInputPtr input) {
    if (!IsInitialized()) {
        std::cerr << "SyncTaskExecutor not initialized" << std::endl;
        return nullptr;
    }

    if (!input) {
        std::cerr << "Input is null" << std::endl;
        return nullptr;
    }

    // 生成任务ID（如果没有提供）
    std::string task_id = input->task_id;
    if (task_id.empty()) {
        task_id = GenerateTaskId();
        input->task_id = task_id;
    }

    std::cout << "Starting task execution for: " << task_id << std::endl;

    try {
        // 创建任务上下文
        auto context =
            CreateTaskContext(task_id, input, components_, GetDeviceID());
        if (!context) {
            std::cerr << "Failed to create task context" << std::endl;
            return nullptr;
        }

        // 设置默认回调函数
        SetupDefaultCallbacks(context);

        // 执行完整任务
        auto result = task_executor_->ExecuteTask(context);

        if (!result) {
            std::cerr << "Task execution failed, no result returned"
                      << std::endl;

            // 创建失败结果
            auto failed_result = std::make_shared<TaskResult>();
            failed_result->task_id = task_id;
            failed_result->status = TaskStatus::FAILED;
            return failed_result;
        }

        std::cout << "Task execution completed for: " << task_id << std::endl;
        return result;

    } catch (const std::exception& e) {
        std::cerr << "Exception during task execution for " << task_id << ": "
                  << e.what() << std::endl;

        auto error_result = std::make_shared<TaskResult>();
        error_result->task_id = task_id;
        error_result->status = TaskStatus::FAILED;
        error_result->error_message = e.what();
        return error_result;
    }
}

TaskResultPtr SyncTaskExecutor::ExecuteTask(
    TaskInputPtr input, const std::vector<StageType>& stages) {
    if (!IsInitialized()) {
        std::cerr << "SyncTaskExecutor not initialized" << std::endl;
        return nullptr;
    }

    if (!input) {
        std::cerr << "Input is null" << std::endl;
        return nullptr;
    }

    // 生成任务ID（如果没有提供）
    std::string task_id = input->task_id;
    if (task_id.empty()) {
        task_id = GenerateTaskId();
        input->task_id = task_id;
    }

    std::cout << "Starting task execution with custom stages for: " << task_id
              << std::endl;

    try {
        // 创建任务上下文
        auto context =
            CreateTaskContext(task_id, input, components_, GetDeviceID());
        if (!context) {
            std::cerr << "Failed to create task context" << std::endl;
            return nullptr;
        }

        // 设置默认回调函数
        SetupDefaultCallbacks(context);

        // 执行任务（自定义阶段顺序）
        auto result = task_executor_->ExecuteTask(context, stages);

        if (!result) {
            std::cerr << "Task execution failed, no result returned"
                      << std::endl;

            auto failed_result = std::make_shared<TaskResult>();
            failed_result->task_id = task_id;
            failed_result->status = TaskStatus::FAILED;
            return failed_result;
        }

        std::cout << "Task execution completed for: " << task_id << std::endl;
        return result;

    } catch (const std::exception& e) {
        std::cerr << "Exception during task execution for " << task_id << ": "
                  << e.what() << std::endl;

        auto error_result = std::make_shared<TaskResult>();
        error_result->task_id = task_id;
        error_result->status = TaskStatus::FAILED;
        error_result->error_message = e.what();
        return error_result;
    }
}

void SyncTaskExecutor::Shutdown() {
    std::cout << "Shutting down SyncTaskExecutor" << std::endl;

    // 重置任务执行器
    task_executor_.reset();

    // 重置组件
    components_.reset();

    std::cout << "SyncTaskExecutor shutdown completed" << std::endl;
}

void SyncTaskExecutor::SetupDefaultCallbacks(TaskContextPtr context) {
    // 设置进度回调
    context->progress_callback = [](const std::string& task_id,
                                    const std::string& stage_name,
                                    float progress) {
        std::cout << "[Progress] Task " << task_id << " - Stage: " << stage_name
                  << " - Progress: " << (progress * 100.0f) << "%" << std::endl;
    };

    // 设置错误回调
    context->error_callback = [](const std::string& task_id,
                                 const std::string& error) {
        std::cerr << "[Error] Task " << task_id << " - Error: " << error
                  << std::endl;
    };

    // 设置完成回调
    context->completion_callback = [](const std::string& task_id) {
        std::cout << "[Complete] Task " << task_id << " completed" << std::endl;
    };
}

//============================================================================
// 便利函数实现
//============================================================================

SyncTaskExecutorPtr CreateSyncTaskExecutor(SharedComponentsPtr components) {
    try {
        auto executor = std::make_unique<SyncTaskExecutor>();
        if (executor->Init(components)) {
            return executor;
        }

        std::cerr << "Failed to initialize SyncTaskExecutor" << std::endl;
        return nullptr;

    } catch (const std::exception& e) {
        std::cerr << "Exception creating SyncTaskExecutor: " << e.what()
                  << std::endl;
        return nullptr;
    }
}

}  // namespace sync
}  // namespace framework
