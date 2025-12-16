#pragma once

#include <any>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <optional>

namespace framework {

//============================================================================
// 状态枚举定义
//============================================================================

// 任务状态枚举
enum class TaskStatus : uint32_t {
    PENDING = 0,  // 等待开始执行
    CREATED,      // 已创建
    QUEUED,       // 已加入队列
    RUNNING,      // 运行中
    SUCCESS,      // 已完成
    FAILED,       // 失败
    CANCELLED,    // 已取消
    TIMEOUT       // 超时
};

// 阶段类型枚举（可扩展）
enum class StageType : uint32_t {
    NONE = 0,  // 无阶段（初始状态）
    STAGE_1,   // 阶段1
    STAGE_2,   // 阶段2
    STAGE_3,   // 阶段3
    // 可以根据业务需要添加更多阶段
    CUSTOM_STAGE_START = 100  // 自定义阶段起始编号
};

// 阶段状态枚举
enum class StageStatus : uint32_t {
    NOT_STARTED = 0,
    RUNNING,
    COMPLETED,
    FAILED,
    CANCELLED,
    TIMEOUT
};

//============================================================================
// 阶段执行结果
//============================================================================

struct StageResult {
    StageType stage_type;
    StageStatus status{StageStatus::NOT_STARTED};
    std::string error_message;
    std::chrono::steady_clock::time_point start_time;
    std::chrono::steady_clock::time_point end_time;

    // 阶段特定元数据
    std::unordered_map<std::string, std::any> metadata;

    // 计算执行时间
    std::chrono::milliseconds GetExecutionTime() const {
        if (end_time > start_time) {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                end_time - start_time);
        }
        return std::chrono::milliseconds::zero();
    }

    bool IsSuccess() const { return status == StageStatus::COMPLETED; }
    bool IsFinished() const {
        return status == StageStatus::COMPLETED ||
               status == StageStatus::FAILED ||
               status == StageStatus::CANCELLED ||
               status == StageStatus::TIMEOUT;
    }
};

using StageResultPtr = std::shared_ptr<StageResult>;

//============================================================================
// 任务输入输出定义（通用接口）
//============================================================================

// 任务输入基类
struct TaskInput {
    std::string task_id;
    std::unordered_map<std::string, std::any> data;  // 业务数据

    virtual ~TaskInput() = default;
};

using TaskInputPtr = std::shared_ptr<TaskInput>;

// 任务输出基类
struct TaskResult {
    std::string task_id;
    TaskStatus status{TaskStatus::PENDING};
    std::unordered_map<std::string, std::any> data;  // 业务结果数据
    std::string error_message;

    // 时间记录
    std::chrono::system_clock::time_point create_time;
    std::chrono::system_clock::time_point start_time;
    std::chrono::system_clock::time_point end_time;
    std::chrono::milliseconds total_time{0};

    TaskResult() { create_time = std::chrono::system_clock::now(); }

    void SetStartTime() { start_time = std::chrono::system_clock::now(); }

    void SetEndTime() {
        end_time = std::chrono::system_clock::now();
        if (start_time.time_since_epoch().count() > 0) {
            total_time = std::chrono::duration_cast<std::chrono::milliseconds>(
                end_time - start_time);
        }
    }

    virtual ~TaskResult() = default;
};

using TaskResultPtr = std::shared_ptr<TaskResult>;

//============================================================================
// 共享组件容器（业务相关组件的抽象）
//============================================================================

struct SharedComponents {
    std::unordered_map<std::string, std::any> components;  // 存储各种业务组件
    int device_id{0};

    // 添加组件
    template <typename T>
    void AddComponent(const std::string& name, std::shared_ptr<T> component) {
        components[name] = component;
    }

    // 获取组件
    template <typename T>
    std::shared_ptr<T> GetComponent(const std::string& name) const {
        auto it = components.find(name);
        if (it != components.end()) {
            try {
                return std::any_cast<std::shared_ptr<T>>(it->second);
            } catch (...) {
                return nullptr;
            }
        }
        return nullptr;
    }

    // 检查组件是否存在
    bool HasComponent(const std::string& name) const {
        return components.find(name) != components.end();
    }

    // 验证所有必需组件是否已初始化（可被子类重写）
    virtual bool IsValid() const { return !components.empty(); }

