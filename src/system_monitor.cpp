#include "../include/system_monitor.hpp"
#include <iostream>
#include <numeric>
#include <unistd.h>
#include <stdlib.h>
#include <cstring>
#include <cstdio>
#include <dlfcn.h>
#include <nvml.h>

namespace framework {
namespace monitor {

// Function pointers for Dynamic Loading
typedef nvmlReturn_t (*nvmlInit_t)();
typedef nvmlReturn_t (*nvmlShutdown_t)();
typedef nvmlReturn_t (*nvmlDeviceGetCount_t)(unsigned int*);
typedef nvmlReturn_t (*nvmlDeviceGetHandleByIndex_t)(unsigned int, nvmlDevice_t*);
typedef nvmlReturn_t (*nvmlDeviceGetUtilizationRates_t)(nvmlDevice_t, nvmlUtilization_t*);
typedef nvmlReturn_t (*nvmlDeviceGetMemoryInfo_t)(nvmlDevice_t, nvmlMemory_t*);
typedef nvmlReturn_t (*nvmlDeviceGetName_t)(nvmlDevice_t, char*, unsigned int);
typedef nvmlReturn_t (*nvmlDeviceGetTemperature_t)(nvmlDevice_t, nvmlTemperatureSensors_t, unsigned int*);
typedef nvmlReturn_t (*nvmlDeviceGetPowerUsage_t)(nvmlDevice_t, unsigned int*);
typedef nvmlReturn_t (*nvmlDeviceGetEnforcedPowerLimit_t)(nvmlDevice_t, unsigned int*);

static nvmlInit_t p_nvmlInit = nullptr;
static nvmlShutdown_t p_nvmlShutdown = nullptr;
static nvmlDeviceGetCount_t p_nvmlDeviceGetCount = nullptr;
static nvmlDeviceGetHandleByIndex_t p_nvmlDeviceGetHandleByIndex = nullptr;
static nvmlDeviceGetUtilizationRates_t p_nvmlDeviceGetUtilizationRates = nullptr;
static nvmlDeviceGetMemoryInfo_t p_nvmlDeviceGetMemoryInfo = nullptr;
static nvmlDeviceGetName_t p_nvmlDeviceGetName = nullptr;
static nvmlDeviceGetTemperature_t p_nvmlDeviceGetTemperature = nullptr;
static nvmlDeviceGetPowerUsage_t p_nvmlDeviceGetPowerUsage = nullptr;
static nvmlDeviceGetEnforcedPowerLimit_t p_nvmlDeviceGetEnforcedPowerLimit = nullptr;

SystemMonitor::SystemMonitor() {
    // Try dynamic loading first
    InitNvmlDynamic();
    // If dynamic loading fails, try static linking initialization
    if (!nvml_dynamic_initialized_) {
        InitNvmlStatic();
    }
}

SystemMonitor::~SystemMonitor() {
    if (nvml_dynamic_initialized_ && p_nvmlShutdown) {
        p_nvmlShutdown();
    } else if (nvml_static_initialized_) {
        nvmlShutdown();
    }

    if (nvml_lib_handle_) {
        dlclose(nvml_lib_handle_);
    }
}

void SystemMonitor::InitNvmlDynamic() {
    // Try to load libnvidia-ml.so
    nvml_lib_handle_ = dlopen("libnvidia-ml.so.1", RTLD_LAZY);
    if (!nvml_lib_handle_) {
        nvml_lib_handle_ = dlopen("libnvidia-ml.so", RTLD_LAZY);
    }

    if (!nvml_lib_handle_) {
        return;
    }

    // Load function symbols
    // Note: We use "nvmlInit" or "nvmlInit_v2" depending on what's available, usually "nvmlInit" maps to v2 in newer libs
    p_nvmlInit = (nvmlInit_t)dlsym(nvml_lib_handle_, "nvmlInit_v2");
    if (!p_nvmlInit) p_nvmlInit = (nvmlInit_t)dlsym(nvml_lib_handle_, "nvmlInit");

    p_nvmlShutdown = (nvmlShutdown_t)dlsym(nvml_lib_handle_, "nvmlShutdown");
    p_nvmlDeviceGetCount = (nvmlDeviceGetCount_t)dlsym(nvml_lib_handle_, "nvmlDeviceGetCount");
    
    p_nvmlDeviceGetHandleByIndex = (nvmlDeviceGetHandleByIndex_t)dlsym(nvml_lib_handle_, "nvmlDeviceGetHandleByIndex_v2");
    if (!p_nvmlDeviceGetHandleByIndex) p_nvmlDeviceGetHandleByIndex = (nvmlDeviceGetHandleByIndex_t)dlsym(nvml_lib_handle_, "nvmlDeviceGetHandleByIndex");

    p_nvmlDeviceGetUtilizationRates = (nvmlDeviceGetUtilizationRates_t)dlsym(nvml_lib_handle_, "nvmlDeviceGetUtilizationRates");
    p_nvmlDeviceGetMemoryInfo = (nvmlDeviceGetMemoryInfo_t)dlsym(nvml_lib_handle_, "nvmlDeviceGetMemoryInfo");
    p_nvmlDeviceGetName = (nvmlDeviceGetName_t)dlsym(nvml_lib_handle_, "nvmlDeviceGetName");
    p_nvmlDeviceGetTemperature = (nvmlDeviceGetTemperature_t)dlsym(nvml_lib_handle_, "nvmlDeviceGetTemperature");
    p_nvmlDeviceGetPowerUsage = (nvmlDeviceGetPowerUsage_t)dlsym(nvml_lib_handle_, "nvmlDeviceGetPowerUsage");
    p_nvmlDeviceGetEnforcedPowerLimit = (nvmlDeviceGetEnforcedPowerLimit_t)dlsym(nvml_lib_handle_, "nvmlDeviceGetEnforcedPowerLimit");

    if (p_nvmlInit && p_nvmlInit() == NVML_SUCCESS) {
        nvml_dynamic_initialized_ = true;
    }
}

void SystemMonitor::InitNvmlStatic() {
    nvmlReturn_t result = nvmlInit_v2();
    if (result == NVML_SUCCESS) {
        nvml_static_initialized_ = true;
    } else {
        nvml_static_initialized_ = false;
    }
}

std::vector<GpuStats> SystemMonitor::GetGpuUsage() {
    if (nvml_dynamic_initialized_) {
        return GetGpuUsageFromNvmlDynamic();
    }
    if (nvml_static_initialized_) {
        return GetGpuUsageFromNvmlStatic();
    }
    return GetGpuUsageFromNvidiaSmi();
}

std::vector<GpuStats> SystemMonitor::GetGpuUsageFromNvmlDynamic() {
    std::vector<GpuStats> stats;
    if (!nvml_dynamic_initialized_) return stats;

    unsigned int device_count = 0;
    if (p_nvmlDeviceGetCount(&device_count) != NVML_SUCCESS) return stats;

    for (unsigned int i = 0; i < device_count; ++i) {
        nvmlDevice_t device;
        if (p_nvmlDeviceGetHandleByIndex(i, &device) != NVML_SUCCESS) continue;

        GpuStats stat;
        stat.id = i;

        char name[64];
        if (p_nvmlDeviceGetName(device, name, sizeof(name)) == NVML_SUCCESS) {
            stat.name = name;
        } else {
            stat.name = "Unknown GPU";
        }

        nvmlUtilization_t utilization;
        if (p_nvmlDeviceGetUtilizationRates(device, &utilization) == NVML_SUCCESS) {
            stat.gpu_utilization = utilization.gpu;
            stat.memory_utilization = utilization.memory;
        } else {
            stat.gpu_utilization = 0;
            stat.memory_utilization = 0;
        }

        nvmlMemory_t memory;
        if (p_nvmlDeviceGetMemoryInfo(device, &memory) == NVML_SUCCESS) {
            stat.memory_total = memory.total;
            stat.memory_used = memory.used;
        } else {
            stat.memory_total = 0;
            stat.memory_used = 0;
        }

        unsigned int temp;
        if (p_nvmlDeviceGetTemperature && p_nvmlDeviceGetTemperature(device, NVML_TEMPERATURE_GPU, &temp) == NVML_SUCCESS) {
            stat.temperature = temp;
        } else {
            stat.temperature = 0;
        }

        unsigned int power;
        if (p_nvmlDeviceGetPowerUsage && p_nvmlDeviceGetPowerUsage(device, &power) == NVML_SUCCESS) {
            stat.power_usage = power;
        } else {
            stat.power_usage = 0;
        }

        unsigned int power_limit;
        if (p_nvmlDeviceGetEnforcedPowerLimit && p_nvmlDeviceGetEnforcedPowerLimit(device, &power_limit) == NVML_SUCCESS) {
            stat.power_limit = power_limit;
        } else {
            stat.power_limit = 0;
        }

        stats.push_back(stat);
    }
    return stats;
}

std::vector<GpuStats> SystemMonitor::GetGpuUsageFromNvmlStatic() {
    std::vector<GpuStats> stats;
    if (!nvml_static_initialized_) return stats;

    unsigned int device_count = 0;
    if (nvmlDeviceGetCount(&device_count) != NVML_SUCCESS) return stats;

    for (unsigned int i = 0; i < device_count; ++i) {
        nvmlDevice_t device;
        if (nvmlDeviceGetHandleByIndex_v2(i, &device) != NVML_SUCCESS) continue;

        GpuStats stat;
        stat.id = i;

        char name[64];
        if (nvmlDeviceGetName(device, name, sizeof(name)) == NVML_SUCCESS) {
            stat.name = name;
        } else {
            stat.name = "Unknown GPU";
        }

        nvmlUtilization_t utilization;
        if (nvmlDeviceGetUtilizationRates(device, &utilization) == NVML_SUCCESS) {
            stat.gpu_utilization = utilization.gpu;
            stat.memory_utilization = utilization.memory;
        } else {
            stat.gpu_utilization = 0;
            stat.memory_utilization = 0;
        }

        nvmlMemory_t memory;
        if (nvmlDeviceGetMemoryInfo(device, &memory) == NVML_SUCCESS) {
            stat.memory_total = memory.total;
            stat.memory_used = memory.used;
        } else {
            stat.memory_total = 0;
            stat.memory_used = 0;
        }

        unsigned int temp;
        if (nvmlDeviceGetTemperature(device, NVML_TEMPERATURE_GPU, &temp) == NVML_SUCCESS) {
            stat.temperature = temp;
        } else {
            stat.temperature = 0;
        }

        unsigned int power;
        if (nvmlDeviceGetPowerUsage(device, &power) == NVML_SUCCESS) {
            stat.power_usage = power;
        } else {
            stat.power_usage = 0;
        }

        unsigned int power_limit;
        if (nvmlDeviceGetEnforcedPowerLimit(device, &power_limit) == NVML_SUCCESS) {
            stat.power_limit = power_limit;
        } else {
            stat.power_limit = 0;
        }

        stats.push_back(stat);
    }
    return stats;
}

std::vector<GpuStats> SystemMonitor::GetGpuUsageFromNvidiaSmi() {
    std::vector<GpuStats> stats;
    // Command to get GPU info in CSV format
    // index, name, utilization.gpu, utilization.memory, memory.total, memory.used, temperature.gpu, power.draw, power.limit
    const char* cmd = "nvidia-smi --query-gpu=index,name,utilization.gpu,utilization.memory,memory.total,memory.used,temperature.gpu,power.draw,power.limit --format=csv,noheader,nounits";
    
    FILE* pipe = popen(cmd, "r");
    if (!pipe) return stats;

    char buffer[256];
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        GpuStats stat;
        std::string line(buffer);
        std::stringstream ss(line);
        std::string segment;
        std::vector<std::string> seglist;

        while(std::getline(ss, segment, ',')) {
            seglist.push_back(segment);
        }

        if (seglist.size() >= 9) {
            try {
                stat.id = std::stoi(seglist[0]);
                stat.name = seglist[1];
                // Trim leading space from name if present
                size_t first = stat.name.find_first_not_of(' ');
                if (std::string::npos != first) {
                    stat.name = stat.name.substr(first);
                }
                
                stat.gpu_utilization = std::stoi(seglist[2]);
                stat.memory_utilization = std::stoi(seglist[3]);
                stat.memory_total = std::stoull(seglist[4]) * 1024 * 1024; // MB to Bytes
                stat.memory_used = std::stoull(seglist[5]) * 1024 * 1024; // MB to Bytes
                stat.temperature = std::stoi(seglist[6]);
                
                // Power is in Watts, NVML returns milliwatts usually, let's check consistency.
                // NVML: p_nvmlDeviceGetPowerUsage returns milliwatts.
                // nvidia-smi nounits for power.draw returns Watts (usually decimal).
                stat.power_usage = static_cast<unsigned int>(std::stod(seglist[7]) * 1000);
                stat.power_limit = static_cast<unsigned int>(std::stod(seglist[8]) * 1000);
                
                stats.push_back(stat);
            } catch (...) {
                // Parsing error, skip this line
                continue;
            }
        }
    }
    pclose(pipe);
    return stats;
}

MemoryStats SystemMonitor::GetMemoryUsage() {
    MemoryStats stats = {0};
    std::ifstream file("/proc/meminfo");
    std::string line;
    
    while (std::getline(file, line)) {
        std::istringstream ss(line);
        std::string key;
        unsigned long long value;
        std::string unit;
        
        ss >> key >> value >> unit;
        
        // Remove colon from key
        if (!key.empty() && key.back() == ':') {
            key.pop_back();
        }
        
        // Convert kB to Bytes
        if (unit == "kB") {
            value *= 1024;
        }
        
        if (key == "MemTotal") stats.total = value;
        else if (key == "MemFree") stats.free = value;
        else if (key == "MemAvailable") stats.available = value;
        else if (key == "Buffers") stats.buffers = value;
        else if (key == "Cached") stats.cached = value;
        else if (key == "SwapTotal") stats.swap_total = value;
        else if (key == "SwapFree") stats.swap_free = value;
    }
    
    // Fallback if MemAvailable is not present (older kernels)
    if (stats.available == 0 && stats.total > 0) {
        stats.available = stats.free + stats.buffers + stats.cached;
    }
    
    return stats;
}

std::vector<CpuStats> SystemMonitor::ReadCpuStats() {
    std::vector<CpuStats> stats;
    std::ifstream file("/proc/stat");
    std::string line;

    while (std::getline(file, line)) {
        if (line.compare(0, 3, "cpu") != 0) break; // Stop if line doesn't start with cpu

        std::istringstream ss(line);
        std::string label;
        ss >> label;

        // Skip lines that are not "cpu" or "cpuN" (though the check above handles it, just being safe)
        if (label.size() > 3 && !isdigit(label[3])) continue; 

        CpuStats stat;
        ss >> stat.user >> stat.nice >> stat.system >> stat.idle 
           >> stat.iowait >> stat.irq >> stat.softirq >> stat.steal 
           >> stat.guest >> stat.guest_nice;
        
        stats.push_back(stat);
    }
    return stats;
}

float SystemMonitor::CalculateUsage(const CpuStats& prev, const CpuStats& curr) {
    unsigned long long prev_idle = prev.Idle();
    unsigned long long curr_idle = curr.Idle();
    
    unsigned long long prev_total = prev.Total();
    unsigned long long curr_total = curr.Total();

    unsigned long long total_diff = curr_total - prev_total;
    unsigned long long idle_diff = curr_idle - prev_idle;

    if (total_diff == 0) return 0.0f;

    return static_cast<float>(total_diff - idle_diff) / total_diff;
}

float SystemMonitor::GetCpuUsage(std::chrono::milliseconds sample_duration) {
    auto stats1 = ReadCpuStats();
    if (stats1.empty()) return 0.0f;

    std::this_thread::sleep_for(sample_duration);

    auto stats2 = ReadCpuStats();
    if (stats2.empty()) return 0.0f;

    // Index 0 is total cpu
    return CalculateUsage(stats1[0], stats2[0]);
}

std::vector<float> SystemMonitor::GetPerCoreUsage(std::chrono::milliseconds sample_duration) {
    auto stats1 = ReadCpuStats();
    std::this_thread::sleep_for(sample_duration);
    auto stats2 = ReadCpuStats();

    std::vector<float> usages;
    if (stats1.empty() || stats2.empty() || stats1.size() != stats2.size()) {
        return usages;
    }

    // Skip index 0 (total), start from 1 (cpu0)
    for (size_t i = 1; i < stats1.size(); ++i) {
        usages.push_back(CalculateUsage(stats1[i], stats2[i]));
    }
    return usages;
}

std::tuple<double, double, double> SystemMonitor::GetLoadAverage() {
    double loads[3];
    if (getloadavg(loads, 3) != -1) {
        return std::make_tuple(loads[0], loads[1], loads[2]);
    }
    return std::make_tuple(0.0, 0.0, 0.0);
}

} // namespace monitor
} // namespace framework
