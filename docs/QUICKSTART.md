# 快速开始指南

## 5分钟快速上手

### 1. 编译框架

```bash
cd framework
mkdir build && cd build
cmake ..
make
```

### 2. 运行示例

```bash
# 同步执行示例
./sync_example

# 异步流水线示例
./async_example
```

## 创建你的第一个任务

### Step 1: 定义业务组件

创建 `my_business.hpp`：

```cpp
#include "task_framework.hpp"

// 1. 定义业务组件
struct MyComponents : public framework::SharedComponents {
    std::shared_ptr<MyDataLoader> loader;
    std::shared_ptr<MyProcessor> processor;
    
    bool IsValid() const override {
        return loader && processor;
    }
};

// 2. 定义输入输出
struct MyInput : public framework::TaskInput {
    std::string data;
};

struct MyOutput : public framework::TaskResult {
    std::string result;
};
```

### Step 2: 实现阶段执行器

```cpp
// 3. 实现阶段执行器
class LoadStageExecutor : public framework::StageExecutor {
 public:
    bool Execute(framework::TaskContextPtr context) override {
        // 获取组件
        auto components = std::dynamic_pointer_cast<MyComponents>(context->components);
        auto input = std::dynamic_pointer_cast<MyInput>(context->input);
        
        // 执行业务逻辑
        auto loaded_data = components->loader->Load(input->data);
        
        // 保存结果到上下文
        context->SetStageData<std::string>("loaded_data", 
                                          std::make_shared<std::string>(loaded_data));
        
        return true;
    }
    
    bool ValidateInput(framework::TaskContextPtr context) override {
        return context && context->input && context->components;
    }
};

class ProcessStageExecutor : public framework::StageExecutor {
 public:
    bool Execute(framework::TaskContextPtr context) override {
        auto components = std::dynamic_pointer_cast<MyComponents>(context->components);
        
        // 获取上一阶段的数据
        auto loaded_data = context->GetStageData<std::string>("loaded_data");
        
        // 处理数据
        auto processed = components->processor->Process(*loaded_data);
        
        // 保存最终结果
        auto result = std::make_shared<MyOutput>();
        result->task_id = context->task_id;
        result->status = framework::TaskStatus::SUCCESS;
        result->result = processed;
        
        context->final_result = result;
        return true;
    }
    
    bool ValidateInput(framework::TaskContextPtr context) override {
        return context && context->components;
    }
};
```

### Step 3: 使用同步模式

```cpp
#include "sync_executor.hpp"
#include "my_business.hpp"

int main() {
    // 1. 创建组件
    auto components = std::make_shared<MyComponents>();
    components->loader = std::make_shared<MyDataLoader>();
    components->processor = std::make_shared<MyProcessor>();
    
    // 2. 创建同步执行器
    auto executor = framework::sync::CreateSyncTaskExecutor(components);
    
    // 3. 注册阶段
    auto task_executor = executor->GetTaskExecutor();
    task_executor->RegisterStageExecutor(framework::StageType::STAGE_1, 
                                        std::make_shared<LoadStageExecutor>());
    task_executor->RegisterStageExecutor(framework::StageType::STAGE_2, 
                                        std::make_shared<ProcessStageExecutor>());
    
    // 4. 创建输入
    auto input = std::make_shared<MyInput>();
    input->task_id = "my_task_001";
    input->data = "test data";
    
    // 5. 执行任务
    auto result = executor->ExecuteTask(input);
    
    // 6. 获取结果
    if (result && result->status == framework::TaskStatus::SUCCESS) {
        auto my_result = std::dynamic_pointer_cast<MyOutput>(result);
        std::cout << "Result: " << my_result->result << std::endl;
    }
    
    return 0;
}
```

### Step 4: 使用异步流水线模式

```cpp
#include "async_pipeline.hpp"
#include "my_business.hpp"

int main() {
    // 1-3步同上...
    
    // 4. 配置流水线
    framework::async::PipelineConfig config;
    config.SetStageWorkers(framework::StageType::STAGE_1, 4);  // Load阶段4个线程
    config.SetStageWorkers(framework::StageType::STAGE_2, 2);  // Process阶段2个线程
    
    // 5. 定义阶段顺序
    std::vector<framework::StageType> stages = {
        framework::StageType::STAGE_1,
        framework::StageType::STAGE_2
    };
    
    // 6. 创建异步执行器
    auto async_executor = framework::async::CreateAsyncPipelineExecutor(
        components, task_executor, stages, config);
    
    // 7. 提交任务
    auto input = std::make_shared<MyInput>();
    input->data = "test data";
    
    auto future = async_executor->SubmitTask(input);
    
    // 8. 等待结果
    auto result = future.get();
    
    if (result && result->status == framework::TaskStatus::SUCCESS) {
        auto my_result = std::dynamic_pointer_cast<MyOutput>(result);
        std::cout << "Result: " << my_result->result << std::endl;
    }
    
    // 9. 清理
    async_executor->Stop();
    
    return 0;
}
```

