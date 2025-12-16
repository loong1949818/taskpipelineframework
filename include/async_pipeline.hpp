#pragma once

#include "task_framework.hpp"
#include <queue>
#include <thread>
#include <condition_variable>
#include <future>

namespace framework {
namespace async {

//============================================================================
// 优先级任务包装
//============================================================================

enum class TaskPriority : uint8_t { LOW = 0, NORMAL = 1, HIGH = 2, URGENT = 3 };

template <typename T>
struct PriorityTask {
    T task;
    TaskPriority priority{TaskPriority::NORMAL};
    std::chrono::steady_clock::time_point submit_time;

    PriorityTask(const T& t, TaskPriority p = TaskPriority::NORMAL)
        : task(t), priority(p), submit_time(std::chrono::steady_clock::now()) {}

    // 比较操作符：优先级高的先执行
    bool operator<(const PriorityTask<T>& other) const {
        if (priority != other.priority) {
            return priority < other.priority;  // priority_queue是大顶堆
        }
        return submit_time > other.submit_time;  // 时间早的先执行
    }
};

//============================================================================
// 线程安全优先级队列
//============================================================================

template <typename T>
class ThreadSafeQueue {
 public:
    ThreadSafeQueue(size_t max_size = 1000)
        : max_size_(max_size), stopped_(false) {}

    ~ThreadSafeQueue() { Stop(); }

    bool Push(
        const T& item,
        TaskPriority priority = TaskPriority::NORMAL,
        std::chrono::milliseconds timeout = std::chrono::milliseconds::zero()) {
        std::unique_lock<std::mutex> lock(mutex_);

        if (stopped_) return false;

        if (timeout.count() > 0) {
            bool success = not_full_cv_.wait_for(lock, timeout, [this]() {
                return priority_queue_.size() < max_size_ || stopped_;
            });
            if (!success || stopped_) return false;
        } else {
            not_full_cv_.wait(lock, [this]() {
                return priority_queue_.size() < max_size_ || stopped_;
            });
            if (stopped_) return false;
        }

        priority_queue_.emplace(item, priority);
        not_empty_cv_.notify_one();
        return true;
    }

    bool Pop(
        T& item,
        std::chrono::milliseconds timeout = std::chrono::milliseconds::zero()) {
        std::unique_lock<std::mutex> lock(mutex_);

        if (timeout.count() > 0) {
            bool success = not_empty_cv_.wait_for(lock, timeout, [this]() {
                return !priority_queue_.empty() || stopped_;
            });
            if (!success || (stopped_ && priority_queue_.empty())) return false;
        } else {
            not_empty_cv_.wait(lock, [this]() {
                return !priority_queue_.empty() || stopped_;
            });
            if (stopped_ && priority_queue_.empty()) return false;
        }

        item = priority_queue_.top().task;
        priority_queue_.pop();
        not_full_cv_.notify_one();
        return true;
    }

    size_t Size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return priority_queue_.size();
    }

    bool Empty() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return priority_queue_.empty();
    }

    void Stop() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopped_ = true;
        }
        not_empty_cv_.notify_all();
        not_full_cv_.notify_all();
    }

    void Clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        std::priority_queue<PriorityTask<T>> empty;
        priority_queue_.swap(empty);
        not_full_cv_.notify_all();
    }

 private:
    mutable std::mutex mutex_;
    std::condition_variable not_empty_cv_;
    std::condition_variable not_full_cv_;
    std::priority_queue<PriorityTask<T>> priority_queue_;
    size_t max_size_;
    std::atomic<bool> stopped_;
};

//============================================================================
// 流水线任务包装
//============================================================================

struct PipelineTask {
    TaskContextPtr context;
    std::shared_ptr<std::promise<TaskResultPtr>> result_promise;

    // 时间跟踪
    std::chrono::steady_clock::time_point submit_time;
    std::chrono::steady_clock::time_point start_time;
    std::chrono::steady_clock::time_point end_time;

