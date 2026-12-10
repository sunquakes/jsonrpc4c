#include "jsonrpc4c/discovery/etcd.h"

#include <boost/json.hpp>

#include <chrono>
#include <ctime>
#include <stdexcept>
#include <string>

#include "jsonrpc4c/base64.h"
#include "jsonrpc4c/json-util.h"

using namespace jsonrpc4c;

namespace {
    constexpr int kHeartbeatIntervalSeconds = 5;

    bool IsSuccessful(const HttpResponse &response) {
        return response.status >= 200 && response.status < 300;
    }

    /**
     * Smallest key greater than every key with the given prefix, used as
     * etcd's range_end for a prefix scan.
     */
    std::string PrefixEnd(std::string prefix) {
        for (int i = static_cast<int>(prefix.size()) - 1; i >= 0; --i) {
            unsigned char c = static_cast<unsigned char>(prefix[i]);
            if (c != 0xFF) {
                prefix[i] = static_cast<char>(c + 1);
                return prefix.substr(0, static_cast<std::size_t>(i) + 1);
            }
        }
        return "";
    }
}

EtcdDiscovery::EtcdDiscovery(const std::string &url, int ttlSeconds)
        : url_(HttpUrl::Parse(url)), ttl_(ttlSeconds) {
}

EtcdDiscovery::~EtcdDiscovery() {
    Close();
}

std::string EtcdDiscovery::Post(const std::string &path, const std::string &body) const {
    HttpUrl url = url_;
    url.path = path;

    HttpResponse response = HttpClient::Send(url, "POST", body, {}, 5000);
    if (!IsSuccessful(response)) {
        throw std::runtime_error("etcd: HTTP " + std::to_string(response.status) + " " + response.body);
    }
    return response.body;
}

void EtcdDiscovery::Put(const Registration &registration) {
    boost::json::object grant;
    grant["TTL"] = ttl_;

    boost::json::value grantResponse;
    try {
        grantResponse = boost::json::parse(Post("/v3/lease/grant", boost::json::serialize(grant)));
    } catch (const std::exception &e) {
        throw std::runtime_error(std::string("etcd: lease grant failed: ") + e.what());
    }
    if (!grantResponse.is_object()) {
        throw std::runtime_error("etcd: lease grant returned an unexpected body");
    }
    auto idIt = grantResponse.as_object().find("ID");
    if (idIt == grantResponse.as_object().end()) {
        throw std::runtime_error("etcd: lease grant returned no ID");
    }
    std::string leaseId = JsonAsString(idIt->value());

    boost::json::object put;
    put["key"] = Base64Encode(registration.key);
    put["value"] = Base64Encode(registration.value);
    put["lease"] = leaseId;
    Post("/v3/kv/put", boost::json::serialize(put));
}

void EtcdDiscovery::Register(const std::string &name,
                             const std::string &protocol,
                             const std::string &hostname,
                             int port) {
    std::string address;
    if (protocol == "http" || protocol == "https") {
        address = protocol + "://" + hostname + ":" + std::to_string(port);
    } else {
        address = hostname + ":" + std::to_string(port);
    }

    boost::json::object service;
    service["UniqueId"] = std::to_string(std::time(nullptr));
    service["Name"] = name;
    service["Addr"] = address;

    Registration registration;
    registration.key = name + "/" + hostname + ":" + std::to_string(port);
    registration.value = boost::json::serialize(service);

    Put(registration);

    std::lock_guard<std::mutex> lock(mutex_);
    registrations_.push_back(registration);
    if (!running_) {
        running_ = true;
        heartbeatThread_ = std::thread(&EtcdDiscovery::HeartbeatLoop, this);
    }
}

std::string EtcdDiscovery::Get(const std::string &name) {
    std::string prefix = name + "/";

    boost::json::object request;
    request["key"] = Base64Encode(prefix);
    request["range_end"] = Base64Encode(PrefixEnd(prefix));

    boost::json::value body;
    try {
        body = boost::json::parse(Post("/v3/kv/range", boost::json::serialize(request)));
    } catch (const std::exception &e) {
        throw std::runtime_error(std::string("etcd: range failed: ") + e.what());
    }
    if (!body.is_object()) {
        throw std::runtime_error("etcd: range returned an unexpected body");
    }

    std::string result;
    const auto &object = body.as_object();
    auto kvsIt = object.find("kvs");
    if (kvsIt == object.end() || !kvsIt->value().is_array()) {
        return result;
    }

    for (const auto &item : kvsIt->value().as_array()) {
        if (!item.is_object()) {
            continue;
        }
        const auto &kv = item.as_object();
        auto valueIt = kv.find("value");
        if (valueIt == kv.end()) {
            continue;
        }

        std::string decoded = Base64Decode(JsonAsString(valueIt->value()));
        try {
            boost::json::value service = boost::json::parse(decoded);
            if (!service.is_object()) {
                continue;
            }
            auto addrIt = service.as_object().find("Addr");
            if (addrIt == service.as_object().end()) {
                continue;
            }
            std::string addr = JsonAsString(addrIt->value());
            if (addr.empty()) {
                continue;
            }
            if (!result.empty()) {
                result += ",";
            }
            result += addr;
        } catch (...) {
            continue;
        }
    }

    return result;
}

void EtcdDiscovery::Close() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        running_ = false;
    }
    wakeup_.notify_all();
    if (heartbeatThread_.joinable()) {
        heartbeatThread_.join();
    }
}

void EtcdDiscovery::HeartbeatLoop() {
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

void EtcdDiscovery::DoHeartbeat() {
    std::vector<Registration> registrations;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        registrations = registrations_;
    }

    for (const auto &registration : registrations) {
        try {
            Put(registration);
        } catch (...) {
            // A transient etcd failure must not kill the heartbeat thread.
            // The next tick re-puts the key with a fresh lease.
        }
    }
}
