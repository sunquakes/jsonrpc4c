#ifndef JSONRPC4C_SERVER_H
#define JSONRPC4C_SERVER_H

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include <boost/json.hpp>

#include "common.h"
#include "properties.h"

namespace jsonrpc4c {
    /**
     * A bound method handler: receives the positional params array and
     * returns the result value; throws to signal an error.
     */
    using MethodHandler = std::function<boost::json::value(const boost::json::array&)>;

    /**
     * Hook callbacks, mirroring jsonrpc4go common.Hooks. Returning a
     * non-empty string aborts the request with a custom error carrying
     * that message. `id` is json::null for notifications.
     */
    using BeforeFunc = std::function<std::string(const boost::json::value& id, const std::string& method,
                                                 const boost::json::value& params)>;
    using AfterFunc = std::function<std::string(const boost::json::value& id, const std::string& method,
                                                const boost::json::value& result)>;

    /**
     * A registered service: a name plus its method table, like
     * jsonrpc4go common.Service.
     */
    struct Service {
        std::string name;
        std::unordered_map<std::string, MethodHandler> methods;
    };

    /**
     * Fluent builder returned by Server::Register; each Method call binds
     * one RPC endpoint, like registering a Go struct publishes its methods.
     */
    class ServiceBuilder {
    private:
        std::shared_ptr<Service> service_;

        explicit ServiceBuilder(std::shared_ptr<Service> service) : service_(std::move(service)) {}

        template<typename R, typename... Args, size_t... I>
        static R Invoke(const std::function<R(Args...)>& fn, const boost::json::array& params,
                        std::index_sequence<I...>) {
            return fn(boost::json::value_to<std::remove_reference_t<Args>>(params[I])...);
        }

        template<typename R, typename... Args>
        static boost::json::value CallAndConvert(const std::function<R(Args...)>& fn,
                                                 const boost::json::array& params) {
            if (params.size() != sizeof...(Args)) {
                throw InvalidParamsError(
                        "json: The number of parameters does not match: expected " +
                        std::to_string(sizeof...(Args)) + ", got " + std::to_string(params.size()));
            }
            if constexpr (std::is_void_v<R>) {
                Invoke(fn, params, std::index_sequence_for<Args...>{});
                return nullptr;
            } else {
                return boost::json::value_from(Invoke(fn, params, std::index_sequence_for<Args...>{}));
            }
        }

    public:
        friend class Server;

        /**
         * Bind a callable with an explicit signature, e.g.
         * .Method("Add", std::function<int(int, int)>([](int a, int b) { return a + b; }))
         */
        template<typename R, typename... Args>
        ServiceBuilder& Method(const std::string& name, std::function<R(Args...)> fn) {
            service_->methods[name] = [fn](const boost::json::array& params) {
                return CallAndConvert<R, Args...>(fn, params);
            };
            return *this;
        }

        /**
         * Bind a member function pointer on an object; used by the
         * describe-based auto-registration in Server::Register.
         */
        template<typename R, typename C, typename... Args>
        void BindMember(const std::string& name, C* obj, R (C::*fn)(Args...)) {
            Method(name, std::function<R(Args...)>(
                    [fn, obj](Args... a) -> R { return (obj->*fn)(a...); }));
        }

        /**
         * Bind a const member function pointer on an object.
         */
        template<typename R, typename C, typename... Args>
        void BindMember(const std::string& name, C* obj, R (C::*fn)(Args...) const) {
            Method(name, std::function<R(Args...)>(
                    [fn, obj](Args... a) -> R { return (obj->*fn)(a...); }));
        }

        /**
         * Bind a free function.
         */
        template<typename R, typename... Args>
        ServiceBuilder& Method(const std::string& name, R (*fn)(Args...)) {
            return Method(name, std::function<R(Args...)>(fn));
        }

        /**
         * Bind a non-const member function on an object, mirroring the Go
         * receiver style: .Method("Add", &IntRpc::Add, &intRpc).
         */
        template<typename R, typename C, typename... Args>
        ServiceBuilder& Method(const std::string& name, R (C::*fn)(Args...), C* obj) {
            return Method(name, std::function<R(Args...)>(
                    [fn, obj](Args... a) -> R { return (obj->*fn)(a...); }));
        }

        /**
         * Bind a const member function on an object.
         */
        template<typename R, typename C, typename... Args>
        ServiceBuilder& Method(const std::string& name, R (C::*fn)(Args...) const, C* obj) {
            return Method(name, std::function<R(Args...)>(
                    [fn, obj](Args... a) -> R { return (obj->*fn)(a...); }));
        }
    };

    /**
     * Protocol-independent JSON-RPC 2.0 server, mirroring
     * jsonrpc4go common.Server. Transports (TcpServer) feed raw request
     * bodies into Handler and write the returned response back.
     */
    class Server {
    protected:
        int serverSocket = -1;

        int port = 0;

        std::unordered_map<std::string, std::shared_ptr<Service>> services_;

        BeforeFunc before_;

        AfterFunc after_;

        std::unique_ptr<RateLimiter> limiter_;

        std::mutex mtx_;

        /**
         * Handle one parsed request object, mirroring HandleRequest.
         * @param req the request JSON object
         * @param isNotify true when the request carries no id
         * @return the response object
         */
        boost::json::object HandleRequest(const boost::json::object& req, bool isNotify);

        /**
         * Look up a service by name, falling back to the CamelCase form of
         * a snake_case name (supporting HelloWorld and hello_world).
         */
        std::shared_ptr<Service> FindService(const std::string& name);

