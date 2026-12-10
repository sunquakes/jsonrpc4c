// rpcgen: generate a typed JSON-RPC client header from a JSON service spec.
//
//   rpcgen <service.json> <output.h>
//
// The generated header declares the abstract interface, the
// StreamableHttpClient stub (found by NewClient<Interface>() through
// Jsonrpc4cStubFor) and the MCP input schema with the declared parameter
// names. The spec looks like:
//
//   {
//     "service": "IntRpc",
//     "methods": [
//       {"name": "Add", "return": "int",
//        "params": [{"type": "int", "name": "a"}, {"type": "int", "name": "b"}]},
//       {"name": "Reset", "return": "void", "params": []}
//     ]
//   }

#include <boost/json.hpp>

#include <cctype>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace json = boost::json;

namespace {
    struct Param {
        std::string type;
        std::string name;
    };

    struct Method {
        std::string name;
        std::string ret;
        std::vector<Param> params;
    };

    struct Service {
        std::string name;
        std::vector<Method> methods;
    };

    std::string ReadFile(const std::string &path) {
        std::ifstream input(path, std::ios::binary);
        if (!input) {
            throw std::runtime_error("cannot open spec file: " + path);
        }
        std::ostringstream buffer;
        buffer << input.rdbuf();
        return buffer.str();
    }

    void CheckKeys(const json::object &object, std::initializer_list<std::string_view> allowed,
                   const std::string &context) {
        for (const json::key_value_pair &entry: object) {
            bool known = false;
            for (std::string_view key: allowed) {
                if (entry.key() == key) {
                    known = true;
                    break;
                }
            }
            if (!known) {
                throw std::runtime_error(context + ": unknown key \"" + std::string(entry.key()) + "\"");
            }
        }
    }

    const json::value &Required(const json::object &object, const std::string &key, const std::string &context) {
        const json::value *value = object.if_contains(key);
        if (value == nullptr) {
            throw std::runtime_error(context + ": missing \"" + key + "\"");
        }
        return *value;
    }

    std::string StringField(const json::value &value, const std::string &context) {
        if (!value.is_string() || value.as_string().empty()) {
            throw std::runtime_error(context + ": expected a non-empty string");
        }
        return std::string(value.as_string().c_str());
    }

