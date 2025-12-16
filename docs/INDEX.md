# 通用任务执行框架

> 从视频生成业务中抽象出的通用多阶段任务执行框架

[English](#) | [中文](README_CN.md)

## 快速导航

- 🚀 **[快速开始](QUICKSTART.md)** - 5分钟上手
- 📖 **[完整文档](README.md)** - API参考和详细说明
- 🏗️ **[架构对比](ARCHITECTURE_COMPARISON.md)** - 设计思想和演进
- 📝 **[项目总结](SUMMARY.md)** - 核心特性和技术亮点

## 一分钟了解

这是一个从实际视频生成业务中抽象出来的**通用任务执行框架**。它将复杂的多阶段业务流程抽象为可配置的"阶段"，实现了业务逻辑与执行框架的完全解耦。

### 核心特性

- ✅ **业务无关** - 可应用于任何多阶段任务
- ✅ **阶段可扩展** - 支持任意数量的自定义阶段  
- ✅ **两种模式** - 同步执行 & 异步流水线
- ✅ **高性能** - 多线程并发、流水线并行
- ✅ **易于使用** - 简洁的API、清晰的架构

### 快速示例

```cpp
// 1. 定义业务组件
struct MyComponents : public framework::SharedComponents {
    std::shared_ptr<MyProcessor> processor;
};

// 2. 实现阶段执行器
class MyStageExecutor : public framework::StageExecutor {
    bool Execute(framework::TaskContextPtr context) override {
        // 业务逻辑
        return true;
    }
    bool ValidateInput(framework::TaskContextPtr context) override {
        return true;
    }
};

// 3. 执行任务
auto executor = framework::CreateTaskExecutor(components);
executor->RegisterStageExecutor(StageType::STAGE_1, 
                               std::make_shared<MyStageExecutor>());
auto result = executor->ExecuteTask(context);
```

## 编译运行

```bash
cd framework
mkdir build && cd build
cmake ..
make

# 运行示例
./sync_example      # 同步示例
./async_example     # 异步流水线示例
```

## 项目结构

```
framework/
├── include/          # 框架头文件
├── src/              # 框架实现
├── example/          # 示例代码
├── CMakeLists.txt    # 构建配置
└── docs/             # 文档
```

## 适用场景

- 🎬 视频/图像处理流水线
- 📊 数据分析与ETL流程
- 🤖 AI模型推理流程
- 📄 文档处理与转换
- 🔄 任何多阶段任务

## 为什么选择这个框架？

### vs 原业务代码

| 维度 | 原代码 | 本框架 |
|-----|-------|--------|
| 耦合度 | 高 | 低 |
| 可扩展性 | 困难 | 容易 |
| 复用性 | 不可复用 | 高度复用 |
| 阶段数 | 固定 | 任意 |

### vs 其他框架

- **简单易用** - 不需要学习复杂的DSL或配置
- **轻量级** - 纯C++14，无外部依赖
- **灵活** - 支持任意阶段组合
- **高性能** - 流水线并行执行

## 文档

- [README.md](README.md) - 完整功能文档
- [QUICKSTART.md](QUICKSTART.md) - 快速开始指南
- [ARCHITECTURE_COMPARISON.md](ARCHITECTURE_COMPARISON.md) - 架构对比
- [SUMMARY.md](SUMMARY.md) - 项目总结

## 示例

查看 `example/` 目录：
- `sync_example.cpp` - 同步执行示例
- `async_example.cpp` - 异步流水线示例
- `example_business.hpp` - 示例业务实现

## 贡献

欢迎提交 Issue 和 Pull Request！

## License

教育和学习用途

## 联系方式

有问题？提交 Issue 或查看文档。

---

**设计理念**：将复杂的业务流程抽象为简单的"阶段"概念，每个阶段都是独立的处理单元。框架负责调度和执行，业务只需关注每个阶段的具体逻辑。这种设计使得代码高度模块化、可测试、可维护。
