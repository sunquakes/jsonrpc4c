#include "jsonrpc4c/discovery/nacos.h"

#include <boost/json.hpp>

#include <chrono>
#include <stdexcept>
#include <string>
#include <utility>

#include "jsonrpc4c/json-util.h"

using namespace jsonrpc4c;

namespace {
    constexpr int kHeartbeatIntervalSeconds = 5;
    constexpr int kHeartbeatRetryMax = 3;

    bool IsSuccessful(const HttpResponse &response) {
        return response.status >= 200 && response.status < 300;
    }

    HttpUrl InstanceUrl(const HttpUrl &base, const std::string &path) {
        HttpUrl url = base;
        url.path = path;
        return url;
    }
}

NacosDiscovery::NacosDiscovery(const std::string &url) : url_(HttpUrl::Parse(url)) {
    ephemeral_ = "true";
    if (auto it = url_.query.find("ephemeral"); it != url_.query.end() && !it->second.empty()) {
        ephemeral_ = it->second;
    }
}

NacosDiscovery::~NacosDiscovery() {
    Close();
}

void NacosDiscovery::Register(const std::string &name,
                              const std::string &protocol,
                              const std::string &hostname,
                              int port) {
    (void) protocol;

    HttpUrl url = InstanceUrl(url_, "/nacos/v1/ns/instance");
    url.query["serviceName"] = name;
    url.query["ip"] = hostname;
    url.query["port"] = std::to_string(port);
    url.query["ephemeral"] = ephemeral_;

    HttpResponse response = HttpClient::Send(url, "POST", "", {}, 5000);
    if (!IsSuccessful(response)) {
        throw std::runtime_error("nacos: HTTP " + std::to_string(response.status) + " " + response.body);
    }

    if (ephemeral_ != "true") {
        return;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    instances_.push_back(Instance{name, hostname, port});
    if (!running_) {
        running_ = true;
        heartbeatThread_ = std::thread(&NacosDiscovery::HeartbeatLoop, this);
    }
}

std::string NacosDiscovery::Get(const std::string &name) {
    HttpUrl url = InstanceUrl(url_, "/nacos/v1/ns/instance/list");
    url.query["serviceName"] = name;

    HttpResponse response = HttpClient::Send(url, "GET", "", {}, 5000);
    if (!IsSuccessful(response)) {
        throw std::runtime_error("nacos: HTTP " + std::to_string(response.status) + " " + response.body);
    }

    boost::json::value body;
    try {
        body = boost::json::parse(response.body);
    } catch (const std::exception &e) {
        throw std::runtime_error(std::string("nacos: invalid response: ") + e.what());
    }
    if (!body.is_object()) {
        throw std::runtime_error("nacos: unexpected response: " + response.body);
    }

    std::string result;
    const auto &object = body.as_object();
    auto hostsIt = object.find("hosts");
    if (hostsIt != object.end() && hostsIt->value().is_array()) {
        for (const auto &host : hostsIt->value().as_array()) {
            if (!host.is_object()) {
                continue;
            }
            const auto &instance = host.as_object();

            bool healthy = false;
            if (auto it = instance.find("healthy"); it != instance.end()) {
                healthy = JsonAsBool(it->value());
            }
            if (!healthy) {
                continue;
            }

            std::string ip;
            int port = 0;
            if (auto it = instance.find("ip"); it != instance.end()) {
                ip = JsonAsString(it->value());
            }
            if (auto it = instance.find("port"); it != instance.end()) {
                port = JsonAsInt(it->value());
            }
            if (ip.empty()) {
                continue;
            }

            if (!result.empty()) {
                result += ",";
            }
            result += ip + ":" + std::to_string(port);
        }
    }

    if (result.empty()) {
        throw std::runtime_error("unable to get service url");
    }
    return result;
}

void NacosDiscovery::Close() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        running_ = false;
    }
    wakeup_.notify_all();
    if (heartbeatThread_.joinable()) {
        heartbeatThread_.join();
    }
}

void NacosDiscovery::HeartbeatLoop() {
    while (running_) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wakeup_.wait_for(lock, std::chrono::seconds(kHeartbeatIntervalSeconds),
                             [this] { return !running_.load(); });
        }
        if (!running_) {
            return;
        }
        DoHeartbeat();
    }
}

void NacosDiscovery::DoHeartbeat() {
    std::vector<Instance> instances;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        instances = instances_;
    }

    for (const auto &instance : instances) {
        std::string key = instance.ip + ":" + std::to_string(instance.port);
        try {
            Beat(instance);
            std::lock_guard<std::mutex> lock(mutex_);
            retries_.erase(key);
        } catch (...) {
            std::lock_guard<std::mutex> lock(mutex_);
            int &count = retries_[key];
            if (++count > kHeartbeatRetryMax) {
                retries_.erase(key);
                for (auto it = instances_.begin(); it != instances_.end(); ++it) {
                    if (it->ip == instance.ip && it->port == instance.port) {
                        instances_.erase(it);
                        break;
                    }
                }
            }
        }
    }
}

void NacosDiscovery::Beat(const Instance &instance) {
    HttpUrl url = InstanceUrl(url_, "/nacos/v1/ns/instance/beat");
    url.query["serviceName"] = instance.name;
    url.query["ip"] = instance.ip;
    url.query["port"] = std::to_string(instance.port);
    url.query["ephemeral"] = ephemeral_;

    HttpResponse response = HttpClient::Send(url, "PUT", "", {}, 5000);
    if (!IsSuccessful(response)) {
        throw std::runtime_error("nacos: heartbeat failed: " + response.body);
    }
}
