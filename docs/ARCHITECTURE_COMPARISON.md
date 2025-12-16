# 框架设计与原业务对比分析

## 架构演进

### 原业务架构 (VideoGen)

```
UniVideoGen
    ├── Init (初始化)
    │   ├── DatasetInit
    │   ├── SchedulerInit
    │   └── VaeDecoderInit
    │
    ├── Task (任务层)
    │   ├── PreprocessStageExecutor (预处理)
    │   ├── InferenceStageExecutor (推理)
    │   └── PostprocessStageExecutor (后处理)
    │
    ├── Sync (同步接口)
    │   └── SyncVideoGenerator
    │
    └── Async (异步接口)
        └── AsyncVideoGenerator
            └── PipelineVideoGenerator
```

**问题**：
- ✗ 业务逻辑与框架耦合严重
- ✗ 阶段固定为3个（预处理、推理、后处理）
- ✗ 难以迁移到其他业务场景
- ✗ 扩展新阶段需要修改多处代码

### 通用框架架构

```
Framework
    ├── Core (核心层)
    │   ├── TaskContext (任务上下文)
    │   ├── TaskExecutor (任务执行器)
    │   ├── StageExecutor (阶段执行器接口)
    │   └── SharedComponents (组件容器)
    │
    ├── Sync (同步层)
    │   └── SyncTaskExecutor
    │
    ├── Async (异步层)
    │   └── AsyncPipelineExecutor
    │
    └── Business (业务层 - 可插拔)
        ├── CustomComponents (业务组件)
        ├── Stage1Executor (阶段1)
        ├── Stage2Executor (阶段2)
        └── Stage3Executor (阶段3)
        └── ... (任意多个阶段)
```

**优势**：
- ✓ 框架与业务完全解耦
- ✓ 阶段数量完全自由
- ✓ 可应用于任何多阶段任务
- ✓ 添加新阶段只需实现新的执行器

## 核心抽象对比

### 1. 组件管理

#### 原业务代码
```cpp
struct VideoGenComponents {
    std::shared_ptr<CarlaData> dataset;           // 固定类型
    std::shared_ptr<Scheduler> scheduler;         // 固定类型
    std::shared_ptr<Vae> vae_decoder;            // 固定类型
    int device_id{0};
    uint32_t nc{7};
};
```
**问题**：组件类型硬编码，无法适配其他业务

#### 通用框架
```cpp
struct SharedComponents {
    std::unordered_map<std::string, std::any> components;  // 任意类型
    
    template<typename T>
    void AddComponent(const std::string& name, std::shared_ptr<T> component);
    
    template<typename T>
    std::shared_ptr<T> GetComponent(const std::string& name) const;
};
```
**优势**：使用 `std::any` 实现类型擦除，支持任意业务组件

### 2. 阶段定义

#### 原业务代码
```cpp
enum class StageType : uint32_t {
    NONE = 0,
    PREPROCESS,   // 固定
    INFERENCE,    // 固定
    POSTPROCESS   // 固定
};
```
**问题**：阶段类型固定，无法扩展

#### 通用框架
```cpp
enum class StageType : uint32_t {
    NONE = 0,
    STAGE_1,
    STAGE_2,
    STAGE_3,
    CUSTOM_STAGE_START = 100  // 自定义阶段起始编号
};

// 业务可以扩展：
enum class MyBusinessStages : uint32_t {
    VALIDATION = 100,
    DATA_LOADING = 101,
    PREPROCESSING = 102,
    FEATURE_EXTRACTION = 103,
    MODEL_INFERENCE = 104,
    POSTPROCESSING = 105,
    RESULT_FORMATTING = 106
};
```
**优势**：支持任意数量的自定义阶段

### 3. 数据传递

#### 原业务代码
```cpp
struct StageData {
    std::shared_ptr<PapPreResult> preprocess_output;     // 固定类型
    std::shared_ptr<SchedulerResult> inference_output;   // 固定类型
    UniVideoResultPtr final_result;                      // 固定类型
};
```
**问题**：数据类型与业务绑定

#### 通用框架
```cpp
// 动态数据存储
std::unordered_map<std::string, std::any> stage_data;

// 灵活的数据传递
template<typename T>
void SetStageData(const std::string& key, std::shared_ptr<T> data);

template<typename T>
std::shared_ptr<T> GetStageData(const std::string& key) const;
```
**优势**：数据类型完全自由，通过键值对传递

### 4. 执行器实现