    // 各阶段时间跟踪（动态）
    std::unordered_map<StageType, std::chrono::steady_clock::time_point>
        stage_start_times;
    std::unordered_map<StageType, std::chrono::steady_clock::time_point>
        stage_end_times;

    PipelineTask(TaskContextPtr ctx)
        : context(ctx),
          result_promise(std::make_shared<std::promise<TaskResultPtr>>()),
          submit_time(std::chrono::steady_clock::now()) {}

    std::future<TaskResultPtr> GetFuture() {
        return result_promise->get_future();
    }

    void SetResult(TaskResultPtr result) {
        try {
            result_promise->set_value(result);
        } catch (...) {
            // Promise已经被设置，忽略异常
        }
    }

    void SetException(const std::exception& e) {
        try {
            result_promise->set_exception(std::make_exception_ptr(e));
        } catch (...) {
            // Promise已经被设置，忽略异常
        }
    }

    // 记录阶段开始时间
    void RecordStageStart(StageType stage) {
        stage_start_times[stage] = std::chrono::steady_clock::now();
    }

    // 记录阶段结束时间
    void RecordStageEnd(StageType stage) {
        stage_end_times[stage] = std::chrono::steady_clock::now();
    }

    // 获取阶段执行时间
    std::chrono::milliseconds GetStageDuration(StageType stage) const {
        auto start_it = stage_start_times.find(stage);
        auto end_it = stage_end_times.find(stage);

        if (start_it != stage_start_times.end() &&
            end_it != stage_end_times.end()) {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                end_it->second - start_it->second);
        }
        return std::chrono::milliseconds(0);
    }

    // 获取总执行时间
    std::chrono::milliseconds GetTotalDuration() const {
        if (start_time.time_since_epoch().count() == 0 ||
            end_time.time_since_epoch().count() == 0) {
            return std::chrono::milliseconds(0);
        }
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            end_time - start_time);
    }
};

using PipelineTaskPtr = std::shared_ptr<PipelineTask>;

//============================================================================
// 流水线配置
//============================================================================

struct PipelineConfig {
    // 各阶段工作线程数（可动态配置）
    std::unordered_map<StageType, size_t> stage_workers;

    // 默认工作线程数
    size_t default_workers{2};

    // 批处理配置
    size_t default_batch_size{1};
    std::unordered_map<StageType, size_t> stage_batch_sizes;

    // 队列大小配置
    size_t input_queue_size{100};
    std::unordered_map<StageType, size_t> stage_queue_sizes;
    size_t default_stage_queue_size{10};

    // 超时配置
    std::chrono::milliseconds queue_timeout{std::chrono::minutes(10)};
    std::chrono::milliseconds task_timeout{std::chrono::minutes(30)};

    // 统计开关
    bool enable_statistics{true};

    // 清理配置
    bool enable_cleanup{true};
    std::chrono::milliseconds cleanup_interval{std::chrono::seconds(60)};
    std::chrono::milliseconds task_max_age{std::chrono::hours(1)};
    size_t max_completed_tasks{1000};

    // 自动扩缩容配置
    bool enable_auto_scaling{false};
    std::chrono::milliseconds scaling_interval{std::chrono::seconds(5)};
    
    // 扩缩容阈值
    float scale_up_queue_ratio{0.7f};   // 队列使用率超过70%扩容
    float scale_down_queue_ratio{0.2f}; // 队列使用率低于20%缩容
    
    // 资源利用率回调（返回 0.0-1.0，如果未设置则忽略）
    std::function<float()> cpu_usage_callback;
    std::function<float()> gpu_usage_callback;
    float scale_up_cpu_threshold{0.8f}; // CPU > 80% 且队列满时可能不扩容（防止过载）
    float scale_up_gpu_threshold{0.8f}; // GPU > 80% 且队列满时可能不扩容（防止过载）
    
    // 阶段线程限制
    std::unordered_map<StageType, size_t> min_stage_workers;
    std::unordered_map<StageType, size_t> max_stage_workers;
    size_t default_min_workers{1};
    size_t default_max_workers{8};

