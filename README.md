# 通用任务执行框架 (Generic Task Execution Framework)

## 概述

这是一个从实际视频生成业务中抽象出来的通用任务执行框架，支持：
- ✅ **灵活的阶段定义**：可以根据业务需要添加任意数量的阶段
- ✅ **同步执行模式**：简单直接的任务执行
- ✅ **异步流水线模式**：高吞吐量的并发任务处理
- ✅ **业务解耦**：框架与业务逻辑完全分离
- ✅ **易于扩展**：新业务只需实现阶段执行器即可

**设计思想**：将复杂的业务流程抽象为"阶段"的概念，每个阶段都是一个独立的处理单元。框架负责调度和执行，业务只需关注每个阶段的具体逻辑。这种设计使得代码高度模块化、可测试、可维护。


## 核心架构

```
┌─────────────────────────────────────────────────────┐
│                  业务层 (Business)                   │
│  - 实现 SharedComponents                             │
│  - 实现 StageExecutor                                │
│  - 定义 TaskInput/TaskResult                        │
└─────────────────────────────────────────────────────┘
                         ↓
┌─────────────────────────────────────────────────────┐
│              执行器层 (Executor Layer)               │
│  - SyncTaskExecutor (同步)                          │
│  - AsyncPipelineExecutor (异步流水线)               │
└─────────────────────────────────────────────────────┘
                         ↓
┌─────────────────────────────────────────────────────┐
│               框架核心 (Framework Core)              │
│  - TaskContext (任务上下文)                         │
│  - TaskExecutor (任务执行器)                        │
│  - StageExecutorRegistry (阶段执行器注册表)         │
└─────────────────────────────────────────────────────┘
```

## 主要组件

### 1. 核心框架 (`task_framework.hpp`)

#### TaskContext - 任务上下文
- 存储任务的完整生命周期信息
- 管理各阶段的输入输出数据
- 支持进度、错误、完成回调

#### StageExecutor - 阶段执行器接口
```cpp
class StageExecutor {
    virtual bool Execute(TaskContextPtr context) = 0;
    virtual bool ValidateInput(TaskContextPtr context) = 0;
};
```

#### SharedComponents - 共享组件容器
- 使用 `std::any` 存储任意类型的业务组件
- 支持动态添加和获取组件

### 2. 同步执行器 (`sync_executor.hpp`)

```cpp
// 创建同步执行器
auto sync_executor = sync::CreateSyncTaskExecutor(components);

// 注册阶段执行器
sync_executor->GetTaskExecutor()->RegisterStageExecutor(
    StageType::STAGE_1, std::make_shared<MyStageExecutor>());

// 执行任务
auto result = sync_executor->ExecuteTask(input);
```

特点：
- 简单直接，按顺序执行各阶段
- 适合快速原型开发和调试
- 阻塞式执行，等待任务完成

### 3. 异步流水线执行器 (`async_pipeline.hpp`)

```cpp
// 配置流水线
async::PipelineConfig config;
config.SetStageWorkers(StageType::STAGE_1, 2);
config.SetStageWorkers(StageType::STAGE_2, 4);

// 创建异步执行器
auto async_executor = async::CreateAsyncPipelineExecutor(
    components, task_executor, pipeline_stages, config);

// 异步提交任务
auto future = async_executor->SubmitTask(input, TaskPriority::HIGH);
auto result = future.get();
```

特点：
- 多线程并发执行，提高吞吐量
- 支持任务优先级
- 各阶段独立的工作线程池
- 流水线式处理，各阶段并行工作
- 支持任务队列和超时管理

## 使用指南

### 步骤 1: 定义业务组件

```cpp
// 继承 SharedComponents
struct MyComponents : public framework::SharedComponents {
    std::shared_ptr<MyProcessor> processor;
    
    bool IsValid() const override {
        return processor != nullptr;
    }
};
```

### 步骤 2: 实现阶段执行器

```cpp
class MyStageExecutor : public framework::StageExecutor {
 public:
    bool Execute(framework::TaskContextPtr context) override {
        // 获取业务组件
        auto components = std::dynamic_pointer_cast<MyComponents>(context->components);

        // 获取输入数据
        auto input = std::dynamic_pointer_cast<MyInput>(context->input);

        // 执行业务逻辑
        auto result = components->processor->Process(input->data);

        // 保存中间结果
        context->SetStageData<MyData>("stage_output", 
                                     std::make_shared<MyData>(result));

        // 报告进度
        context->ReportProgress("MyStage", 1.0f);

        return true;
    }

    bool ValidateInput(framework::TaskContextPtr context) override {
        return context && context->input && context->components;
    }
};
```

### 步骤 3: 注册阶段并执行

```cpp
// 创建组件
auto components = std::make_shared<MyComponents>();
components->processor = std::make_shared<MyProcessor>();

// 创建执行器
auto executor = framework::CreateTaskExecutor(components);

// 注册阶段（可以添加任意多个阶段）
executor->RegisterStageExecutor(StageType::STAGE_1, 
                               std::make_shared<PreprocessExecutor>());
executor->RegisterStageExecutor(StageType::STAGE_2, 
                               std::make_shared<ProcessExecutor>());
executor->RegisterStageExecutor(StageType::STAGE_3, 
                               std::make_shared<PostprocessExecutor>());
// 可以继续添加更多阶段...

// 执行任务
auto result = executor->ExecuteTask(context);
```

## 扩展阶段

框架支持动态添加新阶段：

