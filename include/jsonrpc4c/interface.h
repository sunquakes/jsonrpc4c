#ifndef JSONRPC4C_INTERFACE_H
#define JSONRPC4C_INTERFACE_H

#include <initializer_list>
#include <string>
#include <type_traits>
#include <utility>

#include <boost/json.hpp>

#include "jsonrpc4c/common.h"
#include "jsonrpc4c/streamable-http-client.h"

namespace jsonrpc4c {
    namespace detail {
        /**
         * Found through argument-dependent lookup: JSONRPC4C_INTERFACE emits
         * an inline Jsonrpc4cStubFor(const Interface*) next to the interface,
         * so NewClient<C>() can return the concrete stub without a global
         * registry and without requiring JSONRPC4C_INTERFACE to sit in any
         * particular namespace.
         */
        template<class C, class = void>
        struct HasStub : std::false_type {
        };
        template<class C>
        struct HasStub<C, std::void_t<decltype(Jsonrpc4cStubFor(static_cast<const C *>(nullptr)))>>
                : std::true_type {
        };
        template<class C>
        using StubOf = std::remove_pointer_t<decltype(Jsonrpc4cStubFor(static_cast<const C *>(nullptr)))>;
    }
}

#define JSONRPC4C_DETAIL_CAT_I(a, b) a##b
#define JSONRPC4C_DETAIL_CAT(a, b) JSONRPC4C_DETAIL_CAT_I(a, b)
#define JSONRPC4C_DETAIL_STRINGIZE_I(x) #x
#define JSONRPC4C_DETAIL_STRINGIZE(x) JSONRPC4C_DETAIL_STRINGIZE_I(x)
#define JSONRPC4C_DETAIL_UNPAREN(...) __VA_ARGS__
#define JSONRPC4C_DETAIL_FIRST(a, b) a
#define JSONRPC4C_DETAIL_SECOND(a, b) b
#define JSONRPC4C_DETAIL_TYPE(p) JSONRPC4C_DETAIL_FIRST p
#define JSONRPC4C_DETAIL_NAME(p) JSONRPC4C_DETAIL_SECOND p
#define JSONRPC4C_DETAIL_RET(m) JSONRPC4C_DETAIL_TUPLE3_0 m
#define JSONRPC4C_DETAIL_METHOD(m) JSONRPC4C_DETAIL_TUPLE3_1 m
#define JSONRPC4C_DETAIL_PARAMS(m) JSONRPC4C_DETAIL_PARAMS_I(JSONRPC4C_DETAIL_TUPLE3_2 m)
#define JSONRPC4C_DETAIL_PARAMS_I(...) JSONRPC4C_DETAIL_UNPAREN __VA_ARGS__
#define JSONRPC4C_DETAIL_TUPLE3_0(a, b, c) a
#define JSONRPC4C_DETAIL_TUPLE3_1(a, b, c) b
#define JSONRPC4C_DETAIL_TUPLE3_2(a, b, c) c

// Counts a variadic list; works for zero arguments without GNU extensions.
#define JSONRPC4C_DETAIL_NARG(...) \
    JSONRPC4C_DETAIL_NARG_I(__VA_ARGS__, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)
#define JSONRPC4C_DETAIL_NARG_I(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, N, ...) N

// Empty-list detection (NARG cannot tell "" from a single empty argument), so
// a method with no parameters dispatches to the _0 variants.
#define JSONRPC4C_DETAIL_HAS_COMMA(...) \
    JSONRPC4C_DETAIL_HAS_COMMA_I(__VA_ARGS__, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0)
#define JSONRPC4C_DETAIL_HAS_COMMA_I(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, _13, _14, _15, _16, N, ...) N
#define JSONRPC4C_DETAIL_TRIGGER(...) ,
#define JSONRPC4C_DETAIL_CAT5_I(a, b, c, d, e) a##b##c##d##e
#define JSONRPC4C_DETAIL_CAT5(a, b, c, d, e) JSONRPC4C_DETAIL_CAT5_I(a, b, c, d, e)
#define JSONRPC4C_DETAIL_IS_EMPTY(...) JSONRPC4C_DETAIL_IS_EMPTY_I( \
    JSONRPC4C_DETAIL_HAS_COMMA(__VA_ARGS__), \
    JSONRPC4C_DETAIL_HAS_COMMA(JSONRPC4C_DETAIL_TRIGGER __VA_ARGS__), \
    JSONRPC4C_DETAIL_HAS_COMMA(__VA_ARGS__ ()), \
    JSONRPC4C_DETAIL_HAS_COMMA(JSONRPC4C_DETAIL_TRIGGER __VA_ARGS__ ()))