    public:
        virtual ~Server() = default;

        /**
         * Register a service; method names become "Service/Method"
         * endpoints. Throws if the service name is already defined.
         */
        ServiceBuilder Register(const std::string& name);

        /**
         * Register a service object: every public member function listed in
         * its JSONRPC4C_REGISTER annotation becomes a "Service/Method"
         * endpoint, mirroring s.Register(new(IntRpc)) in jsonrpc4go.
         */
        template<typename C>
        void Register(const std::string& name, C* obj) {
            ServiceBuilder builder = Register(name);
            using Fns = boost::describe::describe_members<C,
                    boost::describe::mod_public | boost::describe::mod_function>;
            boost::mp11::mp_for_each<Fns>([&](auto d) {
                if constexpr (std::is_member_function_pointer_v<decltype(d.pointer)>) {
                    builder.BindMember(d.name, obj, d.pointer);
                }
            });
        }

        /**
         * Set the hook function executed before method invocation.
         */
        void SetBeforeFunc(BeforeFunc fn) { before_ = std::move(fn); }

        /**
         * Set the hook function executed after method invocation.
         */
        void SetAfterFunc(AfterFunc fn) { after_ = std::move(fn); }

        /**
         * Enable rate limiting: `rate` requests per second with a maximum
         * burst of `burst`, like s.SetRateLimit(20, 10) in jsonrpc4go.
         */
        void SetRateLimit(double rate, int burst) { limiter_ = std::make_unique<RateLimiter>(rate, burst); }

        /**
         * Handle a raw JSON-RPC request body (single or batch) and return
         * the serialized response, mirroring common.Server.Handler.
         */
        std::string Handler(const std::string& body);

        /**
         * Start serving; blocks until the server is stopped.
         */
        virtual void Start() = 0;
    };

    inline std::shared_ptr<Service> Server::FindService(const std::string& name) {
        auto it = services_.find(name);
        if (it != services_.end()) {
            return it->second;
        }
        it = services_.find(LineToHump(name));
        if (it != services_.end()) {
            return it->second;
        }
        return nullptr;
    }

    inline ServiceBuilder Server::Register(const std::string& name) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (services_.count(name) > 0) {
            throw std::runtime_error("rpc: service already defined: " + name);
        }
        auto service = std::make_shared<Service>();
        service->name = name;
        services_[name] = service;
        return ServiceBuilder(service);
    }

    inline boost::json::object Server::HandleRequest(const boost::json::object& req, bool isNotify) {
        boost::json::value id = isNotify ? boost::json::value(nullptr) : req.at("id");

        // Validate the envelope: jsonrpc and method must be strings.
        if (!req.contains("jsonrpc") || !req.at("jsonrpc").is_string() ||
            !req.contains("method") || !req.at("method").is_string()) {
            return BuildError(id, InvalidRequest);
        }
        std::string method = req.at("method").as_string().c_str();

        if (limiter_ && !limiter_->Allow()) {
            return BuildCustomError(id, "Too many requests");
        }

        std::string sName, mName;
        if (!ParseRequestMethod(method, sName, mName)) {
            return BuildError(id, MethodNotFound);
        }
        auto service = FindService(sName);
        if (!service) {
            return BuildError(id, MethodNotFound);
        }
        auto it = service->methods.find(mName);
        if (it == service->methods.end()) {
            return BuildError(id, MethodNotFound);
        }

        boost::json::array params;
        if (req.contains("params")) {
            if (!req.at("params").is_array()) {
                return BuildError(id, InvalidParams);
            }
            params = req.at("params").as_array();
        }

        if (before_) {
            std::string err = before_(id, mName, req.contains("params") ? req.at("params") : boost::json::value(nullptr));
            if (!err.empty()) {
                return BuildCustomError(id, err);
            }
        }

        boost::json::value result;
        try {
            result = it->second(params);
        } catch (const InvalidParamsError& e) {
            return BuildError(id, InvalidParams);
        } catch (const RpcError& e) {
            return BuildCustomError(id, e.what());
        } catch (const std::exception& e) {
            return BuildError(id, InternalError);
        }

        if (after_) {
            std::string err = after_(id, mName, result);
            if (!err.empty()) {
                return BuildCustomError(id, err);
            }
        }
        return BuildSuccess(id, result);
    }

    inline std::string Server::Handler(const std::string& body) {
        boost::json::value parsed;
        try {
            parsed = boost::json::parse(body);
        } catch (const std::exception&) {
            return boost::json::serialize(BuildError(nullptr, ParseError));
        }

        if (parsed.is_array()) {
            const auto& list = parsed.as_array();
            if (list.empty()) {
                // An empty batch is an invalid request per the JSON-RPC 2.0 spec.
                return boost::json::serialize(BuildError(nullptr, InvalidRequest));
            }
            boost::json::array responses;
            for (const auto& item: list) {
                if (!item.is_object()) {
                    responses.push_back(BuildError(nullptr, InvalidRequest));
                    continue;
                }
                const auto& obj = item.as_object();
                responses.push_back(HandleRequest(obj, !obj.contains("id")));
            }
            return boost::json::serialize(responses);
        }

        if (parsed.is_object()) {
            const auto& obj = parsed.as_object();
            return boost::json::serialize(HandleRequest(obj, !obj.contains("id")));
        }

        return boost::json::serialize(BuildError(nullptr, InvalidRequest));
    }
};

#endif //JSONRPC4C_SERVER_H