## 添加更多阶段

需要添加验证阶段？很简单：

```cpp
// 1. 实现新阶段
class ValidateStageExecutor : public framework::StageExecutor {
 public:
    bool Execute(framework::TaskContextPtr context) override {
        auto input = std::dynamic_pointer_cast<MyInput>(context->input);
        
        // 验证逻辑
        if (input->data.empty()) {
            context->ReportError("Input data is empty");
            return false;
        }
        
        return true;
    }
    
    bool ValidateInput(framework::TaskContextPtr context) override {
        return context && context->input;
    }
};

// 2. 注册新阶段
task_executor->RegisterStageExecutor(framework::StageType::STAGE_1, 
                                    std::make_shared<ValidateStageExecutor>());
task_executor->RegisterStageExecutor(framework::StageType::STAGE_2, 
                                    std::make_shared<LoadStageExecutor>());
task_executor->RegisterStageExecutor(framework::StageType::STAGE_3, 
                                    std::make_shared<ProcessStageExecutor>());

// 3. 更新流水线配置
std::vector<framework::StageType> stages = {
    framework::StageType::STAGE_1,  // Validate
    framework::StageType::STAGE_2,  // Load
    framework::StageType::STAGE_3   // Process
};
```

就这么简单！

## 常见模式

### 模式1: CPU密集型流水线

```cpp
config.SetStageWorkers(StageType::STAGE_1, 8);   // 并行预处理
config.SetStageWorkers(StageType::STAGE_2, 8);   // 并行处理
config.SetStageWorkers(StageType::STAGE_3, 8);   // 并行后处理
```

### 模式2: GPU瓶颈流水线

```cpp
config.SetStageWorkers(StageType::STAGE_1, 4);   // 预处理
config.SetStageWorkers(StageType::STAGE_2, 1);   // GPU推理（瓶颈）
config.SetStageWorkers(StageType::STAGE_3, 4);   // 后处理
```

### 模式3: IO密集型流水线

```cpp
config.SetStageWorkers(StageType::STAGE_1, 16);  // 大量IO读取
config.SetStageWorkers(StageType::STAGE_2, 4);   // 处理
config.SetStageWorkers(StageType::STAGE_3, 16);  // 大量IO写入
```

## 进阶技巧

### 1. 使用自定义阶段类型

```cpp
enum class MyStages : uint32_t {
    VALIDATE = 100,
    LOAD = 101,
    TRANSFORM = 102,
    ANALYZE = 103,
    SAVE = 104
};

// 注册时转换
executor->RegisterStageExecutor(
    static_cast<framework::StageType>(MyStages::VALIDATE), 
    std::make_shared<ValidateExecutor>());
```

### 2. 复杂数据传递

```cpp
// 传递复杂对象
struct ProcessedData {
    std::vector<float> features;
    std::string metadata;
};

context->SetStageData<ProcessedData>("processed", 
                                     std::make_shared<ProcessedData>(data));

// 在下一阶段获取
auto processed = context->GetStageData<ProcessedData>("processed");
```

### 3. 添加进度跟踪

```cpp
bool Execute(framework::TaskContextPtr context) override {
    context->ReportProgress("MyStage", 0.0f);
    
    // 处理前50%
    DoFirstHalf();
    context->ReportProgress("MyStage", 0.5f);
    
    // 处理后50%
    DoSecondHalf();
    context->ReportProgress("MyStage", 1.0f);
    
    return true;
}
```

### 4. 错误处理

```cpp
bool Execute(framework::TaskContextPtr context) override {
    try {
        // 业务逻辑
        DoSomething();
        return true;
    } catch (const std::exception& e) {
        context->ReportError("Stage failed: " + std::string(e.what()));
        return false;
    }
}
```

## 下一步

- 📖 阅读 [README.md](README.md) 了解完整功能
- 🔍 查看 [ARCHITECTURE_COMPARISON.md](ARCHITECTURE_COMPARISON.md) 了解设计思想
- 💡 运行 `example/` 目录下的示例代码
- 🚀 开始将框架应用到你的业务中

## 问题排查

### 编译错误
```bash
# 确保C++14支持
g++ --version  # 需要 >= 4.9

# 清理重新编译
rm -rf build && mkdir build && cd build && cmake .. && make
```

### 运行时错误
```cpp
// 检查组件有效性
if (!components->IsValid()) {
    std::cerr << "Components not initialized properly" << std::endl;
}

// 检查执行器注册
auto stages = executor->GetExecutorRegistry().GetRegisteredStages();
std::cout << "Registered stages: " << stages.size() << std::endl;
```

## 获取帮助

遇到问题？
1. 查看示例代码：`framework/example/`
2. 阅读详细文档：`framework/README.md`
3. 提交 Issue

祝开发愉快！🎉
