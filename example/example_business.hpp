#pragma once

#include "../include/task_framework.hpp"
#include <iostream>
#include <thread>

namespace example {

//============================================================================
// 示例业务数据结构
//============================================================================

// 业务组件示例
struct DataProcessor {
    std::string name;
    int processing_time_ms{100};  // 模拟处理时间

    void Process(const std::string& data) {
        std::cout << "[" << name << "] Processing: " << data << std::endl;
        std::this_thread::sleep_for(
            std::chrono::milliseconds(processing_time_ms));
        std::cout << "[" << name << "] Processing complete" << std::endl;
    }
};

// 业务共享组件
struct ExampleComponents : public framework::SharedComponents {
    std::shared_ptr<DataProcessor> preprocessor;
    std::shared_ptr<DataProcessor> processor;
    std::shared_ptr<DataProcessor> postprocessor;

    bool IsValid() const override {
        return preprocessor && processor && postprocessor;
    }
};

// 示例任务输入
struct ExampleTaskInput : public framework::TaskInput {
    std::string content;  // 业务数据
    int complexity{1};    // 复杂度（影响处理时间）
};

// 示例任务输出
struct ExampleTaskResult : public framework::TaskResult {
    std::string processed_content;  // 处理后的数据
    int processing_steps{0};        // 处理步数
};

//============================================================================
// 阶段执行器实现
//============================================================================

// 预处理阶段
class PreprocessStageExecutor : public framework::StageExecutor {
 public:
    bool Execute(framework::TaskContextPtr context) override {
        std::cout << "=== Preprocess Stage ===" << std::endl;

        auto input =
            std::dynamic_pointer_cast<ExampleTaskInput>(context->input);
        if (!input) {
            return false;
        }

        auto components =
            std::dynamic_pointer_cast<ExampleComponents>(context->components);
        if (!components || !components->preprocessor) {
            return false;
        }

        // 业务逻辑：预处理数据
        std::string preprocessed = "Preprocessed[" + input->content + "]";
        components->preprocessor->Process(preprocessed);

        // 保存中间结果
        context->SetStageData<std::string>(
            "preprocessed_data", std::make_shared<std::string>(preprocessed));

        // 报告进度
        context->ReportProgress("Preprocess", 1.0f);

        return true;
    }

    bool ValidateInput(framework::TaskContextPtr context) override {
        return context && context->input && context->components;
    }
};

// 处理阶段
class ProcessStageExecutor : public framework::StageExecutor {
 public:
    bool Execute(framework::TaskContextPtr context) override {
        std::cout << "=== Process Stage ===" << std::endl;

        auto components =
            std::dynamic_pointer_cast<ExampleComponents>(context->components);
        if (!components || !components->processor) {
            return false;
        }

        // 获取预处理结果
        auto preprocessed =
            context->GetStageData<std::string>("preprocessed_data");
        if (!preprocessed) {
            std::cerr << "No preprocessed data found" << std::endl;
            return false;
        }

        // 业务逻辑：处理数据
        std::string processed = "Processed[" + *preprocessed + "]";
        components->processor->Process(processed);

        // 保存中间结果
        context->SetStageData<std::string>(
            "processed_data", std::make_shared<std::string>(processed));

        // 报告进度
        context->ReportProgress("Process", 1.0f);

        return true;
    }

    bool ValidateInput(framework::TaskContextPtr context) override {
        return context && context->components;
    }
};

// 后处理阶段
class PostprocessStageExecutor : public framework::StageExecutor {
 public:
    bool Execute(framework::TaskContextPtr context) override {
        std::cout << "=== Postprocess Stage ===" << std::endl;

        auto components =
            std::dynamic_pointer_cast<ExampleComponents>(context->components);
        if (!components || !components->postprocessor) {
            return false;
        }

        // 获取处理结果
        auto processed = context->GetStageData<std::string>("processed_data");
        if (!processed) {
            std::cerr << "No processed data found" << std::endl;
            return false;
        }

        // 业务逻辑：后处理数据
        std::string postprocessed = "Postprocessed[" + *processed + "]";
        components->postprocessor->Process(postprocessed);

        // 创建最终结果
        auto result = std::make_shared<ExampleTaskResult>();
        result->task_id = context->task_id;
        result->status = framework::TaskStatus::SUCCESS;
        result->processed_content = postprocessed;
        result->processing_steps = 3;

        // 保存到上下文
        context->final_result = result;

        // 报告进度
        context->ReportProgress("Postprocess", 1.0f);

        return true;
    }

    bool ValidateInput(framework::TaskContextPtr context) override {
        return context && context->components;
    }
};

//============================================================================
// 示例业务初始化函数
//============================================================================

inline std::shared_ptr<ExampleComponents> CreateExampleComponents(
    int device_id = 0) {
    auto components = std::make_shared<ExampleComponents>();
    components->device_id = device_id;

    // 创建业务组件
    components->preprocessor = std::make_shared<DataProcessor>();
    components->preprocessor->name = "Preprocessor";
    components->preprocessor->processing_time_ms = 100;

    components->processor = std::make_shared<DataProcessor>();
    components->processor->name = "MainProcessor";
    components->processor->processing_time_ms = 200;

    components->postprocessor = std::make_shared<DataProcessor>();
    components->postprocessor->name = "Postprocessor";
    components->postprocessor->processing_time_ms = 100;

    std::cout << "Example components created" << std::endl;

    return components;
}

inline framework::TaskExecutorPtr CreateExampleTaskExecutor(
    std::shared_ptr<ExampleComponents> components) {
    auto executor = framework::CreateTaskExecutor(components);
    if (!executor) {
        return nullptr;
    }

    // 注册阶段执行器
    executor->RegisterStageExecutor(
        framework::StageType::STAGE_1,
        std::make_shared<PreprocessStageExecutor>());
    executor->RegisterStageExecutor(framework::StageType::STAGE_2,
                                    std::make_shared<ProcessStageExecutor>());
    executor->RegisterStageExecutor(
        framework::StageType::STAGE_3,
        std::make_shared<PostprocessStageExecutor>());

    std::cout << "Example task executor created with 3 stages" << std::endl;

    return executor;
}

}  // namespace example
