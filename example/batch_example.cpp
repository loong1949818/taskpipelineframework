#include "async_pipeline.hpp"
#include "example_business.hpp"
#include <iostream>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>

using namespace framework;
using namespace framework::async;
using namespace example;

// 模拟一个支持批处理的阶段执行器（替代 ProcessStageExecutor）
class BatchInferenceStage : public StageExecutor {
public:
    // 单条执行（回退机制）
    bool Execute(TaskContextPtr context) override {
        std::cout << "[BatchInference] Single execution for task " << context->task_id << std::endl;
        
        auto preprocessed = context->GetStageData<std::string>("preprocessed_data");
        if (!preprocessed) return false;

        std::string processed = "SingleProcessed[" + *preprocessed + "]";
        context->SetStageData<std::string>("processed_data", std::make_shared<std::string>(processed));
        
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        return true;
    }

    // 批量执行（核心演示）
    std::vector<bool> ExecuteBatch(const std::vector<TaskContextPtr>& contexts) override {
        std::cout << "\n>>> [BatchInference] Batch execution for " << contexts.size() << " tasks: [ ";
        for (const auto& ctx : contexts) {
            std::cout << ctx->task_id << " ";
        }
        std::cout << "]" << std::endl;

        // 模拟批量处理比单条处理更高效
        // 假设单条需要 50ms，批量 4 条可能只需要 80ms 而不是 200ms
        std::this_thread::sleep_for(std::chrono::milliseconds(80));

        std::vector<bool> results;
        results.reserve(contexts.size());

        for (auto& context : contexts) {
            auto preprocessed = context->GetStageData<std::string>("preprocessed_data");
            if (preprocessed) {
                std::string processed = "BatchProcessed[" + *preprocessed + "]";
                context->SetStageData<std::string>("processed_data", std::make_shared<std::string>(processed));
                results.push_back(true);
            } else {
                results.push_back(false);
            }
        }

        return results;
    }

    bool ValidateInput(TaskContextPtr context) override {
        return true;
    }
};

int main() {
    std::cout << "===========================================" << std::endl;
    std::cout << "      Batch Processing Example             " << std::endl;
    std::cout << "===========================================" << std::endl;

    // 1. 初始化组件
    auto components = std::make_shared<ExampleComponents>();
    components->preprocessor = std::make_shared<DataProcessor>();
    components->preprocessor->name = "Preprocessor";
    // 注意：BatchInferenceStage 其实不需要 components->processor，但为了完整性我们还是初始化它
    components->processor = std::make_shared<DataProcessor>();
    components->processor->name = "Processor";
    components->postprocessor = std::make_shared<DataProcessor>();
    components->postprocessor->name = "Postprocessor";
    
    // 2. 注册阶段执行器
    auto task_executor = std::make_shared<TaskExecutor>(components);
    
    // 注册普通阶段 (STAGE_1 -> Preprocess)
    task_executor->RegisterStageExecutor(StageType::STAGE_1, std::make_shared<PreprocessStageExecutor>());
    // 注册支持批处理的阶段 (STAGE_2 -> Batch Inference)
    task_executor->RegisterStageExecutor(StageType::STAGE_2, std::make_shared<BatchInferenceStage>());
    // 注册普通阶段 (STAGE_3 -> Postprocess)
    task_executor->RegisterStageExecutor(StageType::STAGE_3, std::make_shared<PostprocessStageExecutor>());

    // 3. 配置流水线
    PipelineConfig config;
    config.input_queue_size = 100;
    config.default_workers = 2;
    
    // 关键配置：设置 STAGE_2 的批处理大小为 4
    config.SetStageBatchSize(StageType::STAGE_2, 4);
    
    // 设置该阶段只有一个 worker，以便更容易观察到批处理效果（避免多线程抢占导致凑不齐批次）
    config.SetStageWorkers(StageType::STAGE_2, 1); 

    std::vector<StageType> stages = {
        StageType::STAGE_1,
        StageType::STAGE_2,
        StageType::STAGE_3
    };

    // 4. 创建并启动流水线
    auto pipeline = CreateAsyncPipelineExecutor(components, task_executor, stages, config);
    if (!pipeline->Start()) {
        std::cerr << "Failed to start pipeline" << std::endl;
        return 1;
    }

    // 5. 快速提交多个任务以触发批处理
    const int TASK_COUNT = 12;
    std::cout << "Submitting " << TASK_COUNT << " tasks rapidly..." << std::endl;
    
    std::vector<std::future<TaskResultPtr>> futures;
    for (int i = 0; i < TASK_COUNT; ++i) {
        auto input = std::make_shared<ExampleTaskInput>();
        input->content = "Data_" + std::to_string(i);
        futures.push_back(pipeline->SubmitTask(input));
    }

    // 6. 等待结果
    int completed = 0;
    for (auto& f : futures) {
        auto result = f.get();
        if (result->status == TaskStatus::SUCCESS) {
            completed++;
        }
    }

    std::cout << "\nAll tasks processed. Completed: " << completed << "/" << TASK_COUNT << std::endl;
    std::cout << pipeline->GetStatisticsString() << std::endl;

    pipeline->Stop();
    return 0;
}
