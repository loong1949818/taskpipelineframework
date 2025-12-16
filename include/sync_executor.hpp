#pragma once

#include "task_framework.hpp"
#include <memory>

namespace framework {
namespace sync {

//============================================================================
// 同步任务执行器
//============================================================================

class SyncTaskExecutor {
 public:
    SyncTaskExecutor() = default;
    virtual ~SyncTaskExecutor() = default;

    // 禁用拷贝构造和赋值
    SyncTaskExecutor(const SyncTaskExecutor&) = delete;
    SyncTaskExecutor& operator=(const SyncTaskExecutor&) = delete;

    // 初始化（由子类实现具体业务组件的初始化）
    virtual bool Init(SharedComponentsPtr components);

    // 同步执行任务
    virtual TaskResultPtr ExecuteTask(TaskInputPtr input);

    // 同步执行任务（自定义阶段顺序）
    virtual TaskResultPtr ExecuteTask(TaskInputPtr input,
                                      const std::vector<StageType>& stages);

    // 关闭
    virtual void Shutdown();

    // 检查是否已初始化
    bool IsInitialized() const {
        return components_ && components_->IsValid() && task_executor_;
    }

    // 获取任务执行器
    TaskExecutorPtr GetTaskExecutor() const { return task_executor_; }

    // 获取组件
    SharedComponentsPtr GetComponents() const { return components_; }

    // 获取设备ID
    int GetDeviceID() const {
        return components_ ? components_->device_id : -1;
    }

 protected:
    // 设置默认回调函数
    virtual void SetupDefaultCallbacks(TaskContextPtr context);

 protected:
    // 共享组件
    SharedComponentsPtr components_;

    // 任务执行器
    TaskExecutorPtr task_executor_;

    // 任务计数器
    std::atomic<uint64_t> task_counter_{0};
};

using SyncTaskExecutorPtr = std::unique_ptr<SyncTaskExecutor>;

//============================================================================
// 便利函数
//============================================================================

// 创建同步任务执行器
SyncTaskExecutorPtr CreateSyncTaskExecutor(SharedComponentsPtr components);

}  // namespace sync
}  // namespace framework