    // 获取阶段最小/最大线程数
    size_t GetStageMinWorkers(StageType stage) const {
        auto it = min_stage_workers.find(stage);
        return (it != min_stage_workers.end()) ? it->second : default_min_workers;
    }
    
    size_t GetStageMaxWorkers(StageType stage) const {
        auto it = max_stage_workers.find(stage);
        return (it != max_stage_workers.end()) ? it->second : default_max_workers;
    }

    // 设置阶段最小/最大线程数
    void SetStageWorkerLimits(StageType stage, size_t min, size_t max) {
        min_stage_workers[stage] = min;
        max_stage_workers[stage] = max;
    }

    // 获取阶段工作线程数
    size_t GetStageWorkers(StageType stage) const {
        auto it = stage_workers.find(stage);
        return (it != stage_workers.end()) ? it->second : default_workers;
    }

    // 获取阶段批处理大小
    size_t GetStageBatchSize(StageType stage) const {
        auto it = stage_batch_sizes.find(stage);
        return (it != stage_batch_sizes.end()) ? it->second : default_batch_size;
    }

    // 获取阶段队列大小
    size_t GetStageQueueSize(StageType stage) const {
        auto it = stage_queue_sizes.find(stage);
        return (it != stage_queue_sizes.end()) ? it->second
                                               : default_stage_queue_size;
    }

    // 设置阶段工作线程数
    void SetStageWorkers(StageType stage, size_t workers) {
        stage_workers[stage] = workers;
    }

    // 设置阶段批处理大小
    void SetStageBatchSize(StageType stage, size_t size) {
        stage_batch_sizes[stage] = size;
    }

    // 设置阶段队列大小
    void SetStageQueueSize(StageType stage, size_t size) {
        stage_queue_sizes[stage] = size;
    }
};

//============================================================================
// 流水线统计信息
//============================================================================

struct PipelineStats {
    uint64_t total_submitted{0};
    uint64_t total_completed{0};
    uint64_t total_failed{0};

    // 按阶段统计
    std::unordered_map<StageType, uint64_t> stage_executed;
    std::unordered_map<StageType, uint64_t> stage_failed;
};

struct PipelineStatsAtomic {
    std::atomic<uint64_t> total_submitted{0};
    std::atomic<uint64_t> total_completed{0};
    std::atomic<uint64_t> total_failed{0};

    // 按阶段统计
    std::unordered_map<StageType, std::atomic<uint64_t>> stage_executed;
    std::unordered_map<StageType, std::atomic<uint64_t>> stage_failed;

    void Reset() {
        total_submitted.store(0);
        total_completed.store(0);
        total_failed.store(0);
        for (auto& pair : stage_executed) {
            pair.second.store(0);
        }
        for (auto& pair : stage_failed) {
            pair.second.store(0);
        }
    }

    PipelineStats Snapshot() const {
        PipelineStats s;
        s.total_submitted = total_submitted.load();
        s.total_completed = total_completed.load();
        s.total_failed = total_failed.load();
        for (const auto& pair : stage_executed) {
            s.stage_executed[pair.first] = pair.second.load();
        }
        for (const auto& pair : stage_failed) {
            s.stage_failed[pair.first] = pair.second.load();
        }
        return s;
    }
};

//============================================================================
// 异步流水线执行器
//============================================================================

class AsyncPipelineExecutor {
 public:
    AsyncPipelineExecutor(SharedComponentsPtr components,
                          const PipelineConfig& config);
    virtual ~AsyncPipelineExecutor();

    // 禁用拷贝
    AsyncPipelineExecutor(const AsyncPipelineExecutor&) = delete;
    AsyncPipelineExecutor& operator=(const AsyncPipelineExecutor&) = delete;

    // 初始化（注册阶段执行器）
    virtual bool Init(TaskExecutorPtr task_executor,
                      const std::vector<StageType>& pipeline_stages);

    // 启动流水线
    virtual bool Start();

