#ifndef JSONRPC4C_SERVICE_H
#define JSONRPC4C_SERVICE_H

#include <boost/describe.hpp>
#include <boost/json.hpp>
#include <boost/mp11.hpp>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "jsonrpc4c/mcp-types.h"
#include "jsonrpc4c/streamable-http-client.h"

#ifndef JSONRPC4C_REGISTER
#define JSONRPC4C_REGISTER(C, Members) \
    BOOST_DESCRIBE_STRUCT(C, (), Members) \
    inline const char *Jsonrpc4cServiceName(const C *) { return #C; }
#endif

namespace jsonrpc4c {
    namespace json = boost::json;

    namespace detail {
        template<class T>
        struct IsVector : std::false_type {
        };
        template<class T, class A>
        struct IsVector<std::vector<T, A>> : std::true_type {
            using value_type = T;
        };

        // std::remove_cvref_t arrived in C++20; the project targets C++17.
        template<class T>
        using BareType = typename std::remove_cv<typename std::remove_reference<T>::type>::type;

        template<class T>
        json::object JsonSchemaType() {
            if constexpr (std::is_same_v<T, bool>) {
                return json::object{{"type", "boolean"}};
            } else if constexpr (std::is_integral_v<T>) {
                return json::object{{"type", "integer"}};
            } else if constexpr (std::is_floating_point_v<T>) {
                return json::object{{"type", "number"}};
            } else if constexpr (std::is_same_v<T, std::string>) {
                return json::object{{"type", "string"}};
            } else if constexpr (IsVector<T>::value) {
                json::object schema{{"type", "array"}};
                schema["items"] = JsonSchemaType<typename IsVector<T>::value_type>();
                return schema;
            } else {
                return json::object{{"type", "object"}};
            }
        }

        // C++ cannot reflect parameter names, so they become arg0..argN, the
        // same convention the Go implementation uses.
        template<class... A, std::size_t... I>
        json::object BuildInputSchema(std::index_sequence<I...>) {
            json::object properties;
            json::array required;

            (void) std::initializer_list<int>{
                    (properties[std::string("arg") + std::to_string(I)] =
                             JsonSchemaType<BareType<A>>(),
                     required.push_back(json::value(std::string("arg") + std::to_string(I))), 0)...};

            json::object schema;
            schema["type"] = "object";
            schema["properties"] = std::move(properties);
            if (!required.empty()) {
                schema["required"] = std::move(required);
            }
            return schema;
        }

        template<class R, class C, class... A, std::size_t... I>
        json::value InvokeMember(C &object, R (C::*pointer)(A...), const json::array &args,
                                 std::index_sequence<I...>) {
            if (args.size() != sizeof...(A)) {
                throw std::invalid_argument("wrong number of arguments");
            }
            if constexpr (std::is_void_v<R>) {
                (object.*pointer)(json::value_to<BareType<A>>(args[I])...);
                return json::value(nullptr);
            } else {
                return json::value_from((object.*pointer)(json::value_to<BareType<A>>(args[I])...));
            }
        }

        template<class R, class C, class... A, std::size_t... I>
        json::value InvokeMember(C &object, R (C::*pointer)(A...) const, const json::array &args,
                                 std::index_sequence<I...>) {
            if (args.size() != sizeof...(A)) {
                throw std::invalid_argument("wrong number of arguments");
            }
            if constexpr (std::is_void_v<R>) {
                (object.*pointer)(json::value_to<BareType<A>>(args[I])...);
                return json::value(nullptr);
            } else {
                return json::value_from((object.*pointer)(json::value_to<BareType<A>>(args[I])...));
            }
        }
    }

    struct ServiceMethod {
        std::string name;
        std::function<json::value(const json::array &args)> invoke;
        json::object inputSchema;
    };

    class ServiceBase {
    public:
        virtual ~ServiceBase() = default;

        virtual const std::string &Name() const = 0;

        virtual const std::vector<ServiceMethod> &Methods() const = 0;

        const ServiceMethod *Find(const std::string &method) const {
            for (const ServiceMethod &candidate: Methods()) {
                if (candidate.name == method) {
                    return &candidate;
                }
            }
            return nullptr;
        }
    };

    /**
     * Wraps a registered object; every public method listed in
     * JSONRPC4C_REGISTER becomes a callable service method. Overloaded
     * methods are not supported (the member pointer would be ambiguous).
     */
    template<class C>
    class Service : public ServiceBase {
    private:
        std::shared_ptr<C> object_;

        std::string name_;

        std::vector<ServiceMethod> methods_;

        template<class R, class... A>
        ServiceMethod MakeMethod(const std::string &name, R (C::*pointer)(A...)) {
            C *object = object_.get();
            ServiceMethod method;
            method.name = name;
            method.invoke = [object, pointer](const json::array &args) {
                return detail::InvokeMember(*object, pointer, args, std::index_sequence_for<A...>{});
            };
            method.inputSchema = detail::BuildInputSchema<A...>(std::index_sequence_for<A...>{});
            return method;
        }

        template<class R, class... A>
        ServiceMethod MakeMethod(const std::string &name, R (C::*pointer)(A...) const) {
            C *object = object_.get();
            ServiceMethod method;
            method.name = name;
            method.invoke = [object, pointer](const json::array &args) {
                return detail::InvokeMember(*object, pointer, args, std::index_sequence_for<A...>{});
            };
            method.inputSchema = detail::BuildInputSchema<A...>(std::index_sequence_for<A...>{});
            return method;
        }

    public:
        Service(std::shared_ptr<C> object, std::string name)
            : object_(std::move(object)), name_(std::move(name)) {
            using Members = boost::describe::describe_members<C,
                    boost::describe::mod_public | boost::describe::mod_function>;

            boost::mp11::mp_for_each<Members>([this](auto descriptor) {
                this->methods_.push_back(this->MakeMethod(descriptor.name, descriptor.pointer));
            });
        }

        const std::string &Name() const override {
            return name_;
        }

        const std::vector<ServiceMethod> &Methods() const override {
            return methods_;
        }
    };

    /**
     * JSON-RPC 2.0 dispatcher over registered services. Methods are addressed
     * as "ServiceName/MethodName" with a positional params array, matching the
     * Go implementation's wire format.
     */
    class Dispatcher {
    private:
        std::map<std::string, std::shared_ptr<ServiceBase>> services_;

        json::value HandleSingle(const json::value &request) const {
            if (!request.is_object()) {
                return json::value(mcp::ErrorResponse(nullptr, mcp::ErrorCode::InvalidRequest, "Invalid Request"));
            }

            const json::object &object = request.as_object();
            const json::value *methodValue = object.if_contains("method");
            const json::value *id = object.if_contains("id");

            if (methodValue == nullptr || !methodValue->is_string()) {
                return json::value(mcp::ErrorResponse(id, mcp::ErrorCode::InvalidRequest, "Invalid Request"));
            }

            const std::string method = mcp::StringValue(*methodValue);
            const std::size_t separator = method.find('/');
            if (separator == std::string::npos) {
                return json::value(mcp::ErrorResponse(id, mcp::ErrorCode::MethodNotFound, "Method not found: " + method));
            }

            auto iterator = services_.find(method.substr(0, separator));
            const ServiceMethod *serviceMethod = iterator == services_.end()
                                                     ? nullptr
                                                     : iterator->second->Find(method.substr(separator + 1));
            if (serviceMethod == nullptr) {
                return json::value(mcp::ErrorResponse(id, mcp::ErrorCode::MethodNotFound, "Method not found: " + method));
            }

            json::array args;
            if (const json::value *params = object.if_contains("params")) {
                if (params->is_array()) {
                    for (const json::value &arg: params->as_array()) {
                        args.push_back(arg);
                    }
                } else if (!params->is_null()) {
                    return json::value(mcp::ErrorResponse(id, mcp::ErrorCode::InvalidParams, "params must be an array"));
                }
            }

            try {
                json::value result = serviceMethod->invoke(args);

                json::object response;
                response["jsonrpc"] = "2.0";
                if (id != nullptr) {
                    response["id"] = *id;
                }
                response["result"] = std::move(result);
                return response;
            } catch (const std::invalid_argument &exception) {
                return json::value(mcp::ErrorResponse(id, mcp::ErrorCode::InvalidParams, exception.what()));
            } catch (const std::exception &exception) {
                return json::value(mcp::ErrorResponse(id, mcp::ErrorCode::InternalError, exception.what()));
            }
        }

    public:
        template<class C>
        void Register(std::shared_ptr<C> object, std::string name) {
            // Copy the key before any move of name: argument evaluation
            // order is unspecified, and the Service ctor may run first.
            std::string key = name;
            services_.emplace(std::move(key),
                              std::make_shared<Service<C>>(std::move(object), std::move(name)));
        }

        const std::map<std::string, std::shared_ptr<ServiceBase>> &Services() const {
            return services_;
        }

        /**
         * Handle one request (or batch) and produce the response. Returns
         * std::nullopt for notifications and for batches containing only
         * notifications.
         */
        std::optional<json::value> Handle(const json::value &request) const {
            if (request.is_array()) {
                json::array responses;
                for (const json::value &item: request.as_array()) {
                    if (item.is_object() && !item.as_object().contains("id")) {
                        continue;
                    }
                    responses.push_back(HandleSingle(item));
                }
                if (responses.empty()) {
                    return std::nullopt;
                }
                return json::value(std::move(responses));
            }

            if (request.is_object() && !request.as_object().contains("id")) {
                // Notification: dispatch for its side effects, never reply.
                HandleSingle(request);
                return std::nullopt;
            }
            return std::optional<json::value>(HandleSingle(request));
        }
    };

    namespace detail {
        /**
         * Resolve the registered name of a member function by matching the
         * descriptor's pointer against the given one (same-type comparison is
         * well-defined; if constexpr filters out the other descriptors).
         */
        template<class C, class PMF>
        inline std::string MethodNameOf(PMF pointer) {
            std::string name;
            using Members = boost::describe::describe_members<C,
                    boost::describe::mod_public | boost::describe::mod_function>;

            boost::mp11::mp_for_each<Members>([&](auto descriptor) {
                if constexpr (std::is_same_v<typename std::decay<decltype(descriptor.pointer)>::type, PMF>) {
                    if (descriptor.pointer == pointer) {
                        name = descriptor.name;
                    }
                }
            });
            return name;
        }
    }

    /**
     * Typed JSON-RPC client bound to a service class at construction:
     *
     *   auto client = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
     *   int sum = client->Call(&IntRpc::Add, 1, 6);
     *
     * Service and method names are resolved from the class registered with
     * JSONRPC4C_REGISTER, so there are no strings to mistype and argument and
     * result types are checked at compile time.
     */
    template<class C>
    class TypedClient {
    private:
        StreamableHttpClient client_;

        static std::string ResolveServiceName(const std::string &explicitName) {
            if (!explicitName.empty()) {
                return explicitName;
            }
            return Jsonrpc4cServiceName(static_cast<const C *>(nullptr));
        }

    public:
        TypedClient(std::string host, int port, std::string service = std::string())
            : client_(ResolveServiceName(service), std::move(host), port) {
        }

        template<class R, class... A, class... Args>
        R Call(R (C::*pointer)(A...), const Args &... args) {
            return client_.template Call<R>(detail::MethodNameOf<C>(pointer), args...);
        }

        template<class R, class... A, class... Args>
        R Call(R (C::*pointer)(A...) const, const Args &... args) {
            return client_.template Call<R>(detail::MethodNameOf<C>(pointer), args...);
        }
    };
}

#endif //JSONRPC4C_SERVICE_H
