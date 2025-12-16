# 通用任务执行框架 - 项目总结

## 项目概述

本项目从实际的视频生成业务代码中抽象出一个**通用的、业务无关的任务执行框架**，实现了业务逻辑与框架的完全解耦。

## 目录结构

```
framework/
├── include/                          # 框架头文件
│   ├── task_framework.hpp           # 核心框架（任务、阶段、执行器）
│   ├── sync_executor.hpp            # 同步执行器接口
│   └── async_pipeline.hpp           # 异步流水线接口
│
├── src/                              # 框架实现
│   ├── task_framework.cpp
│   ├── sync_executor.cpp
│   └── async_pipeline.cpp
│
├── example/                          # 示例代码
│   ├── example_business.hpp         # 示例业务实现
│   ├── sync_example.cpp             # 同步模式示例
│   └── async_example.cpp            # 异步流水线示例
│
├── CMakeLists.txt                   # 构建配置
├── README.md                        # 完整文档
├── ARCHITECTURE_COMPARISON.md       # 架构对比分析
└── QUICKSTART.md                    # 快速开始指南
```

## 核心设计

### 1. 三层架构

```
┌──────────────────────────────────────────┐
│         业务层 (Business Layer)          │  ← 业务开发者关注
│  • 实现 SharedComponents                 │
│  • 实现 StageExecutor                    │
│  • 定义 TaskInput/TaskResult            │
└──────────────────────────────────────────┘
                    ↓
┌──────────────────────────────────────────┐
│       执行器层 (Executor Layer)          │  ← 框架提供
│  • SyncTaskExecutor (同步)              │
│  • AsyncPipelineExecutor (异步流水线)   │
└──────────────────────────────────────────┘
                    ↓
┌──────────────────────────────────────────┐
│        框架核心 (Core Framework)         │  ← 框架提供
│  • TaskContext (任务上下文)             │
│  • TaskExecutor (任务执行器)            │
│  • StageExecutorRegistry (注册表)       │
└──────────────────────────────────────────┘
```

### 2. 核心组件

#### TaskContext - 任务上下文
- 管理任务的完整生命周期
- 存储各阶段的输入输出数据
- 支持回调函数（进度、错误、完成）

#### StageExecutor - 阶段执行器（抽象接口）
```cpp
class StageExecutor {
    virtual bool Execute(TaskContextPtr context) = 0;
    virtual bool ValidateInput(TaskContextPtr context) = 0;
};
```

#### SharedComponents - 共享组件容器
- 使用 `std::any` 实现类型擦除
- 支持动态添加任意类型的业务组件
- 完全业务无关

### 3. 两种执行模式

#### 同步模式 (SyncTaskExecutor)
- 简单直接，按顺序执行各阶段
- 适合快速原型、调试、简单任务
- 阻塞式执行

#### 异步流水线模式 (AsyncPipelineExecutor)
- 多线程并发执行
- 各阶段独立的工作线程池
- 支持任务优先级和队列管理
- 适合高吞吐量场景

## 关键特性

### ✅ 业务无关
框架与具体业务完全解耦，可应用于任何多阶段任务：
- 视频/图像处理
- 数据分析流水线
- AI推理流程
- ETL数据处理
- ...

### ✅ 阶段可扩展
```cpp
// 支持任意数量的阶段
enum class StageType : uint32_t {
    STAGE_1, STAGE_2, STAGE_3,
    CUSTOM_STAGE_START = 100  // 自定义起始编号
};

// 添加新阶段只需：
// 1. 实现新的 StageExecutor
// 2. 注册到执行器
// 3. 添加到流水线配置
```

### ✅ 灵活的数据传递
```cpp
// 阶段间传递任意类型数据
context->SetStageData<MyData>("key", data);
auto data = context->GetStageData<MyData>("key");
```

### ✅ 完整的状态管理
- 任务状态跟踪
- 阶段执行结果记录
- 时间统计
- 错误信息收集

### ✅ 高性能异步流水线
- 各阶段并行工作
- 线程池可配置
- 优先级队列
- 资源动态调度

## 使用示例

### 最小示例（3个阶段）

```cpp
// 1. 定义组件
struct MyComponents : public framework::SharedComponents {
    std::shared_ptr<Preprocessor> prep;
    std::shared_ptr<Processor> proc;
    std::shared_ptr<Postprocessor> post;
};

// 2. 实现执行器
class Stage1Executor : public framework::StageExecutor {
    bool Execute(framework::TaskContextPtr context) override {
        // 业务逻辑
        return true;
    }
    bool ValidateInput(framework::TaskContextPtr context) override {
        return true;
    }
};

// 3. 注册并执行
auto components = std::make_shared<MyComponents>();
auto executor = framework::CreateTaskExecutor(components);
executor->RegisterStageExecutor(StageType::STAGE_1, 
                               std::make_shared<Stage1Executor>());
executor->RegisterStageExecutor(StageType::STAGE_2, 
                               std::make_shared<Stage2Executor>());
executor->RegisterStageExecutor(StageType::STAGE_3, 
                               std::make_shared<Stage3Executor>());

auto result = executor->ExecuteTask(context);
```

### 异步流水线示例