    // 停止流水线
    virtual void Stop();

    // 提交任务
    virtual std::future<TaskResultPtr> SubmitTask(
        TaskInputPtr input, TaskPriority priority = TaskPriority::NORMAL);

    // 同步执行任务（等待结果）
    virtual TaskResultPtr SubmitTaskSync(
        TaskInputPtr input,
        std::chrono::milliseconds timeout = std::chrono::minutes(5));

    // 任务管理
    bool CancelTask(const std::string& task_id);
    TaskStatus GetTaskStatus(const std::string& task_id) const;
    TaskResultPtr GetTaskResult(const std::string& task_id) const;
    size_t GetActiveTaskCount() const;
    std::vector<std::string> GetAllTaskIds() const;

    // 等待任务完成
    bool WaitForTask(
        const std::string& task_id,
        std::chrono::milliseconds timeout = std::chrono::minutes(5));
    bool WaitForAllTasks(
        std::chrono::milliseconds timeout = std::chrono::minutes(10));

    // 清理
    size_t CleanupCompletedTasks();
    size_t CleanupExpiredTasks(std::chrono::milliseconds max_age);

    // 统计信息
    PipelineStats GetStatistics() const { return stats_.Snapshot(); }
    std::string GetStatisticsString() const;
    void ResetStatistics() { stats_.Reset(); }

    // 状态检查
    bool IsRunning() const { return running_.load(); }
    bool IsInitialized() const {
        return components_ && task_executor_ && !pipeline_stages_.empty();
    }

    // 配置
    const PipelineConfig& GetConfig() const { return config_; }

 protected:
    // 工作线程函数
    virtual void TaskDistributor();
    virtual void StageWorker(StageType stage, int worker_id, std::shared_ptr<std::atomic<bool>> stop_flag);
    virtual void TaskCleanupWorker();
    virtual void AutoScalingWorker();

    // 辅助方法
    void CreateWorkerThreads();
    void StopWorkerThreads();
    void AddStageWorker(StageType stage);
    void RemoveStageWorker(StageType stage);
    void SetupTaskCallbacks(TaskContextPtr context,
                            PipelineTaskPtr pipeline_task);

 protected:
    // 组件和配置
    SharedComponentsPtr components_;
    TaskExecutorPtr task_executor_;
    PipelineConfig config_;
    std::vector<StageType> pipeline_stages_;

    // 队列（动态）
    ThreadSafeQueue<PipelineTaskPtr> input_queue_;
    std::unordered_map<StageType,
                       std::unique_ptr<ThreadSafeQueue<PipelineTaskPtr>>>
        stage_queues_;

    // 线程管理
    struct WorkerInfo {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> stop_flag;
        int id;
    };

    std::thread distributor_thread_;
    std::unordered_map<StageType, std::vector<std::shared_ptr<WorkerInfo>>> stage_workers_;
    std::thread cleanup_thread_;
    std::thread scaling_thread_;

    // 运行状态
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> cleanup_running_{false};
    std::atomic<bool> scaling_running_{false};
    
    // 线程管理互斥锁
    mutable std::mutex workers_mutex_;

    // 任务管理
    mutable std::mutex tasks_mutex_;
    std::unordered_map<std::string, PipelineTaskPtr> active_tasks_;
    std::unordered_map<std::string, TaskResultPtr> completed_results_;
    std::condition_variable task_completion_cv_;
    std::condition_variable cleanup_cv_;

    // 统计信息
    PipelineStatsAtomic stats_;
};

using AsyncPipelineExecutorPtr = std::unique_ptr<AsyncPipelineExecutor>;

//============================================================================
// 便利函数
//============================================================================

// 创建异步流水线执行器
AsyncPipelineExecutorPtr CreateAsyncPipelineExecutor(
    SharedComponentsPtr components,
    TaskExecutorPtr task_executor,
    const std::vector<StageType>& pipeline_stages,
    const PipelineConfig& config = PipelineConfig{});

}  // namespace async
}  // namespace framework