#### 原业务代码
```cpp
class PreprocessStageExecutor : public StageExecutorBase {
    ADInference::MStatus Execute(TaskContextPtr context) override {
        // 硬编码的业务逻辑
        auto dataset = context->components->dataset;
        auto pre_result = std::make_shared<PapPreResult>();
        dataset->LoadLayout(...);
        context->stage_data.preprocess_output = pre_result;
        return ADInference::MStatus::M_OK;
    }
};
```
**问题**：执行器与具体业务类型紧密耦合

#### 通用框架
```cpp
class PreprocessStageExecutor : public framework::StageExecutor {
    bool Execute(framework::TaskContextPtr context) override {
        // 业务无关的框架调用
        auto components = std::dynamic_pointer_cast<MyComponents>(context->components);
        auto processor = components->GetComponent<MyProcessor>("preprocessor");
        
        // 动态数据传递
        auto result = processor->Process(...);
        context->SetStageData<MyResult>("preprocess_result", result);
        
        return true;
    }
};
```
**优势**：执行器只依赖抽象接口，业务逻辑可替换

## 使用场景对比

### 原业务：视频生成

```cpp
// 固定的3阶段流程
VideoGenComponents -> PreProcess -> Inference -> PostProcess -> VideoResult
```

只能用于视频生成任务

### 通用框架：任意多阶段任务

#### 示例1：图像处理流水线
```cpp
ImageComponents -> Resize -> Denoise -> Enhance -> Compress -> SaveImage
                   (阶段1)  (阶段2)  (阶段3)  (阶段4)   (阶段5)
```

#### 示例2：数据分析流水线
```cpp
DataComponents -> Extract -> Transform -> Validate -> Analyze -> Export
                  (阶段1)   (阶段2)    (阶段3)   (阶段4)  (阶段5)
```

#### 示例3：AI推理流水线
```cpp
AIComponents -> Preprocess -> FeatureExtract -> ModelInference -> Postprocess -> Format
                (阶段1)      (阶段2)         (阶段3)         (阶段4)      (阶段5)
```

## 扩展性对比

### 添加新阶段

#### 原业务代码
需要修改：
1. ✗ `StageType` 枚举（修改框架代码）
2. ✗ `TaskContext::StageData`（修改框架代码）
3. ✗ `TaskExecutor::ExecuteTask`（修改框架代码）
4. ✗ 多处条件判断和类型转换

**结论**：扩展成本高，容易引入bug

#### 通用框架
只需要：
1. ✓ 实现新的 `StageExecutor`
2. ✓ 注册到执行器
3. ✓ 添加到流水线配置

```cpp
// 1. 实现执行器
class NewStageExecutor : public StageExecutor { ... };

// 2. 注册
executor->RegisterStageExecutor(StageType::STAGE_4, 
                               std::make_shared<NewStageExecutor>());

// 3. 配置
std::vector<StageType> stages = {
    StageType::STAGE_1,
    StageType::STAGE_2,
    StageType::STAGE_3,
    StageType::STAGE_4  // 新阶段
};
```

**结论**：扩展成本低，不影响现有代码

## 代码复用性对比

### 原业务

```
VideoGen任务 ─────┐
                  │
AudioGen任务 ─────┼───→ 无法复用，需要重新实现
                  │
ImageGen任务 ─────┘
```

每个新业务都要重新实现整套框架

### 通用框架

```
Video业务 ────┐
             │
Audio业务 ────┼───→ 共用框架，只需实现业务执行器
             │
Image业务 ────┤
             │
Data业务 ─────┘
```

框架代码完全复用，只需实现业务逻辑

## 性能对比

### 同步模式
- 原业务：单线程顺序执行
- 通用框架：单线程顺序执行
- **性能相当**

### 异步模式

#### 原业务
```cpp
// 固定的3个阶段队列
ThreadSafeQueue preprocess_queue;
ThreadSafeQueue inference_queue;
ThreadSafeQueue postprocess_queue;

// 固定的工作线程数
config.preprocess_workers = 2;
config.inference_workers = 1;
config.postprocess_workers = 2;
```

#### 通用框架
```cpp
// 动态的阶段队列
std::unordered_map<StageType, ThreadSafeQueue> stage_queues;

// 灵活的工作线程配置
config.SetStageWorkers(StageType::STAGE_1, 4);
config.SetStageWorkers(StageType::STAGE_2, 2);
config.SetStageWorkers(StageType::STAGE_3, 8);
// 可以为任意阶段设置线程数
```

**优势**：更灵活的资源调度，可以根据每个阶段的特点优化

## 迁移建议

### 从原业务迁移到通用框架