```cpp
// 配置流水线
framework::async::PipelineConfig config;
config.SetStageWorkers(StageType::STAGE_1, 4);
config.SetStageWorkers(StageType::STAGE_2, 2);
config.SetStageWorkers(StageType::STAGE_3, 4);

// 创建异步执行器
std::vector<StageType> stages = {
    StageType::STAGE_1,
    StageType::STAGE_2,
    StageType::STAGE_3
};

auto async_executor = framework::async::CreateAsyncPipelineExecutor(
    components, task_executor, stages, config);

// 提交任务
auto future = async_executor->SubmitTask(input);
auto result = future.get();
```

## 编译与运行

```bash
# 编译
cd framework
mkdir build && cd build
cmake ..
make

# 运行示例
./sync_example      # 同步示例
./async_example     # 异步流水线示例
```

## 性能特点

### 同步模式
- 单线程顺序执行
- 内存占用小
- 易于调试
- 适合简单任务

### 异步流水线
- 多线程并发
- 流水线并行
- 高吞吐量
- 适合批量处理

**性能对比示例**：
- 同步模式：1个任务耗时 T，5个任务耗时 5T
- 异步流水线：5个任务耗时 ≈ T + ε（流水线填充后）

## 从原业务迁移

### 原业务结构
```cpp
// 视频生成业务（紧耦合）
VideoGenComponents -> PreProcess -> Inference -> PostProcess -> VideoResult
```

### 迁移后结构
```cpp
// 通用框架（松耦合）
SharedComponents -> Stage1 -> Stage2 -> Stage3 -> TaskResult
                    ↓         ↓         ↓
                业务执行器（可替换）
```

### 迁移步骤
1. 识别业务阶段
2. 封装业务组件到 SharedComponents
3. 为每个阶段实现 StageExecutor
4. 替换初始化和调用方式

详见：[ARCHITECTURE_COMPARISON.md](ARCHITECTURE_COMPARISON.md)

## 设计原则

### 开闭原则
- 对扩展开放：可以添加任意多个阶段
- 对修改关闭：添加新阶段不需要修改框架代码

### 依赖倒置原则
- 框架依赖抽象接口（StageExecutor）
- 业务实现具体接口
- 框架不依赖具体业务

### 单一职责原则
- 框架负责任务调度和执行
- 业务负责具体逻辑实现
- 职责清晰分离

### 里氏替换原则
- 任何 StageExecutor 的实现都可以互换
- 不影响框架功能

## 应用场景

### 1. 视频/图像处理
```
LoadImage -> Resize -> Denoise -> Enhance -> Compress -> SaveImage
```

### 2. 数据分析
```
LoadData -> Clean -> Transform -> Analyze -> Visualize -> Export
```

### 3. AI推理流程
```
LoadModel -> Preprocess -> FeatureExtract -> Inference -> Postprocess -> Format
```

### 4. ETL流程
```
Extract -> Validate -> Transform -> Enrich -> Load -> Verify
```

### 5. 文档处理
```
Parse -> OCR -> Classify -> Extract -> Format -> Save
```

## 技术亮点

### 1. 类型擦除 (Type Erasure)
使用 `std::any` 实现业务组件的动态存储，避免模板膨胀

### 2. 动态多态
通过虚函数实现阶段执行器的多态，支持运行时替换

### 3. 线程安全
- 优先级队列的线程安全实现
- 任务状态的原子操作
- 数据访问的互斥保护

### 4. 流水线架构
各阶段并行工作，类似CPU流水线，提高吞吐量

### 5. 资源管理
- RAII原则
- 智能指针管理生命周期
- 优雅的启动和关闭

## 对比总结

| 维度 | 原业务代码 | 通用框架 |
|-----|----------|---------|
| 耦合度 | 高 | 低 |
| 扩展性 | 困难 | 容易 |
| 复用性 | 不可复用 | 高度复用 |
| 阶段数 | 固定3个 | 任意个 |
| 维护性 | 困难 | 容易 |
| 学习成本 | 高 | 低 |
| 适用场景 | 单一业务 | 任意业务 |

## 未来扩展方向

### 1. 增强功能
- [ ] 支持条件分支（if-else 流程）
- [ ] 支持循环阶段（while 循环）
- [ ] 支持并行阶段（fork-join）
- [ ] 支持嵌套流水线

### 2. 性能优化
- [ ] 零拷贝数据传递
- [ ] 任务批处理
- [ ] 动态负载均衡
- [ ] GPU任务调度

### 3. 监控与调试
- [ ] 详细的性能分析
- [ ] 可视化流程图
- [ ] 断点调试支持
- [ ] 日志系统集成

### 4. 持久化
- [ ] 任务状态持久化
- [ ] 断点续传
- [ ] 分布式任务调度

## 文档导航

- **[README.md](README.md)** - 完整的功能文档和API参考
- **[QUICKSTART.md](QUICKSTART.md)** - 5分钟快速上手指南
- **[ARCHITECTURE_COMPARISON.md](ARCHITECTURE_COMPARISON.md)** - 详细的架构对比分析
- **[example/](example/)** - 可运行的示例代码

## 总结

这个框架展示了如何从具体业务中抽象出通用的设计模式：

1. **识别共性**：多阶段任务的共同特征
2. **抽象接口**：定义业务无关的抽象层
3. **类型擦除**：使用 `std::any` 支持任意类型
4. **灵活配置**：运行时动态组装流程
5. **高度复用**：一次实现，到处使用

**核心价值**：将复杂的业务流程抽象为简单的"阶段"概念，实现业务逻辑与执行框架的完全解耦，大幅提升代码的可维护性、可测试性和可复用性。

---

**License**: 教育和学习用途

**Author**: 从视频生成业务重构而来

**Date**: 2025