    bool IsIdentifier(const std::string &text) {
        if (text.empty() || std::isdigit(static_cast<unsigned char>(text[0]))) {
            return false;
        }
        for (char c: text) {
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') {
                return false;
            }
        }
        return true;
    }

    std::string IdentifierField(const json::value &value, const std::string &context) {
        std::string text = StringField(value, context);
        if (!IsIdentifier(text)) {
            throw std::runtime_error(context + ": \"" + text + "\" is not a valid C++ identifier");
        }
        return text;
    }

    Service ParseService(const json::value &root) {
        if (!root.is_object()) {
            throw std::runtime_error("spec: expected a JSON object");
        }
        const json::object &object = root.as_object();
        CheckKeys(object, {"service", "methods"}, "spec");

        Service service;
        service.name = IdentifierField(Required(object, "service", "spec"), "spec.service");

        const json::value &methods = Required(object, "methods", "spec");
        if (!methods.is_array()) {
            throw std::runtime_error("spec.methods: expected an array");
        }

        for (const json::value &methodValue: methods.as_array()) {
            const std::string context = "spec.methods[" + std::to_string(service.methods.size()) + "]";
            if (!methodValue.is_object()) {
                throw std::runtime_error(context + ": expected an object");
            }
            const json::object &methodObject = methodValue.as_object();
            CheckKeys(methodObject, {"name", "return", "params"}, context);

            Method method;
            method.name = IdentifierField(Required(methodObject, "name", context), context + ".name");
            method.ret = StringField(Required(methodObject, "return", context), context + ".return");
            if (method.ret.find('\n') != std::string::npos) {
                throw std::runtime_error(context + ".return: must be a single line");
            }

            if (const json::value *params = methodObject.if_contains("params")) {
                if (!params->is_array()) {
                    throw std::runtime_error(context + ".params: expected an array");
                }
                for (const json::value &paramValue: params->as_array()) {
                    const std::string paramContext =
                            context + ".params[" + std::to_string(method.params.size()) + "]";
                    if (!paramValue.is_object()) {
                        throw std::runtime_error(paramContext + ": expected an object");
                    }
                    const json::object &paramObject = paramValue.as_object();
                    CheckKeys(paramObject, {"type", "name"}, paramContext);

                    Param param;
                    param.type = StringField(Required(paramObject, "type", paramContext), paramContext + ".type");
                    param.name = IdentifierField(Required(paramObject, "name", paramContext),
                                                 paramContext + ".name");
                    for (const Param &existing: method.params) {
                        if (existing.name == param.name) {
                            throw std::runtime_error(paramContext + ": duplicate parameter \"" + param.name + "\"");
                        }
                    }
                    method.params.push_back(std::move(param));
                }
            }

            for (const Method &existing: service.methods) {
                if (existing.name == method.name) {
                    throw std::runtime_error(context + ": duplicate method \"" + method.name + "\"");
                }
            }
            service.methods.push_back(std::move(method));
        }
        return service;
    }

    std::string UpperSnake(const std::string &text) {
        std::string out;
        for (char c: text) {
            if (std::isalnum(static_cast<unsigned char>(c))) {
                out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
            } else {
                out.push_back('_');
            }
        }
        return out;
    }

    std::string Decls(const Method &method) {
        std::string out;
        for (std::size_t i = 0; i < method.params.size(); ++i) {
            if (i != 0) {
                out += ", ";
            }
            out += method.params[i].type + " " + method.params[i].name;
        }
        return out;
    }

    std::string Names(const Method &method) {
        std::string out;
        for (const Param &param: method.params) {
            out += ", " + param.name;
        }
        return out;
    }

    void WriteSchema(std::ostringstream &out, const Service &service, const Method &method) {
        out << "    overrides[\"" << service.name << "/" << method.name
                << "\"] = ::jsonrpc4c::detail::NamedSchema({";
        if (method.params.empty()) {
            out << "});\n";
            return;
        }
        out << "\n";
        for (std::size_t i = 0; i < method.params.size(); ++i) {
            const Param &param = method.params[i];
            out << "            {\"" << param.name << "\", ::jsonrpc4c::detail::JsonSchemaType<std::decay_t<"
                    << param.type << ">>()}";
            out << (i + 1 == method.params.size() ? "});\n" : ",\n");
        }
    }

    std::string Generate(const Service &service) {
        const std::string guard = "JSONRPC4C_GENERATED_" + UpperSnake(service.name) + "_CLIENT_H";

        std::ostringstream out;
        out << "// Generated by jsonrpc4c rpcgen. Do not edit.\n";
        out << "#ifndef " << guard << "\n";
        out << "#define " << guard << "\n\n";
        out << "#include <map>\n";
        out << "#include <string>\n";
        out << "#include <type_traits>\n";
        out << "#include <utility>\n\n";
        out << "#include \"jsonrpc4c/common.h\"\n";
        out << "#include \"jsonrpc4c/streamable-http-client.h\"\n\n";

        out << "class " << service.name << " {\n";
        out << "public:\n";
        out << "    virtual ~" << service.name << "() = default;\n";
        for (const Method &method: service.methods) {
            out << "\n    virtual " << method.ret << " " << method.name << "(" << Decls(method) << ") = 0;\n";
        }
        out << "};\n\n";

        out << "class " << service.name << "Stub : public " << service.name << " {\n";
        out << "public:\n";
        out << "    " << service.name << "Stub(std::string host, int port)\n";
        out << "            : client_(\"" << service.name << "\", std::move(host), port) {\n";
        out << "    }\n";
        for (const Method &method: service.methods) {
            out << "\n    " << method.ret << " " << method.name << "(" << Decls(method) << ") override {\n";
            out << "        return client_.template Call<" << method.ret << ">(\"" << method.name << "\""
                    << Names(method) << ");\n";
            out << "    }\n";
        }
        out << "\nprivate:\n";
        out << "    ::jsonrpc4c::StreamableHttpClient client_;\n";
        out << "};\n\n";

        out << "inline " << service.name << "Stub *Jsonrpc4cStubFor(const " << service.name << " *) {\n";
        out << "    return nullptr;\n";
        out << "}\n\n";

        out << "[[maybe_unused]] inline const bool Jsonrpc4cSchemaRegistered_" << service.name << " = []() {\n";
        out << "    std::map<std::string, boost::json::object> &overrides = "
                "::jsonrpc4c::detail::SchemaOverrides();\n";
        for (const Method &method: service.methods) {
            WriteSchema(out, service, method);
        }
        out << "    return true;\n";
        out << "}();\n\n";

        out << "#endif //" << guard << "\n";
        return out.str();
    }
}

int main(int argc, char **argv) {
    if (argc != 3) {
        std::cerr << "usage: rpcgen <service.json> <output.h>\n";
        return 2;
    }

    try {
        const json::value root = json::parse(ReadFile(argv[1]));
        const Service service = ParseService(root);

        std::ofstream output(argv[2], std::ios::binary);
        if (!output) {
            throw std::runtime_error(std::string("cannot open output file: ") + argv[2]);
        }
        output << Generate(service);
        if (!output) {
            throw std::runtime_error(std::string("failed to write output file: ") + argv[2]);
        }
    } catch (const std::exception &exception) {
        std::cerr << "rpcgen: " << exception.what() << "\n";
        return 1;
    }
    return 0;
}
