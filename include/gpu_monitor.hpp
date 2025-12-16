#pragma once
#include <nvml.h>
#include <vector>
#include <string>
#include <stdexcept>

struct GpuInfo {
    unsigned int index;
    unsigned long long memTotal;
    unsigned long long memUsed;
    unsigned long long memFree;
    unsigned int gpuUtil;      // %
    unsigned int memUtil;      // %
    unsigned int temperature;  // C
    unsigned int power;        // mW
};

class GpuMonitor {
public:
    GpuMonitor() {
        nvmlReturn_t r = nvmlInit_v2();
        if (r != NVML_SUCCESS) {
            throw std::runtime_error("Failed to initialize NVML");
        }
        nvmlDeviceGetCount_v2(&deviceCount_);
    }

    ~GpuMonitor() {
        nvmlShutdown();
    }

    int deviceCount() const {
        return deviceCount_;
    }

    GpuInfo getGpuInfo(int index) {
        nvmlDevice_t device;
        nvmlDeviceGetHandleByIndex_v2(index, &device);

        GpuInfo info;
        info.index = index;

        // Memory
        nvmlMemory_t mem;
        nvmlDeviceGetMemoryInfo(device, &mem);
        info.memTotal = mem.total;
        info.memUsed  = mem.used;
        info.memFree  = mem.free;

        // Utilization
        nvmlUtilization_t util;
        nvmlDeviceGetUtilizationRates(device, &util);
        info.gpuUtil = util.gpu;
        info.memUtil = util.memory;

        // Temperature
        nvmlDeviceGetTemperature(device, NVML_TEMPERATURE_GPU, &info.temperature);

        // Power
        nvmlDeviceGetPowerUsage(device, &info.power);

        return info;
    }

    // 获取所有 GPU
    std::vector<GpuInfo> getAllGpuInfo() {
        std::vector<GpuInfo> vec;
        for (int i = 0; i < deviceCount_; i++) {
            vec.push_back(getGpuInfo(i));
        }
        return vec;
    }

private:
    int deviceCount_ = 0;
};
