#include "async_pipeline.hpp"
#include <iostream>
#include <sstream>

namespace framework {
namespace async {

//============================================================================
// AsyncPipelineExecutor 实现
//============================================================================

AsyncPipelineExecutor::AsyncPipelineExecutor(SharedComponentsPtr components,
                                             const PipelineConfig& config)
    : components_(components),
      config_(config),
      input_queue_(config.input_queue_size) {
    if (!components_ || !components_->IsValid()) {
        throw std::invalid_argument("Invalid components provided");
    }

    std::cout << "AsyncPipelineExecutor constructed" << std::endl;
}

AsyncPipelineExecutor::~AsyncPipelineExecutor() {
    std::cout << "AsyncPipelineExecutor destructor called" << std::endl;
    Stop();
}

bool AsyncPipelineExecutor::Init(
    TaskExecutorPtr task_executor,
    const std::vector<StageType>& pipeline_stages) {
    std::cout << "Initializing AsyncPipelineExecutor..." << std::endl;

    if (!components_ || !components_->IsValid()) {
        std::cerr << "Invalid components" << std::endl;
        return false;
    }

    if (!task_executor) {
        std::cerr << "Invalid task executor" << std::endl;
        return false;
    }

    if (pipeline_stages.empty()) {
        std::cerr << "No pipeline stages provided" << std::endl;
        return false;
    }

    task_executor_ = task_executor;
    pipeline_stages_ = pipeline_stages;

    // 创建各阶段队列
    for (StageType stage : pipeline_stages_) {
        size_t queue_size = config_.GetStageQueueSize(stage);
        stage_queues_[stage] =
            std::make_unique<ThreadSafeQueue<PipelineTaskPtr>>(queue_size);
    }

    std::cout << "AsyncPipelineExecutor initialized with "
              << pipeline_stages_.size() << " stages" << std::endl;
    return true;
}

bool AsyncPipelineExecutor::Start() {
    if (running_.load()) {
        std::cout << "AsyncPipelineExecutor already running" << std::endl;
        return true;
    }

    std::cout << "Starting AsyncPipelineExecutor..." << std::endl;

    try {
        running_ = true;
        stop_requested_ = false;

        // 启动任务分发线程
        distributor_thread_ =
            std::thread(&AsyncPipelineExecutor::TaskDistributor, this);

        // 创建工作线程
        CreateWorkerThreads();

        // 启动清理线程
        if (config_.enable_cleanup) {
            cleanup_running_ = true;
            cleanup_thread_ =
                std::thread(&AsyncPipelineExecutor::TaskCleanupWorker, this);
        }

        // 启动自动扩缩容线程
        if (config_.enable_auto_scaling) {
            scaling_running_ = true;
            scaling_thread_ =
                std::thread(&AsyncPipelineExecutor::AutoScalingWorker, this);
        }

        std::cout << "AsyncPipelineExecutor started successfully" << std::endl;
        return true;

    } catch (const std::exception& e) {
        std::cerr << "Failed to start AsyncPipelineExecutor: " << e.what()
                  << std::endl;
        running_ = false;
        return false;
    }
}

void AsyncPipelineExecutor::Stop() {
    if (!running_.load()) {
        return;
    }

    std::cout << "Stopping AsyncPipelineExecutor..." << std::endl;

    stop_requested_ = true;
    running_ = false;

    // 停止所有队列
    input_queue_.Stop();
    for (auto& pair : stage_queues_) {
        pair.second->Stop();
    }

    // 停止清理线程
    cleanup_running_ = false;
    cleanup_cv_.notify_all();
    if (cleanup_thread_.joinable()) {
        cleanup_thread_.join();
    }

    // 停止工作线程
    StopWorkerThreads();

    std::cout << "AsyncPipelineExecutor stopped" << std::endl;
}

std::future<TaskResultPtr> AsyncPipelineExecutor::SubmitTask(
    TaskInputPtr input, TaskPriority priority) {
    if (!running_.load()) {
        std::cerr << "AsyncPipelineExecutor not running" << std::endl;
        std::promise<TaskResultPtr> promise;
        promise.set_value(nullptr);
        return promise.get_future();
    }

    if (!input) {
        std::cerr << "Input is null" << std::endl;
        std::promise<TaskResultPtr> promise;
        promise.set_value(nullptr);
        return promise.get_future();
    }

    // 生成任务ID
    std::string task_id = input->task_id;
    if (task_id.empty()) {
        task_id = GenerateTaskId();
        input->task_id = task_id;
    }

    // 创建任务上下文
    auto context =
        CreateTaskContext(task_id, input, components_, components_->device_id);
    if (!context) {
        std::cerr << "Failed to create task context" << std::endl;
        std::promise<TaskResultPtr> promise;
        promise.set_value(nullptr);
        return promise.get_future();
    }

    // 创建流水线任务
    auto pipeline_task = std::make_shared<PipelineTask>(context);

    // 设置回调
    SetupTaskCallbacks(context, pipeline_task);

    // 添加到活跃任务列表
    {
        std::lock_guard<std::mutex> lock(tasks_mutex_);
        active_tasks_[task_id] = pipeline_task;
    }

    // 提交到输入队列
    if (!input_queue_.Push(pipeline_task, priority, config_.queue_timeout)) {
        std::cerr << "Failed to push task to input queue" << std::endl;
        {
            std::lock_guard<std::mutex> lock(tasks_mutex_);
            active_tasks_.erase(task_id);
        }
        std::promise<TaskResultPtr> promise;
        promise.set_value(nullptr);
        return promise.get_future();
    }

    // 更新统计
    if (config_.enable_statistics) {
        stats_.total_submitted.fetch_add(1);
    }

    std::cout << "Task submitted: " << task_id << std::endl;

    return pipeline_task->GetFuture();
}

TaskResultPtr AsyncPipelineExecutor::SubmitTaskSync(
    TaskInputPtr input, std::chrono::milliseconds timeout) {
    auto future = SubmitTask(input);

    if (future.wait_for(timeout) == std::future_status::timeout) {
        std::cerr << "Task execution timeout" << std::endl;
        return nullptr;
    }

    return future.get();
}

bool AsyncPipelineExecutor::CancelTask(const std::string& task_id) {
    std::lock_guard<std::mutex> lock(tasks_mutex_);

    auto it = active_tasks_.find(task_id);
    if (it != active_tasks_.end()) {
        it->second->context->status.store(TaskStatus::CANCELLED);
        active_tasks_.erase(it);
        std::cout << "Task cancelled: " << task_id << std::endl;
        return true;
    }

    return false;
}

TaskStatus AsyncPipelineExecutor::GetTaskStatus(
    const std::string& task_id) const {
    std::lock_guard<std::mutex> lock(tasks_mutex_);

    auto it = active_tasks_.find(task_id);
    if (it != active_tasks_.end()) {
        return it->second->context->status.load();
    }

    auto result_it = completed_results_.find(task_id);
    if (result_it != completed_results_.end()) {
        return result_it->second->status;
    }

    return TaskStatus::FAILED;
}

TaskResultPtr AsyncPipelineExecutor::GetTaskResult(
    const std::string& task_id) const {
    std::lock_guard<std::mutex> lock(tasks_mutex_);

    auto it = completed_results_.find(task_id);
    if (it != completed_results_.end()) {
        return it->second;
    }

    return nullptr;
}

size_t AsyncPipelineExecutor::GetActiveTaskCount() const {
    std::lock_guard<std::mutex> lock(tasks_mutex_);
    return active_tasks_.size();
}

std::vector<std::string> AsyncPipelineExecutor::GetAllTaskIds() const {
    std::lock_guard<std::mutex> lock(tasks_mutex_);

    std::vector<std::string> task_ids;
    task_ids.reserve(active_tasks_.size() + completed_results_.size());

    for (const auto& pair : active_tasks_) {
        task_ids.push_back(pair.first);
    }

    for (const auto& pair : completed_results_) {
        task_ids.push_back(pair.first);
    }

    return task_ids;
}

bool AsyncPipelineExecutor::WaitForTask(const std::string& task_id,
                                        std::chrono::milliseconds timeout) {
    auto deadline = std::chrono::steady_clock::now() + timeout;

    std::unique_lock<std::mutex> lock(tasks_mutex_);

    return task_completion_cv_.wait_until(lock, deadline, [this, &task_id]() {
        return completed_results_.find(task_id) != completed_results_.end();
    });
}

bool AsyncPipelineExecutor::WaitForAllTasks(std::chrono::milliseconds timeout) {
    auto deadline = std::chrono::steady_clock::now() + timeout;

    std::unique_lock<std::mutex> lock(tasks_mutex_);

    return task_completion_cv_.wait_until(
        lock, deadline, [this]() { return active_tasks_.empty(); });
}

size_t AsyncPipelineExecutor::CleanupCompletedTasks() {
    std::lock_guard<std::mutex> lock(tasks_mutex_);

    size_t count = completed_results_.size();
    completed_results_.clear();

    if (count > 0) {
        std::cout << "Cleaned up " << count << " completed tasks" << std::endl;
    }

    return count;
}

size_t AsyncPipelineExecutor::CleanupExpiredTasks(
    std::chrono::milliseconds max_age) {
    std::lock_guard<std::mutex> lock(tasks_mutex_);

    size_t cleaned_count = 0;

    // 清理过期的已完成任务
    auto result_it = completed_results_.begin();
    while (result_it != completed_results_.end()) {
        // 简单实现：清理所有已完成任务
        result_it = completed_results_.erase(result_it);
        cleaned_count++;
    }

    if (cleaned_count > 0) {
        std::cout << "Cleaned up " << cleaned_count << " expired tasks"
                  << std::endl;
    }

    return cleaned_count;
}

std::string AsyncPipelineExecutor::GetStatisticsString() const {
    std::ostringstream oss;
    oss << "Pipeline Statistics:\n";
    oss << "  Total Submitted: " << stats_.total_submitted.load() << "\n";
    oss << "  Total Completed: " << stats_.total_completed.load() << "\n";
    oss << "  Total Failed: " << stats_.total_failed.load() << "\n";
    oss << "  Active Tasks: " << GetActiveTaskCount() << "\n";
    return oss.str();
}

//============================================================================
// 工作线程实现
//============================================================================

void AsyncPipelineExecutor::TaskDistributor() {
    std::cout << "Task distributor thread started" << std::endl;

    while (!stop_requested_.load()) {
        PipelineTaskPtr task;
        if (!input_queue_.Pop(task, std::chrono::milliseconds(100))) {
            continue;
        }

        if (!task || !task->context) {
            continue;
        }

        // 标记任务开始
        task->start_time = std::chrono::steady_clock::now();
        task->context->status.store(TaskStatus::RUNNING);

        // 推送到第一个阶段队列
        if (!pipeline_stages_.empty()) {
            StageType first_stage = pipeline_stages_[0];
            auto& queue = stage_queues_[first_stage];

            if (!queue->Push(task, TaskPriority::NORMAL,
                             config_.queue_timeout)) {
                std::cerr << "Failed to push task to first stage queue"
                          << std::endl;

                // 创建失败结果
                auto result = std::make_shared<TaskResult>();
                result->task_id = task->context->task_id;
                result->status = TaskStatus::FAILED;
                result->error_message = "Failed to enter pipeline";

                task->SetResult(result);

                {
                    std::lock_guard<std::mutex> lock(tasks_mutex_);
                    active_tasks_.erase(task->context->task_id);
                }
            }
        }
    }

    std::cout << "Task distributor thread stopped" << std::endl;
}

void AsyncPipelineExecutor::StageWorker(StageType stage, int worker_id, std::shared_ptr<std::atomic<bool>> stop_flag) {
    std::cout << "Stage " << static_cast<int>(stage) << " worker " << worker_id
              << " started" << std::endl;

    auto& queue = stage_queues_[stage];
    size_t batch_size = config_.GetStageBatchSize(stage);

    // 找到当前阶段在流水线中的位置
    auto stage_it =
        std::find(pipeline_stages_.begin(), pipeline_stages_.end(), stage);
    bool is_last_stage = (stage_it != pipeline_stages_.end() &&
                          (stage_it + 1) == pipeline_stages_.end());

    while (!stop_requested_.load() && (stop_flag == nullptr || !stop_flag->load())) {
        std::vector<PipelineTaskPtr> batch_tasks;
        std::vector<TaskContextPtr> batch_contexts;
        batch_tasks.reserve(batch_size);
        batch_contexts.reserve(batch_size);

        // 1. 获取第一个任务（阻塞等待）
        PipelineTaskPtr first_task;
        if (!queue->Pop(first_task, std::chrono::milliseconds(100))) {
            continue;
        }

        if (first_task && first_task->context) {
            batch_tasks.push_back(first_task);
            batch_contexts.push_back(first_task->context);
        }

        // 2. 尝试获取更多任务以填充批次（非阻塞或短超时）
        while (batch_tasks.size() < batch_size) {
            PipelineTaskPtr next_task;
            // 使用0超时进行非阻塞尝试
            if (queue->Pop(next_task, std::chrono::milliseconds(0))) {
                if (next_task && next_task->context) {
                    batch_tasks.push_back(next_task);
                    batch_contexts.push_back(next_task->context);
                }
            } else {
                break;  // 队列为空，停止填充
            }
        }

        if (batch_tasks.empty()) continue;

        // 3. 记录开始时间
        for (auto& task : batch_tasks) {
            task->RecordStageStart(stage);
        }

        // 4. 批量执行
        std::vector<bool> results =
            task_executor_->ExecuteBatchStage(batch_contexts, stage);

        // 5. 记录结束时间并处理结果
        for (size_t i = 0; i < batch_tasks.size(); ++i) {
            auto& task = batch_tasks[i];
            bool success = (i < results.size()) ? results[i] : false;
            std::string task_id = task->context->task_id;

            task->RecordStageEnd(stage);

            // 更新统计
            if (config_.enable_statistics) {
                stats_.stage_executed[stage].fetch_add(1);
                if (!success) {
                    stats_.stage_failed[stage].fetch_add(1);
                }
            }

            if (!success) {
                std::cerr << "Stage " << static_cast<int>(stage)
                          << " execution failed for task " << task_id
                          << std::endl;

                // 创建失败结果
                auto result = std::make_shared<TaskResult>();
                result->task_id = task_id;
                result->status = TaskStatus::FAILED;
                result->error_message = "Stage execution failed";
                result->SetEndTime();

                task->end_time = std::chrono::steady_clock::now();
                task->SetResult(result);

                // 移除活跃任务，添加到完成列表
                {
                    std::lock_guard<std::mutex> lock(tasks_mutex_);
                    active_tasks_.erase(task_id);
                    completed_results_[task_id] = result;
                }

                task_completion_cv_.notify_all();

                if (config_.enable_statistics) {
                    stats_.total_failed.fetch_add(1);
                }
                continue;
            }

            // 如果是最后一个阶段，完成任务
            if (is_last_stage) {
                task->end_time = std::chrono::steady_clock::now();

                // 创建成功结果
                auto result = std::make_shared<TaskResult>();
                result->task_id = task_id;
                result->status = TaskStatus::SUCCESS;
                result->SetEndTime();

                task->SetResult(result);

                // 移除活跃任务，添加到完成列表
                {
                    std::lock_guard<std::mutex> lock(tasks_mutex_);
                    active_tasks_.erase(task_id);
                    completed_results_[task_id] = result;
                }

                task_completion_cv_.notify_all();

                if (config_.enable_statistics) {
                    stats_.total_completed.fetch_add(1);
                }

                std::cout << "Task " << task_id << " completed successfully"
                          << std::endl;
            } else {
                // 推送到下一个阶段
                auto next_stage_it = stage_it + 1;
                if (next_stage_it != pipeline_stages_.end()) {
                    StageType next_stage = *next_stage_it;
                    auto& next_queue = stage_queues_[next_stage];

                    if (!next_queue->Push(task, TaskPriority::NORMAL,
                                          config_.queue_timeout)) {
                        std::cerr << "Failed to push task to next stage queue"
                                  << std::endl;

                        // 创建失败结果
                        auto result = std::make_shared<TaskResult>();
                        result->task_id = task_id;
                        result->status = TaskStatus::FAILED;
                        result->error_message = "Failed to move to next stage";

                        task->SetResult(result);

                        {
                            std::lock_guard<std::mutex> lock(tasks_mutex_);
                            active_tasks_.erase(task_id);
                        }
                    }
                }
            }
        }
    }

    std::cout << "Stage " << static_cast<int>(stage) << " worker " << worker_id
              << " stopped" << std::endl;
}

void AsyncPipelineExecutor::TaskCleanupWorker() {
    std::cout << "Task cleanup worker started" << std::endl;

    while (cleanup_running_.load()) {
        std::unique_lock<std::mutex> lock(tasks_mutex_);
        cleanup_cv_.wait_for(lock, config_.cleanup_interval,
                             [this]() { return !cleanup_running_.load(); });

        if (!cleanup_running_.load()) {
            break;
        }

        lock.unlock();

        // 清理过期任务
        if (config_.enable_cleanup) {
            CleanupExpiredTasks(config_.task_max_age);
        }
    }

    std::cout << "Task cleanup worker stopped" << std::endl;
}

void AsyncPipelineExecutor::CreateWorkerThreads() {
    std::lock_guard<std::mutex> lock(workers_mutex_);
    // 为每个阶段创建工作线程
    for (StageType stage : pipeline_stages_) {
        size_t num_workers = config_.GetStageWorkers(stage);
        
        // 确保不超过最大限制
        size_t max_workers = config_.GetStageMaxWorkers(stage);
        if (num_workers > max_workers) num_workers = max_workers;

        auto& workers = stage_workers_[stage];
        for (size_t i = 0; i < num_workers; ++i) {
            auto worker_info = std::make_shared<WorkerInfo>();
            worker_info->id = i;
            worker_info->stop_flag = std::make_shared<std::atomic<bool>>(false);
            worker_info->thread = std::thread(&AsyncPipelineExecutor::StageWorker, this,
                                 stage, i, worker_info->stop_flag);
            workers.push_back(worker_info);
        }

        std::cout << "Created " << num_workers << " workers for stage "
                  << static_cast<int>(stage) << std::endl;
    }
}

void AsyncPipelineExecutor::StopWorkerThreads() {
    // 停止自动扩缩容线程
    if (scaling_running_.load()) {
        scaling_running_ = false;
        if (scaling_thread_.joinable()) {
            scaling_thread_.join();
        }
    }

    // 等待分发线程
    if (distributor_thread_.joinable()) {
        distributor_thread_.join();
    }

    // 停止所有阶段工作线程
    {
        std::lock_guard<std::mutex> lock(workers_mutex_);
        for (auto& pair : stage_workers_) {
            for (auto& worker : pair.second) {
                if (worker->stop_flag) {
                    worker->stop_flag->store(true);
                }
            }
        }
    }

    // 等待所有阶段工作线程
    for (auto& pair : stage_workers_) {
        for (auto& worker : pair.second) {
            if (worker->thread.joinable()) {
                worker->thread.join();
            }
        }
    }
    stage_workers_.clear();

    std::cout << "All worker threads stopped" << std::endl;
}

void AsyncPipelineExecutor::AddStageWorker(StageType stage) {
    std::lock_guard<std::mutex> lock(workers_mutex_);
    auto& workers = stage_workers_[stage];
    
    // 查找下一个可用的 ID
    int next_id = 0;
    if (!workers.empty()) {
        next_id = workers.back()->id + 1;
    }

    auto worker_info = std::make_shared<WorkerInfo>();
    worker_info->id = next_id;
    worker_info->stop_flag = std::make_shared<std::atomic<bool>>(false);
    worker_info->thread = std::thread(&AsyncPipelineExecutor::StageWorker, this,
                            stage, next_id, worker_info->stop_flag);
    workers.push_back(worker_info);
    
    std::cout << "Scaled UP: Added worker " << next_id << " to stage " 
              << static_cast<int>(stage) << std::endl;
}

void AsyncPipelineExecutor::RemoveStageWorker(StageType stage) {
    std::shared_ptr<WorkerInfo> worker_to_remove;
    
    {
        std::lock_guard<std::mutex> lock(workers_mutex_);
        auto& workers = stage_workers_[stage];
        if (workers.empty()) return;

        worker_to_remove = workers.back();
        workers.pop_back();
    }

    if (worker_to_remove) {
        // 信号通知停止
        worker_to_remove->stop_flag->store(true);
        
        // 分离线程，让它自己结束（或者我们可以把它放到一个待回收列表里）
        // 这里为了简单起见，我们detach它，因为我们已经设置了stop_flag，它会在当前任务完成后退出
        if (worker_to_remove->thread.joinable()) {
            worker_to_remove->thread.detach();
        }
        
        std::cout << "Scaled DOWN: Removed worker " << worker_to_remove->id << " from stage " 
                  << static_cast<int>(stage) << std::endl;
    }
}

void AsyncPipelineExecutor::AutoScalingWorker() {
    std::cout << "Auto-scaling worker started" << std::endl;
    
    while (scaling_running_.load()) {
        std::this_thread::sleep_for(config_.scaling_interval);
        if (!scaling_running_.load()) break;

        // 获取资源利用率
        float cpu_usage = 0.0f;
        float gpu_usage = 0.0f;
        if (config_.cpu_usage_callback) cpu_usage = config_.cpu_usage_callback();
        if (config_.gpu_usage_callback) gpu_usage = config_.gpu_usage_callback();

        // 检查每个阶段
        for (StageType stage : pipeline_stages_) {
            auto& queue = stage_queues_[stage];
            size_t current_queue_size = queue->Size();
            size_t max_queue_size = config_.GetStageQueueSize(stage);
            
            float queue_ratio = 0.0f;
            if (max_queue_size > 0) {
                queue_ratio = static_cast<float>(current_queue_size) / max_queue_size;
            }

            size_t current_workers = 0;
            {
                std::lock_guard<std::mutex> lock(workers_mutex_);
                current_workers = stage_workers_[stage].size();
            }
            
            size_t min_workers = config_.GetStageMinWorkers(stage);
            size_t max_workers = config_.GetStageMaxWorkers(stage);

            // 扩容逻辑
            if (queue_ratio > config_.scale_up_queue_ratio && current_workers < max_workers) {
                // 如果 CPU/GPU 利用率过高，则暂缓扩容（防止系统过载）
                bool cpu_overload = (cpu_usage > config_.scale_up_cpu_threshold);
                bool gpu_overload = (gpu_usage > config_.scale_up_gpu_threshold);
                
                if (!cpu_overload && !gpu_overload) {
                    AddStageWorker(stage);
                } else {
                    std::cout << "Scaling skipped for stage " << static_cast<int>(stage) 
                              << ": System load high (CPU: " << cpu_usage 
                              << ", GPU: " << gpu_usage << ")" << std::endl;
                }
            }
            // 缩容逻辑
            else if (queue_ratio < config_.scale_down_queue_ratio && current_workers > min_workers) {
                RemoveStageWorker(stage);
            }
        }
    }
    std::cout << "Auto-scaling worker stopped" << std::endl;
}

void AsyncPipelineExecutor::SetupTaskCallbacks(TaskContextPtr context,
                                               PipelineTaskPtr pipeline_task) {
    // 进度回调
    context->progress_callback = [](const std::string& task_id,
                                    const std::string& stage_name,
                                    float progress) {
        std::cout << "[Progress] Task " << task_id << " - " << stage_name
                  << ": " << (progress * 100.0f) << "%" << std::endl;
    };

    // 错误回调
    context->error_callback = [](const std::string& task_id,
                                 const std::string& error) {
        std::cerr << "[Error] Task " << task_id << ": " << error << std::endl;
    };

    // 完成回调
    context->completion_callback = [](const std::string& task_id) {
        std::cout << "[Complete] Task " << task_id << std::endl;
    };
}

//============================================================================
// 便利函数实现
//============================================================================

AsyncPipelineExecutorPtr CreateAsyncPipelineExecutor(
    SharedComponentsPtr components,
    TaskExecutorPtr task_executor,
    const std::vector<StageType>& pipeline_stages,
    const PipelineConfig& config) {
    try {
        auto executor =
            std::make_unique<AsyncPipelineExecutor>(components, config);

        if (!executor->Init(task_executor, pipeline_stages)) {
            std::cerr << "Failed to initialize AsyncPipelineExecutor"
                      << std::endl;
            return nullptr;
        }

        if (!executor->Start()) {
            std::cerr << "Failed to start AsyncPipelineExecutor" << std::endl;
            return nullptr;
        }

        return executor;

    } catch (const std::exception& e) {
        std::cerr << "Exception creating AsyncPipelineExecutor: " << e.what()
                  << std::endl;
        return nullptr;
    }
}

}  // namespace async
}  // namespace framework