#define JSONRPC4C_DETAIL_IS_EMPTY_I(a, b, c, d) \
    JSONRPC4C_DETAIL_HAS_COMMA(JSONRPC4C_DETAIL_CAT5(JSONRPC4C_DETAIL_IS_EMPTY_CASE_, a, b, c, d))
#define JSONRPC4C_DETAIL_IS_EMPTY_CASE_0001 ,
#define JSONRPC4C_DETAIL_ARITY(...) \
    JSONRPC4C_DETAIL_CAT(JSONRPC4C_DETAIL_ARITY_, JSONRPC4C_DETAIL_IS_EMPTY(__VA_ARGS__))(__VA_ARGS__)
#define JSONRPC4C_DETAIL_ARITY_1(...) 0
#define JSONRPC4C_DETAIL_ARITY_0(...) JSONRPC4C_DETAIL_NARG(__VA_ARGS__)

#define JSONRPC4C_DETAIL_FOR_EACH(M, d, ...) \
    JSONRPC4C_DETAIL_CAT(JSONRPC4C_DETAIL_FOR_EACH_, JSONRPC4C_DETAIL_NARG(__VA_ARGS__))(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_0(M, d, ...)
#define JSONRPC4C_DETAIL_FOR_EACH_1(M, d, a) M(d, a)
#define JSONRPC4C_DETAIL_FOR_EACH_2(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_1(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_3(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_2(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_4(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_3(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_5(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_4(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_6(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_5(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_7(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_6(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_8(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_7(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_9(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_8(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_10(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_9(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_11(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_10(M, d, __VA_ARGS__)
#define JSONRPC4C_DETAIL_FOR_EACH_12(M, d, a, ...) M(d, a) JSONRPC4C_DETAIL_FOR_EACH_11(M, d, __VA_ARGS__)

// Parameter list -> "Type name, Type name"; zero params yields nothing.
#define JSONRPC4C_DETAIL_DECLS(...) \
    JSONRPC4C_DETAIL_CAT(JSONRPC4C_DETAIL_DECLS_, JSONRPC4C_DETAIL_ARITY(__VA_ARGS__))(__VA_ARGS__)
#define JSONRPC4C_DETAIL_DECLS_0(...)
#define JSONRPC4C_DETAIL_DECLS_1(p) JSONRPC4C_DETAIL_TYPE(p) JSONRPC4C_DETAIL_NAME(p)
#define JSONRPC4C_DETAIL_DECLS_2(p, ...) JSONRPC4C_DETAIL_DECLS_1(p), JSONRPC4C_DETAIL_DECLS_1(__VA_ARGS__)
#define JSONRPC4C_DETAIL_DECLS_3(p, ...) JSONRPC4C_DETAIL_DECLS_1(p), JSONRPC4C_DETAIL_DECLS_2(__VA_ARGS__)
#define JSONRPC4C_DETAIL_DECLS_4(p, ...) JSONRPC4C_DETAIL_DECLS_1(p), JSONRPC4C_DETAIL_DECLS_3(__VA_ARGS__)
#define JSONRPC4C_DETAIL_DECLS_5(p, ...) JSONRPC4C_DETAIL_DECLS_1(p), JSONRPC4C_DETAIL_DECLS_4(__VA_ARGS__)
#define JSONRPC4C_DETAIL_DECLS_6(p, ...) JSONRPC4C_DETAIL_DECLS_1(p), JSONRPC4C_DETAIL_DECLS_5(__VA_ARGS__)
#define JSONRPC4C_DETAIL_DECLS_7(p, ...) JSONRPC4C_DETAIL_DECLS_1(p), JSONRPC4C_DETAIL_DECLS_6(__VA_ARGS__)
#define JSONRPC4C_DETAIL_DECLS_8(p, ...) JSONRPC4C_DETAIL_DECLS_1(p), JSONRPC4C_DETAIL_DECLS_7(__VA_ARGS__)

// Parameter list -> ", name, name"; zero params yields nothing, so the stub
// can write Call<Ret>("Method" NAMES) without a stray trailing comma.
#define JSONRPC4C_DETAIL_NAMES(...) \
    JSONRPC4C_DETAIL_CAT(JSONRPC4C_DETAIL_NAMES_, JSONRPC4C_DETAIL_ARITY(__VA_ARGS__))(__VA_ARGS__)
#define JSONRPC4C_DETAIL_NAMES_0(...)
#define JSONRPC4C_DETAIL_NAMES_1(p) , JSONRPC4C_DETAIL_NAME(p)
#define JSONRPC4C_DETAIL_NAMES_2(p, ...) , JSONRPC4C_DETAIL_NAME(p) JSONRPC4C_DETAIL_NAMES_1(__VA_ARGS__)
#define JSONRPC4C_DETAIL_NAMES_3(p, ...) , JSONRPC4C_DETAIL_NAME(p) JSONRPC4C_DETAIL_NAMES_2(__VA_ARGS__)
#define JSONRPC4C_DETAIL_NAMES_4(p, ...) , JSONRPC4C_DETAIL_NAME(p) JSONRPC4C_DETAIL_NAMES_3(__VA_ARGS__)
#define JSONRPC4C_DETAIL_NAMES_5(p, ...) , JSONRPC4C_DETAIL_NAME(p) JSONRPC4C_DETAIL_NAMES_4(__VA_ARGS__)
#define JSONRPC4C_DETAIL_NAMES_6(p, ...) , JSONRPC4C_DETAIL_NAME(p) JSONRPC4C_DETAIL_NAMES_5(__VA_ARGS__)
#define JSONRPC4C_DETAIL_NAMES_7(p, ...) , JSONRPC4C_DETAIL_NAME(p) JSONRPC4C_DETAIL_NAMES_6(__VA_ARGS__)
#define JSONRPC4C_DETAIL_NAMES_8(p, ...) , JSONRPC4C_DETAIL_NAME(p) JSONRPC4C_DETAIL_NAMES_7(__VA_ARGS__)

// Parameter list -> "{name, schema}" entries consumed by NamedSchema().
#define JSONRPC4C_DETAIL_SCHEMA_ITEMS(...) \
    JSONRPC4C_DETAIL_CAT(JSONRPC4C_DETAIL_SCHEMA_ITEMS_, JSONRPC4C_DETAIL_ARITY(__VA_ARGS__))(__VA_ARGS__)
#define JSONRPC4C_DETAIL_SCHEMA_ITEMS_0(...)
#define JSONRPC4C_DETAIL_SCHEMA_ITEM(p) \
    {JSONRPC4C_DETAIL_STRINGIZE(JSONRPC4C_DETAIL_NAME(p)), \
     ::jsonrpc4c::detail::JsonSchemaType<std::decay_t<JSONRPC4C_DETAIL_TYPE(p)>>()}
#define JSONRPC4C_DETAIL_SCHEMA_ITEMS_1(p) JSONRPC4C_DETAIL_SCHEMA_ITEM(p)
#define JSONRPC4C_DETAIL_SCHEMA_ITEMS_2(p, ...) \
    JSONRPC4C_DETAIL_SCHEMA_ITEM(p), JSONRPC4C_DETAIL_SCHEMA_ITEMS_1(__VA_ARGS__)
#define JSONRPC4C_DETAIL_SCHEMA_ITEMS_3(p, ...) \
    JSONRPC4C_DETAIL_SCHEMA_ITEM(p), JSONRPC4C_DETAIL_SCHEMA_ITEMS_2(__VA_ARGS__)
#define JSONRPC4C_DETAIL_SCHEMA_ITEMS_4(p, ...) \
    JSONRPC4C_DETAIL_SCHEMA_ITEM(p), JSONRPC4C_DETAIL_SCHEMA_ITEMS_3(__VA_ARGS__)
#define JSONRPC4C_DETAIL_SCHEMA_ITEMS_5(p, ...) \
    JSONRPC4C_DETAIL_SCHEMA_ITEM(p), JSONRPC4C_DETAIL_SCHEMA_ITEMS_4(__VA_ARGS__)
#define JSONRPC4C_DETAIL_SCHEMA_ITEMS_6(p, ...) \
    JSONRPC4C_DETAIL_SCHEMA_ITEM(p), JSONRPC4C_DETAIL_SCHEMA_ITEMS_5(__VA_ARGS__)
#define JSONRPC4C_DETAIL_SCHEMA_ITEMS_7(p, ...) \
    JSONRPC4C_DETAIL_SCHEMA_ITEM(p), JSONRPC4C_DETAIL_SCHEMA_ITEMS_6(__VA_ARGS__)
#define JSONRPC4C_DETAIL_SCHEMA_ITEMS_8(p, ...) \
    JSONRPC4C_DETAIL_SCHEMA_ITEM(p), JSONRPC4C_DETAIL_SCHEMA_ITEMS_7(__VA_ARGS__)

// One method tuple is (ReturnType, MethodName, ((Type, name), ...)).
#define JSONRPC4C_DETAIL_DECL(d, m) \
    virtual JSONRPC4C_DETAIL_RET(m) JSONRPC4C_DETAIL_METHOD(m)( \
            JSONRPC4C_DETAIL_DECLS(JSONRPC4C_DETAIL_PARAMS(m))) = 0;

#define JSONRPC4C_DETAIL_STUB(d, m) \
    JSONRPC4C_DETAIL_RET(m) JSONRPC4C_DETAIL_METHOD(m)( \
            JSONRPC4C_DETAIL_DECLS(JSONRPC4C_DETAIL_PARAMS(m))) override { \
        return client_.template Call<JSONRPC4C_DETAIL_RET(m)>( \
                JSONRPC4C_DETAIL_STRINGIZE(JSONRPC4C_DETAIL_METHOD(m)) \
                JSONRPC4C_DETAIL_NAMES(JSONRPC4C_DETAIL_PARAMS(m))); \
    }

#define JSONRPC4C_DETAIL_SCHEMA(d, m) \
    overrides[JSONRPC4C_DETAIL_STRINGIZE(d) "/" JSONRPC4C_DETAIL_STRINGIZE(JSONRPC4C_DETAIL_METHOD(m))] = \
            ::jsonrpc4c::detail::NamedSchema({JSONRPC4C_DETAIL_SCHEMA_ITEMS(JSONRPC4C_DETAIL_PARAMS(m))});

/**
 * Declare a JSON-RPC service interface plus its client stub from a single
 * source, so callers use plain method syntax with compile-time types:
 *
 *   JSONRPC4C_INTERFACE(IntRpc,
 *       (int, Add, ((int, a), (int, b))),
 *       (std::string, Greet, ((std::string, who))))
 *
 *   auto client = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
 *   int sum = client->Add(1, 6);        // wire method "IntRpc/Add"
 *   std::string hi = client->Greet("x");
 *
 * Each tuple is (return type, method name, ((param type, param name), ...));
 * use (void, Reset, ()) for a no-argument method. Parameters may be passed by
 * const reference. The generated schema uses the real parameter names, and is
 * picked up by ToolService for MCP tools/list automatically.
 */
#define JSONRPC4C_INTERFACE(Name, ...) \
    class Name { \
    public: \
        virtual ~Name() = default; \
        JSONRPC4C_DETAIL_FOR_EACH(JSONRPC4C_DETAIL_DECL, Name, __VA_ARGS__) \
    }; \
    \
    class Name##Stub : public Name { \
    public: \
        Name##Stub(std::string host, int port) \
            : client_(JSONRPC4C_DETAIL_STRINGIZE(Name), std::move(host), port) { \
        } \
        JSONRPC4C_DETAIL_FOR_EACH(JSONRPC4C_DETAIL_STUB, Name, __VA_ARGS__) \
    \
    private: \
        ::jsonrpc4c::StreamableHttpClient client_; \
    }; \
    \
    inline Name##Stub *Jsonrpc4cStubFor(const Name *) { \
        return nullptr; \
    } \
    \
    [[maybe_unused]] inline const bool Jsonrpc4cSchemaRegistered_##Name = []() { \
        std::map<std::string, boost::json::object> &overrides = ::jsonrpc4c::detail::SchemaOverrides(); \
        JSONRPC4C_DETAIL_FOR_EACH(JSONRPC4C_DETAIL_SCHEMA, Name, __VA_ARGS__) \
        return true; \
    }();

#endif //JSONRPC4C_INTERFACE_H