#### 步骤1：识别阶段
```cpp
// 原业务的3个阶段
PreProcess  → STAGE_1 (或 CustomStageType::PREPROCESSING)
Inference   → STAGE_2 (或 CustomStageType::INFERENCE)
PostProcess → STAGE_3 (或 CustomStageType::POSTPROCESSING)
```

#### 步骤2：封装组件
```cpp
struct VideoGenComponents : public framework::SharedComponents {
    void Init() {
        AddComponent("dataset", std::make_shared<CarlaData>());
        AddComponent("scheduler", std::make_shared<Scheduler>());
        AddComponent("vae_decoder", std::make_shared<Vae>());
    }
    
    bool IsValid() const override {
        return HasComponent("dataset") && 
               HasComponent("scheduler") && 
               HasComponent("vae_decoder");
    }
};
```

#### 步骤3：改造执行器
```cpp
// 原来
class PreprocessStageExecutor {
    ADInference::MStatus Execute(TaskContextPtr context) {
        auto dataset = context->components->dataset;  // 直接访问
        // ...
    }
};

// 改造后
class PreprocessStageExecutor : public framework::StageExecutor {
    bool Execute(framework::TaskContextPtr context) override {
        auto components = std::dynamic_pointer_cast<VideoGenComponents>(context->components);
        auto dataset = components->GetComponent<CarlaData>("dataset");  // 通过接口访问
        // ...
        return true;
    }
};
```

#### 步骤4：替换初始化
```cpp
// 原来
auto video_gen = std::make_unique<UniVideoGen>();
video_gen->Init(model_files, config, device_id);

// 改造后
auto components = std::make_shared<VideoGenComponents>();
components->Init();  // 业务初始化

auto executor = CreateExampleTaskExecutor(components);
auto sync_gen = sync::CreateSyncTaskExecutor(components);
// 或
auto async_gen = async::CreateAsyncPipelineExecutor(components, executor, stages);
```

## 总结

| 维度 | 原业务代码 | 通用框架 | 改进 |
|-----|----------|---------|------|
| **解耦性** | 低 | 高 | ⬆️⬆️⬆️ |
| **扩展性** | 困难 | 容易 | ⬆️⬆️⬆️ |
| **复用性** | 不可复用 | 高度复用 | ⬆️⬆️⬆️ |
| **灵活性** | 固定3阶段 | 任意阶段 | ⬆️⬆️⬆️ |
| **维护性** | 困难 | 容易 | ⬆️⬆️⬆️ |
| **测试性** | 困难 | 容易 | ⬆️⬆️⬆️ |
| **学习曲线** | 陡峭 | 平缓 | ⬆️⬆️ |
| **性能** | 中等 | 中等-高 | ⬆️ |

## 性能优化特性

### 批处理机制 (Batch Processing)

针对 GPU 推理、数据库写入等高吞吐量场景，框架引入了批处理机制，允许阶段执行器一次性处理多个任务。

#### 优势
1.  **提高吞吐量**：减少单次调用的开销（如 GPU Kernel 启动、数据库事务提交）。
2.  **资源利用率**：更好地利用并行计算资源。
3.  **灵活配置**：可针对不同阶段设置不同的批处理大小。

#### 使用方式

1.  **实现 `ExecuteBatch` 接口**：
    在自定义的 `StageExecutor` 中重写 `ExecuteBatch` 方法。

    ```cpp
    class BatchInferenceStage : public StageExecutor {
    public:
        // 批量执行接口
        std::vector<bool> ExecuteBatch(const std::vector<TaskContextPtr>& contexts) override {
            // 1. 准备批量数据
            // 2. 调用批量接口 (如 model->ForwardBatch(inputs))
            // 3. 返回结果列表
            return results;
        }
        
        // 单条执行接口 (作为回退或默认实现)
        bool Execute(TaskContextPtr context) override {
            // ...
        }
    };
    ```

2.  **配置批处理大小**：
    在 `PipelineConfig` 中设置特定阶段的 `batch_size`。

    ```cpp
    PipelineConfig config;
    // 设置推理阶段的批处理大小为 8
    config.SetStageBatchSize(StageType::INFERENCE, 8);
    ```

3.  **运行机制**：
    *   Worker 线程会尝试从队列中获取最多 `batch_size` 个任务。
    *   如果队列中任务不足，会根据策略（如非阻塞尝试）获取当前可用任务。
    *   调用 `ExecuteBatch` 进行处理。
    *   分别处理每个任务的结果（成功/失败）。

