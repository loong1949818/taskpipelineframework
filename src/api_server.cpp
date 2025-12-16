// 使用 Pistache 框架（轻量高性能）

#include <pistache/endpoint.h>
#include <pistache/router.h>
#include "gpu_monitor.h"

class APIServer {
public:
    APIServer(Pistache::Address addr)
        : httpEndpoint(std::make_shared<Pistache::Http::Endpoint>(addr))
    {
        monitor = std::make_shared<GpuMonitor>();
    }

    void init() {
        auto opts = Pistache::Http::Endpoint::options()
                        .threads(1)
                        .flags(Pistache::Tcp::Options::ReuseAddr);
        httpEndpoint->init(opts);

        setupRoutes();
    }

    void start() {
        httpEndpoint->serve();
    }

private:
    void setupRoutes() {
        using namespace Pistache::Rest;

        Routes::Get(router,
            "/gpu/status",
            Routes::bind(&APIServer::getGpuStatus, this));
        
        httpEndpoint->setHandler(router.handler());
    }

    void getGpuStatus(
        const Pistache::Rest::Request&,
        Pistache::Http::ResponseWriter response)
    {
        auto infos = monitor->getAllGpuInfo();

        std::stringstream ss;
        ss << "{ \"gpus\": [";
        for (size_t i = 0; i < infos.size(); i++) {
            auto &g = infos[i];
            ss << "{"
               << "\"id\":" << g.index << ","
               << "\"mem_total\":" << g.memTotal/1024/1024 << ","
               << "\"mem_used\":" << g.memUsed/1024/1024 << ","
               << "\"gpu_util\":" << g.gpuUtil << ","
               << "\"temp\":" << g.temperature << ","
               << "\"power\":" << g.power/1000
               << "}";
            if (i + 1 < infos.size()) ss << ",";
        }
        ss << "]}";

        response.send(Pistache::Http::Code::Ok, ss.str());
    }

private:
    std::shared_ptr<Pistache::Http::Endpoint> httpEndpoint;
    Pistache::Rest::Router router;
    std::shared_ptr<GpuMonitor> monitor;
};