```cpp
// 定义新的阶段类型
enum class CustomStageType : uint32_t {
    VALIDATION = 100,      // 自定义阶段起始编号
    PREPROCESSING = 101,
    FEATURE_EXTRACTION = 102,
    MODEL_INFERENCE = 103,
    POSTPROCESSING = 104,
    RESULT_FORMATTING = 105
};

// 实现新阶段的执行器
class ValidationExecutor : public StageExecutor { /*...*/ };
class FeatureExtractionExecutor : public StageExecutor { /*...*/ };

// 注册新阶段
executor->RegisterStageExecutor(static_cast<StageType>(CustomStageType::VALIDATION), 
                               std::make_shared<ValidationExecutor>());
executor->RegisterStageExecutor(static_cast<StageType>(CustomStageType::FEATURE_EXTRACTION), 
                               std::make_shared<FeatureExtractionExecutor>());
```

## 示例程序

### 同步执行示例
```bash
cd framework
mkdir build && cd build
cmake ..
make
./sync_example
```

输出：
```
========================================
  Example: Sync Task Execution
========================================

>>> Submitting task: sync_task_001
>>> Input content: Hello World

=== Preprocess Stage ===
[Preprocessor] Processing: Preprocessed[Hello World]
...
Task sync_task_001 completed successfully
```

### 异步流水线示例
```bash
./async_example
```

输出：
```
========================================
  Example: Async Pipeline Execution
========================================

>>> Submitting 5 tasks...
  Submitting: async_task_001 (content: Task Data 1)
  Submitting: async_task_002 (content: Task Data 2)
  ...

--- Task 1 Result ---
  Task ID: async_task_001
  Status: SUCCESS
  Processed Content: Postprocessed[Processed[Preprocessed[Task Data 1]]]
  Processing Steps: 3
```

## 关键特性

### 1. 阶段可扩展性
- 使用 `StageType` 枚举定义阶段
- 支持自定义阶段编号（从 `CUSTOM_STAGE_START = 100` 开始）
- 可以任意添加、删除、重排阶段

### 2. 业务解耦
- 框架不依赖具体业务逻辑
- 通过 `std::any` 实现类型擦除
- 业务组件通过接口插入框架

### 3. 灵活的执行模式
- **同步模式**：简单、直接、易调试
- **异步流水线**：高性能、高吞吐量
- 两种模式使用相同的业务逻辑代码

### 4. 数据流管理
```cpp
// 在阶段间传递数据
context->SetStageData<MyData>("stage1_output", data);
auto data = context->GetStageData<MyData>("stage1_output");
```

### 5. 进度和状态跟踪
```cpp
// 报告进度
context->ReportProgress("StageName", 0.5f);

// 报告错误
context->ReportError("Error message");

// 报告完成
context->ReportCompletion();
```

## 从原有业务迁移

如果你有类似视频生成的业务代码，迁移步骤：

1. **识别阶段**：分析业务流程，划分为若干独立阶段
   - 例如：预处理 → 推理 → 后处理

2. **抽象组件**：将业务组件封装到 `SharedComponents`
   ```cpp
   struct MyBusinessComponents : public SharedComponents {
       std::shared_ptr<DataLoader> loader;
       std::shared_ptr<ModelInference> model;
       std::shared_ptr<ResultSaver> saver;
   };
   ```

3. **实现执行器**：为每个阶段实现 `StageExecutor`
   ```cpp
   class PreprocessExecutor : public StageExecutor { /*...*/ };
   class InferenceExecutor : public StageExecutor { /*...*/ };
   class PostprocessExecutor : public StageExecutor { /*...*/ };
   ```

4. **替换调用方式**：
   - **原来**：直接调用业务函数
   - **现在**：通过框架执行器调用

## 性能优化建议

### 异步流水线配置

```cpp
async::PipelineConfig config;

// 1. CPU密集型阶段：多线程
config.SetStageWorkers(StageType::PREPROCESSING, 4);

// 2. IO密集型阶段：多线程
config.SetStageWorkers(StageType::POSTPROCESSING, 4);

// 3. GPU密集型阶段：单线程或少量线程
config.SetStageWorkers(StageType::GPU_INFERENCE, 1);

// 4. 队列大小：平衡内存和吞吐量
config.input_queue_size = 100;
config.SetStageQueueSize(StageType::PREPROCESSING, 20);
```

## 目录结构

```
framework/
├── include/                    # 头文件
│   ├── task_framework.hpp     # 核心框架
│   ├── sync_executor.hpp      # 同步执行器
│   └── async_pipeline.hpp     # 异步流水线
├── src/                        # 实现文件
│   ├── task_framework.cpp
│   ├── sync_executor.cpp
│   └── async_pipeline.cpp
├── example/                    # 示例代码
│   ├── example_business.hpp   # 示例业务实现
│   ├── sync_example.cpp       # 同步示例
│   └── async_example.cpp      # 异步示例
├── CMakeLists.txt             # 构建配置
└── README.md                  # 本文档
```

## 最佳实践

1. **阶段粒度**：每个阶段应该是独立的、可测试的单元
2. **状态管理**：避免在执行器中保存状态，所有状态应在 `TaskContext` 中
3. **错误处理**：在 `Execute()` 中捕获异常，返回 `false` 表示失败
4. **资源管理**：将可复用资源放在 `SharedComponents` 中
5. **日志记录**：使用回调函数报告进度和错误

## 与原业务代码对比

| 方面 | 原业务代码 | 通用框架 |
|-----|----------|---------|
| 耦合度 | 高（业务逻辑与执行逻辑混合） | 低（完全解耦） |
| 扩展性 | 困难（修改需要改动多处） | 容易（添加新阶段即可） |
| 复用性 | 低（绑定特定业务） | 高（任意业务都可使用） |
| 测试性 | 困难（依赖具体业务） | 容易（每个阶段独立测试） |
| 维护性 | 困难（代码分散） | 容易（结构清晰） |

## License

此框架从实际业务代码中抽象而来，用于演示和学习目的。

## 贡献

欢迎提交 Issue 和 Pull Request！

---
