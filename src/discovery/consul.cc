#include "jsonrpc4c/discovery/consul.h"

#include <boost/json.hpp>

#include <stdexcept>
#include <string>

#include "jsonrpc4c/json-util.h"

using namespace jsonrpc4c;

ConsulDiscovery::ConsulDiscovery(const std::string &url) : url_(HttpUrl::Parse(url)) {
    auto it = url_.query.find("token");
    if (it != url_.query.end()) {
        token_ = it->second;
    }
}

HttpResponse ConsulDiscovery::Request(const std::string &method,
                                      const std::string &path,
                                      const std::string &body) const {
    HttpUrl url = url_;
    url.path = path;

    HttpResponse response = HttpClient::Send(url, method, body, {}, 5000);
    if (response.status < 200 || response.status >= 300) {
        throw std::runtime_error("consul: HTTP " + std::to_string(response.status) + " " + response.body);
    }
    return response;
}

void ConsulDiscovery::Register(const std::string &name,
                               const std::string &protocol,
                               const std::string &hostname,
                               int port) {
    std::string instanceId;
    auto instanceIt = url_.query.find("instanceId");
    if (instanceIt != url_.query.end()) {
        instanceId = instanceIt->second;
    }

    std::string id = instanceId.empty()
                     ? name + ":" + std::to_string(port)
                     : name + "-" + instanceId + ":" + std::to_string(port);

    boost::json::object service;
    service["ID"] = id;
    service["Name"] = name;
    service["Port"] = port;
    service["Address"] = hostname;
    Request("PUT", "/v1/agent/service/register", boost::json::serialize(service));

    auto checkIt = url_.query.find("check");
    if (checkIt == url_.query.end() || checkIt->second != "true") {
        return;
    }

    std::string interval = "30s";
    if (auto it = url_.query.find("interval"); it != url_.query.end() && !it->second.empty()) {
        interval = it->second;
    }
    std::string timeout = "10s";
    if (auto it = url_.query.find("timeout"); it != url_.query.end() && !it->second.empty()) {
        timeout = it->second;
    }

    boost::json::object check;
    check["ID"] = id;
    check["Name"] = name;
    check["Status"] = "passing";
    check["ServiceID"] = id;
    if (protocol == "http" || protocol == "https") {
        check["HTTP"] = protocol + "://" + hostname + ":" + std::to_string(port);
    } else if (protocol == "tcp") {
        check["TCP"] = hostname + ":" + std::to_string(port);
    }
    check["Interval"] = interval;
    check["Timeout"] = timeout;
    Request("PUT", "/v1/agent/check/register", boost::json::serialize(check));
}

std::string ConsulDiscovery::Get(const std::string &name) {
    HttpResponse response = Request("GET", "/v1/agent/health/service/name/" + UrlEncode(name), "");

    boost::json::value body;
    try {
        body = boost::json::parse(response.body);
    } catch (const std::exception &e) {
        throw std::runtime_error(std::string("consul: invalid response: ") + e.what());
    }
    if (!body.is_array()) {
        throw std::runtime_error("consul: unexpected response: " + response.body);
    }

    std::string result;
    for (const auto &item : body.as_array()) {
        if (!item.is_object()) {
            continue;
        }
        const auto &entry = item.as_object();
        auto serviceIt = entry.find("Service");
        if (serviceIt == entry.end() || !serviceIt->value().is_object()) {
            continue;
        }

        const auto &service = serviceIt->value().as_object();
        std::string address;
        int port = 0;
        if (auto it = service.find("Address"); it != service.end()) {
            address = JsonAsString(it->value());
        }
        if (auto it = service.find("Port"); it != service.end()) {
            port = JsonAsInt(it->value());
        }
        if (address.empty()) {
            continue;
        }

        if (!result.empty()) {
            result += ",";
        }
        result += address + ":" + std::to_string(port);
    }

    return result;
}
