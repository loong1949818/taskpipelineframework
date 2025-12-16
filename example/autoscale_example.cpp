#include "async_pipeline.hpp"
#include "example_business.hpp"
#include "system_monitor.hpp"
#include <iostream>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>
#include <random>

using namespace framework;
using namespace framework::async;
using namespace framework::monitor;
using namespace example;

// 模拟一个耗时的阶段执行器
class HeavyWorkStage : public StageExecutor {
public:
    bool Execute(TaskContextPtr context) override {
        // 获取预处理结果
        auto preprocessed = context->GetStageData<std::string>("preprocessed_data");
        if (!preprocessed) {
            std::cerr << "No preprocessed data found in HeavyWorkStage" << std::endl;
            return false;
        }

        // 模拟耗时操作 200ms
        std::this_thread::sleep_for(std::chrono::milliseconds(200));

        // 模拟产生处理结果，以便下一阶段使用
        std::string processed = "HeavyProcessed[" + *preprocessed + "]";
        context->SetStageData<std::string>("processed_data", std::make_shared<std::string>(processed));
        
        return true;
    }

    bool ValidateInput(TaskContextPtr context) override {
        return true;
    }
};

int main() {
    std::cout << "===========================================" << std::endl;
    std::cout << "      Auto-Scaling Example                 " << std::endl;
    std::cout << "===========================================" << std::endl;

    // 1. 初始化组件
    auto components = std::make_shared<ExampleComponents>();
    components->preprocessor = std::make_shared<DataProcessor>();
    components->processor = std::make_shared<DataProcessor>();
    components->postprocessor = std::make_shared<DataProcessor>();
    
    // 2. 注册阶段执行器
    auto task_executor = std::make_shared<TaskExecutor>(components);
    
    // 注册一个耗时的阶段作为 STAGE_2
    task_executor->RegisterStageExecutor(StageType::STAGE_1, std::make_shared<PreprocessStageExecutor>());
    task_executor->RegisterStageExecutor(StageType::STAGE_2, std::make_shared<HeavyWorkStage>());
    task_executor->RegisterStageExecutor(StageType::STAGE_3, std::make_shared<PostprocessStageExecutor>());

    // 3. 配置流水线
    PipelineConfig config;
    config.input_queue_size = 100;
    config.default_workers = 1; // 初始只有1个worker
    
    // 开启自动扩缩容
    config.enable_auto_scaling = true;
    config.scaling_interval = std::chrono::seconds(2); // 每2秒检查一次
    config.scale_up_queue_ratio = 0.3f; // 队列超过30%就扩容（为了演示容易触发）
    config.scale_down_queue_ratio = 0.1f; // 队列低于10%缩容
    
    // 设置 STAGE_2 的扩缩容限制
    config.SetStageWorkerLimits(StageType::STAGE_2, 1, 5); // 最少1个，最多5个
    config.SetStageQueueSize(StageType::STAGE_2, 20); // 队列大小20

    // 使用真实的 CPU 利用率回调
    // 注意：为了演示扩缩容，我们这里仍然需要确保 CPU 利用率不会过高导致阻止扩容
    // 实际场景中，如果 CPU 真的很高，阻止扩容是正确的行为
    static SystemMonitor monitor;
    config.cpu_usage_callback = []() -> float {
        float usage = monitor.GetCpuUsage(std::chrono::milliseconds(50));
        // std::cout << "[System] Current CPU Usage: " << usage * 100.0f << "%" << std::endl;
        return usage;
    };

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

    // 5. 持续提交任务以触发扩容
    std::cout << "Submitting tasks to trigger scale UP..." << std::endl;
    
    std::atomic<bool> producing{true};
    std::thread producer([&]() {
        for (int i = 0; i < 50; ++i) {
            auto input = std::make_shared<ExampleTaskInput>();
            input->content = "Data_" + std::to_string(i);
            pipeline->SubmitTask(input);
            // 快速提交，每50ms一个，而处理需要200ms，必然导致积压
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        producing = false;
    });

    // 观察一段时间的扩容
    for (int i = 0; i < 10; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        std::cout << "--- Status Check " << i << " ---" << std::endl;
        std::cout << pipeline->GetStatisticsString();
    }

    producer.join();
    
    std::cout << "\nStop submitting tasks, waiting for scale DOWN..." << std::endl;
    
    // 等待任务处理完，观察缩容
    for (int i = 0; i < 10; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        if (pipeline->GetActiveTaskCount() == 0) {
            std::cout << "All tasks finished." << std::endl;
        }
    }

    pipeline->Stop();
    return 0;
}