    virtual ~SharedComponents() = default;
};

using SharedComponentsPtr = std::shared_ptr<SharedComponents>;

//============================================================================
// 任务上下文 - 核心架构
//============================================================================

class TaskContext {
 public:
    // 基本信息
    std::string task_id;
    int device_id{0};
    std::chrono::steady_clock::time_point create_time;
    std::chrono::milliseconds timeout{std::chrono::minutes(10)};

    // 共享组件
    SharedComponentsPtr components;

    // 任务状态
    std::atomic<TaskStatus> status{TaskStatus::PENDING};

    // 当前执行阶段跟踪
    std::atomic<StageType> current_stage{StageType::NONE};

    // 输入数据
    TaskInputPtr input;

    // 各阶段结果存储（动态）
    std::unordered_map<StageType, StageResultPtr> stage_results;
    mutable std::mutex stage_results_mutex;

    // 各阶段的输入输出数据（业务数据存储）
    std::unordered_map<std::string, std::any> stage_data;
    mutable std::mutex stage_data_mutex;

    // 最终结果
    TaskResultPtr final_result;

    // 回调函数
    std::function<void(const std::string&, const std::string&, float)>
        progress_callback;
    std::function<void(const std::string&, const std::string&)> error_callback;
    std::function<void(const std::string&)> completion_callback;

    // 构造函数
    TaskContext(const std::string& id, int dev_id, SharedComponentsPtr comps)
        : task_id(id),
          device_id(dev_id),
          create_time(std::chrono::steady_clock::now()),
          components(comps) {}

    // 获取阶段结果
    StageResultPtr GetStageResult(StageType type) const {
        std::lock_guard<std::mutex> lock(stage_results_mutex);
        auto it = stage_results.find(type);
        return (it != stage_results.end()) ? it->second : nullptr;
    }

    // 设置阶段结果
    void SetStageResult(StageType type, StageResultPtr result) {
        std::lock_guard<std::mutex> lock(stage_results_mutex);
        stage_results[type] = result;
    }

    // 获取阶段数据
    template <typename T>
    std::shared_ptr<T> GetStageData(const std::string& key) const {
        std::lock_guard<std::mutex> lock(stage_data_mutex);
        auto it = stage_data.find(key);
        if (it != stage_data.end()) {
            try {
                return std::any_cast<std::shared_ptr<T>>(it->second);
            } catch (...) {
                return nullptr;
            }
        }
        return nullptr;
    }

    // 设置阶段数据
    template <typename T>
    void SetStageData(const std::string& key, std::shared_ptr<T> data) {
        std::lock_guard<std::mutex> lock(stage_data_mutex);
        stage_data[key] = data;
    }

    // 设置当前执行阶段
    void SetCurrentStage(StageType stage) { current_stage.store(stage); }

    // 检查是否可以执行某个阶段
    bool CanExecuteStage(StageType stage) const {
        // 基础实现：只检查状态
        return status.load() != TaskStatus::FAILED &&
               status.load() != TaskStatus::CANCELLED &&
               status.load() != TaskStatus::TIMEOUT;
    }

    // 检查是否超时
    bool IsTimeout() const {
        auto elapsed = std::chrono::steady_clock::now() - create_time;
        return elapsed > timeout;
    }

    // 报告进度
    void ReportProgress(const std::string& stage_name, float progress) {
        if (progress_callback) {
            progress_callback(task_id, stage_name, progress);
        }
    }

    // 报告错误
    void ReportError(const std::string& error) {
        if (error_callback) {
            error_callback(task_id, error);
        }
    }

    // 报告完成
    void ReportCompletion() {
        if (completion_callback) {
            completion_callback(task_id);
        }
    }

    // 验证上下文有效性
    bool IsValid() const {
        return !task_id.empty() && components && components->IsValid() && input;
    }

    virtual ~TaskContext() = default;
};

using TaskContextPtr = std::shared_ptr<TaskContext>;

//============================================================================
// 阶段执行器接口
//============================================================================

class StageExecutor {
 public:
    virtual ~StageExecutor() = default;

    // 执行阶段
    virtual bool Execute(TaskContextPtr context) = 0;