**核心价值**：
1. **业务无关**：一次实现，到处使用
2. **高度灵活**：阶段可任意组合、扩展
3. **易于维护**：清晰的分层和职责划分
4. **促进复用**：框架代码完全复用，业务只需实现执行器

这个框架体现了**开闭原则**（对扩展开放，对修改关闭）和**依赖倒置原则**（依赖抽象而非具体实现）的软件设计思想。

# 改进方案概述

批处理支持（已实现）：

背景：对于 GPU 推理、数据库写入或网络传输等阶段，单条处理效率远低于批量处理。
改进：修改了 StageWorker，使其能够从队列中一次性获取多个任务，并调用新增的 ExecuteBatchStage 接口进行批量执行。
配置：在 PipelineConfig 中增加了 stage_batch_sizes 配置，可针对不同阶段设置不同的批处理大小。
### 自适应线程伸缩 (Auto-Scaling)

针对流量波动场景，框架实现了基于队列深度和系统负载（CPU/GPU）的动态线程扩缩容机制。

#### 优势
1.  **弹性伸缩**：流量高峰自动增加线程，快速消化积压；流量低谷自动回收线程，节省资源。
2.  **过载保护**：结合 CPU/GPU 利用率阈值，防止在系统负载过高时盲目扩容导致雪崩。
3.  **精细控制**：可针对每个阶段单独配置最小/最大线程数、扩缩容阈值。

#### 工作原理

1.  **监控**：
    *   独立的 `AutoScalingWorker` 线程定期（如每 2 秒）检查各阶段状态。
    *   监控指标：各阶段队列深度（Queue Ratio）、系统 CPU/GPU 利用率。

2.  **扩容策略 (Scale Up)**：
    *   触发条件：队列深度 > `scale_up_queue_ratio` (默认 0.7) 且 当前线程数 < `max_stage_workers`。
    *   保护机制：如果 CPU 或 GPU 利用率超过阈值（`scale_up_cpu_threshold` / `scale_up_gpu_threshold`），则暂停扩容，防止加剧系统负载。

3.  **缩容策略 (Scale Down)**：
    *   触发条件：队列深度 < `scale_down_queue_ratio` (默认 0.2) 且 当前线程数 > `min_stage_workers`。
    *   执行方式：向该阶段发送停止信号，Worker 线程在完成当前任务后优雅退出。

#### 使用方式

```cpp
PipelineConfig config;
config.enable_auto_scaling = true;
config.scaling_interval = std::chrono::seconds(2);

// 设置扩缩容阈值
config.scale_up_queue_ratio = 0.7f;
config.scale_down_queue_ratio = 0.2f;

// 设置资源保护阈值
config.scale_up_cpu_threshold = 0.8f;
config.scale_up_gpu_threshold = 0.8f;

// 设置特定阶段的线程数限制
config.SetStageWorkerLimits(StageType::INFERENCE, 1, 8); // 最少1个，最多8个

// 注册资源监控回调
config.cpu_usage_callback = []() { return GetSystemCpuUsage(); };
config.gpu_usage_callback = []() { return GetSystemGpuUsage(); };
```

**核心价值**：
1. **业务无关**：一次实现，到处使用
2. **高度灵活**：阶段可任意组合、扩展
3. **易于维护**：清晰的分层和职责划分
4. **促进复用**：框架代码完全复用，业务只需实现执行器

这个框架体现了**开闭原则**（对扩展开放，对修改关闭）和**依赖倒置原则**（依赖抽象而非具体实现）的软件设计思想。

# 改进方案概述

批处理支持（已实现）：

背景：对于 GPU 推理、数据库写入或网络传输等阶段，单条处理效率远低于批量处理。
改进：修改了 StageWorker，使其能够从队列中一次性获取多个任务，并调用新增的 ExecuteBatchStage 接口进行批量执行。
配置：在 PipelineConfig 中增加了 stage_batch_sizes 配置，可针对不同阶段设置不同的批处理大小。

自适应线程伸缩（已实现）：

背景：固定线程数无法应对突发流量，且可能导致资源浪费。
改进：实现了 AutoScalingWorker，根据队列深度和 CPU/GPU 利用率动态调整各阶段线程池大小。
配置：增加了 enable_auto_scaling, scaling_interval, 阈值配置以及资源监控回调接口。

资源隔离与亲和性（建议）：

背景：CPU 密集型和 I/O 密集型任务混合可能导致上下文切换开销。
建议：使用 pthread_setaffinity_np 将特定阶段的线程绑定到指定的 CPU 核心。