#pragma once

#include <vector>
#include <string>
#include <tuple>
#include <fstream>
#include <sstream>
#include <thread>
#include <chrono>

namespace framework {
namespace monitor {

struct CpuStats {
    unsigned long long user;
    unsigned long long nice;
    unsigned long long system;
    unsigned long long idle;
    unsigned long long iowait;
    unsigned long long irq;
    unsigned long long softirq;
    unsigned long long steal;
    unsigned long long guest;
    unsigned long long guest_nice;

    unsigned long long Total() const {
        return user + nice + system + idle + iowait + irq + softirq + steal + guest + guest_nice;
    }

    unsigned long long Idle() const {
        return idle + iowait;
    }
};

struct GpuStats {
    unsigned int id;
    std::string name;
    unsigned int gpu_utilization;    // %
    unsigned int memory_utilization; // %
    unsigned long long memory_total; // Bytes
    unsigned long long memory_used;  // Bytes
    unsigned int temperature;        // Celsius
    unsigned int power_usage;        // milliwatts
    unsigned int power_limit;        // milliwatts
};

struct MemoryStats {
    unsigned long long total;     // Bytes
    unsigned long long free;      // Bytes
    unsigned long long available; // Bytes
    unsigned long long buffers;   // Bytes
    unsigned long long cached;    // Bytes
    unsigned long long swap_total;// Bytes
    unsigned long long swap_free; // Bytes

    unsigned long long Used() const {
        // MemAvailable is the most accurate metric for "available" memory on Linux
        // Used = Total - Available
        if (available > 0 && available <= total) {
            return total - available;
        }
        // Fallback: Used = Total - Free - Buffers - Cached
        return total - free - buffers - cached;
    }
    
    float UsageRatio() const {
        if (total == 0) return 0.0f;
        return static_cast<float>(Used()) / total;
    }
};

class SystemMonitor {
public:
    SystemMonitor();
    ~SystemMonitor();

    // 获取系统整体 CPU 利用率 (0.0 - 1.0)
    // 这是一个阻塞调用，会采样一段时间（默认 100ms）
    float GetCpuUsage(std::chrono::milliseconds sample_duration = std::chrono::milliseconds(100));

    // 获取每个核心的 CPU 利用率
    std::vector<float> GetPerCoreUsage(std::chrono::milliseconds sample_duration = std::chrono::milliseconds(100));

    // 获取系统负载 (1min, 5min, 15min)
    std::tuple<double, double, double> GetLoadAverage();

    // 获取系统内存状态
    MemoryStats GetMemoryUsage();

    // 获取 GPU 状态信息 (如果可用)
    // 优先使用 NVML 库，如果不可用则尝试使用 nvidia-smi 命令
    std::vector<GpuStats> GetGpuUsage();

private:
    std::vector<CpuStats> ReadCpuStats();
    float CalculateUsage(const CpuStats& prev, const CpuStats& curr);

    // GPU 获取实现
    std::vector<GpuStats> GetGpuUsageFromNvmlDynamic();
    std::vector<GpuStats> GetGpuUsageFromNvmlStatic();
    std::vector<GpuStats> GetGpuUsageFromNvidiaSmi();

    // NVML 动态加载相关
    void* nvml_lib_handle_{nullptr};
    bool nvml_dynamic_initialized_{false};
    bool nvml_static_initialized_{false};
    void InitNvmlDynamic();
    void InitNvmlStatic();
};

} // namespace monitor
} // namespace framework