    // 批量执行阶段（返回每个任务的执行结果）
    virtual std::vector<bool> ExecuteBatch(const std::vector<TaskContextPtr>& contexts) {
        std::vector<bool> results;
        results.reserve(contexts.size());
        for (auto& context : contexts) {
            results.push_back(Execute(context));
        }
        return results;
    }

    // 验证输入
    virtual bool ValidateInput(TaskContextPtr context) = 0;

    // 阶段开始回调
    virtual void OnStageStart(TaskContextPtr context) {
        // 默认实现：记录日志或更新状态
    }

    // 阶段完成回调
    virtual void OnStageComplete(TaskContextPtr context,
                                 StageResultPtr result) {
        // 默认实现：记录日志或更新状态
    }

    // 报告错误
    void ReportError(TaskContextPtr context, const std::string& error) {
        if (context && context->error_callback) {
            context->error_callback(context->task_id, error);
        }
    }
};

using StageExecutorPtr = std::shared_ptr<StageExecutor>;

//============================================================================
// 阶段执行器管理器
//============================================================================

class StageExecutorRegistry {
 public:
    // 注册阶段执行器
    void RegisterExecutor(StageType stage, StageExecutorPtr executor) {
        std::lock_guard<std::mutex> lock(mutex_);
        executors_[stage] = executor;
    }

    // 获取阶段执行器
    StageExecutorPtr GetExecutor(StageType stage) const {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = executors_.find(stage);
        return (it != executors_.end()) ? it->second : nullptr;
    }

    // 检查是否有该阶段的执行器
    bool HasExecutor(StageType stage) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return executors_.find(stage) != executors_.end();
    }

    // 获取所有已注册的阶段
    std::vector<StageType> GetRegisteredStages() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<StageType> stages;
        for (const auto& pair : executors_) {
            stages.push_back(pair.first);
        }
        return stages;
    }

    // 验证所有执行器是否已注册
    bool IsValid() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return !executors_.empty();
    }

 private:
    mutable std::mutex mutex_;
    std::unordered_map<StageType, StageExecutorPtr> executors_;
};

//============================================================================
// 任务执行器
//============================================================================

class TaskExecutor {
 public:
    explicit TaskExecutor(SharedComponentsPtr components)
        : components_(components) {
        if (!components_ || !components_->IsValid()) {
            throw std::invalid_argument("Invalid shared components provided");
        }
    }

    virtual ~TaskExecutor() = default;

    // 注册阶段执行器
    void RegisterStageExecutor(StageType stage, StageExecutorPtr executor) {
        executors_.RegisterExecutor(stage, executor);
    }

    // 执行单个阶段
    virtual bool ExecuteStage(TaskContextPtr context, StageType stage);

    // 批量执行单个阶段
    virtual std::vector<bool> ExecuteBatchStage(const std::vector<TaskContextPtr>& contexts, StageType stage);

    // 执行完整任务（按阶段顺序执行）
    virtual TaskResultPtr ExecuteTask(TaskContextPtr context);

    // 执行完整任务（自定义阶段顺序）
    virtual TaskResultPtr ExecuteTask(TaskContextPtr context,
                                      const std::vector<StageType>& stages);

    // 获取组件
    SharedComponentsPtr GetComponents() const { return components_; }

    // 获取执行器注册表
    const StageExecutorRegistry& GetExecutorRegistry() const {
        return executors_;
    }

 protected:
    // 验证任务上下文
    bool ValidateTaskContext(TaskContextPtr context);

    // 创建失败结果
    TaskResultPtr CreateFailedResult(const std::string& task_id,
                                     const std::string& error = "");

    // 执行单个阶段（内部实现）
    bool ExecuteSingleStage(TaskContextPtr context, StageType stage);

 protected:
    SharedComponentsPtr components_;
    StageExecutorRegistry executors_;
};

using TaskExecutorPtr = std::shared_ptr<TaskExecutor>;

//============================================================================
// 便利函数
//============================================================================

// 生成唯一任务ID
std::string GenerateTaskId();

// 创建任务上下文
TaskContextPtr CreateTaskContext(const std::string& task_id,
                                 TaskInputPtr input,
                                 SharedComponentsPtr components,
                                 int device_id = 0);

// 创建任务执行器
TaskExecutorPtr CreateTaskExecutor(SharedComponentsPtr components);

}  // namespace framework
