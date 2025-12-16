#include "system_monitor.hpp"
#include <iostream>
#include <thread>
#include <iomanip>

using namespace framework::monitor;

int main() {
    SystemMonitor monitor;

    std::cout << "===========================================" << std::endl;
    std::cout << "      System Monitor Example               " << std::endl;
    std::cout << "===========================================" << std::endl;

    for (int i = 0; i < 5; ++i) {
        std::cout << "\n--- Sample " << i + 1 << " ---" << std::endl;

        // 1. 获取负载
        auto [load1, load5, load15] = monitor.GetLoadAverage();
        std::cout << "Load Average: " 
                  << load1 << " (1min), " 
                  << load5 << " (5min), " 
                  << load15 << " (15min)" << std::endl;

        // 2. 获取整体 CPU 利用率
        // 注意：这会阻塞 100ms 进行采样
        float total_usage = monitor.GetCpuUsage();
        std::cout << "Total CPU Usage: " << std::fixed << std::setprecision(2) 
                  << total_usage * 100.0f << "%" << std::endl;

        // 3. 获取每个核心的利用率
        // 注意：这也会阻塞 100ms 进行采样
        auto core_usages = monitor.GetPerCoreUsage();
        std::cout << "Per Core Usage:" << std::endl;
        for (size_t j = 0; j < core_usages.size(); ++j) {
            std::cout << "  Core " << j << ": " 
                      << core_usages[j] * 100.0f << "%" << std::endl;
        }

        // 4. 获取 GPU 状态
        auto gpu_stats = monitor.GetGpuUsage();
        if (gpu_stats.empty()) {
            std::cout << "GPU: Not available or no NVIDIA GPU found." << std::endl;
        } else {
            std::cout << "GPU Status:" << std::endl;
            for (const auto& gpu : gpu_stats) {
                std::cout << "  [" << gpu.id << "] " << gpu.name << std::endl;
                std::cout << "    Utilization: " << gpu.gpu_utilization << "%" << std::endl;
                std::cout << "    Memory Util: " << gpu.memory_utilization << "%" << std::endl;
                std::cout << "    Memory Used: " << gpu.memory_used / 1024 / 1024 << " MB / " 
                          << gpu.memory_total / 1024 / 1024 << " MB" << std::endl;
                std::cout << "    Temperature: " << gpu.temperature << " C" << std::endl;
                std::cout << "    Power Usage: " << gpu.power_usage / 1000.0f << " W / " 
                          << gpu.power_limit / 1000.0f << " W" << std::endl;
            }
        }

        // 5. 获取内存状态
        auto mem_stats = monitor.GetMemoryUsage();
        std::cout << "Memory Status:" << std::endl;
        std::cout << "  Used: " << mem_stats.Used() / 1024 / 1024 << " MB / " 
                  << mem_stats.total / 1024 / 1024 << " MB ("
                  << std::fixed << std::setprecision(2) << mem_stats.UsageRatio() * 100.0f << "%)" << std::endl;
        std::cout << "  Available: " << mem_stats.available / 1024 / 1024 << " MB" << std::endl;
        std::cout << "  Swap: " << (mem_stats.swap_total - mem_stats.swap_free) / 1024 / 1024 << " MB / "
                  << mem_stats.swap_total / 1024 / 1024 << " MB" << std::endl;

        std::this_thread::sleep_for(std::chrono::seconds(1));
    }

    return 0;
}
