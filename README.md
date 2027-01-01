# CtorWire

[![ci](https://github.com/kidoz/ctorwire/actions/workflows/ci.yml/badge.svg)](https://github.com/kidoz/ctorwire/actions/workflows/ci.yml)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C.svg)](https://en.cppreference.com/w/cpp/23)
[![Meson](https://img.shields.io/badge/build-Meson-00a98f.svg)](https://mesonbuild.com/)
[![header-only](https://img.shields.io/badge/library-header--only-blue.svg)](include/ctorwire/ctorwire.hpp)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

A small, strict, header-only **constructor-first dependency injection** library for **C++23**, built with **Meson**.

CtorWire wires dependencies through constructors using explicit type traits — no macros, no global registries, no fake reflection, no service locators.

## Why explicit dependency traits?

C++23 has no standard static reflection. CtorWire does **not** pretend to discover constructors automatically. Instead, you declare each constructable type's dependencies explicitly:

```cpp
template <>
struct ctorwire::dependencies<App> {
  using type = ctorwire::types<std::shared_ptr<ILogger>>;
};
```

This is intentional. It avoids fragile constructor probing, gives much clearer diagnostics, and keeps the implementation tiny.

## Quick start

```cpp
#include <ctorwire/ctorwire.hpp>

#include <memory>
#include <print>
#include <string_view>
#include <utility>

struct ILogger {
  virtual ~ILogger() = default;
  virtual void log(std::string_view message) = 0;
};

struct ConsoleLogger final : ILogger {
  void log(std::string_view message) override { std::println("{}", message); }
};

struct App {
  explicit App(std::shared_ptr<ILogger> logger) : logger_{std::move(logger)} {}
  void run() { logger_->log("ready"); }

private:
  std::shared_ptr<ILogger> logger_;
};

template <>
struct ctorwire::dependencies<App> {
  using type = ctorwire::types<std::shared_ptr<ILogger>>;
};

int main() {
  auto injector = ctorwire::make_injector(
      ctorwire::bind<ILogger>().to<ConsoleLogger>().as_singleton());

  auto app = injector.create<App>();
  app.run();
}
```

## Public API

```cpp
namespace ctorwire {

template <typename... Ts> struct types;
template <typename T>     struct dependencies;        // user-specializable, defaults to types<>
template <typename T>     using  dependencies_t = typename dependencies<T>::type;

enum class lifetime : std::uint8_t { transient, singleton, scoped };

template <typename Service, typename Label = void> auto bind();
//   .to<Impl>()             -> binding with target (then .as_singleton/.as_transient/.as_scoped)
//   .to_ref(Impl& instance) -> non-owning reference binding (caller owns the instance)

template <typename Service, typename Impl>
auto bind_one_of();                                   // auto-labeled binding (label = Impl); collect via resolve_all<I>()

template <typename Service, typename Label = void>
auto bind_many();                                     // multi-binding builder; chain .to<A>(), .to_singleton<B>(), .to_scoped<C>()

template <typename Service, typename Label = void, typename Callable>
auto factory(Callable&& callable);                    // factory binding (callable runs every resolve)

template <typename Service, typename Label = void, typename Callable>
auto memoized_factory(Callable&& callable);           // factory binding cached after first resolve (call_once)

template <typename Service, typename Label = void>
auto instance(Service value);                         // value-instance binding

template <typename Label, typename T> struct named;   // dependency-trait wrapper for tagged resolves

template <typename... Bindings>
auto make_injector(Bindings&&... bindings);           // -> injector<...>

template <typename Parent, typename... Bindings>
auto make_child_injector(Parent& parent, Bindings&&...); // child injector with parent fallback

class scope;                                          // per-scope cache for scoped bindings

struct error;                                         // runtime error: { message, source_location }
struct binding_descriptor;                            // constexpr snapshot for static visualization

using resolution_logger =
    std::function<void(std::string_view type_name, std::string_view operation)>;

// injector<...>  /  child_injector<Parent, ...>
//   create<T>()                                  -> T              (deps trait)
//   resolve<T>()                                 -> T              (instance or factory, otherwise deps)
//   resolve<std::shared_ptr<I>>()                -> shared_ptr<I>  (one explicit binding or auto-construct)
//   resolve<std::unique_ptr<I>>()                -> unique_ptr<I>  (as_unique or factory, otherwise auto-construct)
//   resolve<std::weak_ptr<I>>()                  -> weak_ptr<I>    (explicit weak binding or view of a shared handle)
//   resolve<std::vector<std::shared_ptr<I>>>()   -> vector<shared_ptr<I>>  (bind_many, instance or factory)
//   resolve<named<Label, T>>()                   -> T              (label-disambiguated)
//   resolve_or<T>(fallback)                      -> T              (returns fallback on resolution failure)
//   create_or<T>(fallback)                       -> T              (returns fallback on resolution failure)
//   resolve_all<I>()                             -> vector<shared_ptr<I>>  (shared handles and collections across labels)
//   resolve_filtered<I>(predicate)               -> vector<shared_ptr<I>>  (filter resolve_all)
//   fold_resolve<I>(init, op)                    -> Acc                    (fold across resolve_all)
//   try_resolve<T>() / try_create<T>()           -> std::expected<T, error>
//   enter_scope(scope&)                          -> RAII scope guard for scoped bindings
//   set_resolution_logger(fn) / clear_resolution_logger()
//   set_memory_resource(mr) / clear_memory_resource() / memory_resource()
//   describe()                                   -> std::array<binding_descriptor, N>  (constexpr)

std::string format_describe(std::span<const binding_descriptor> descriptors);
std::string render_dot(std::span<const binding_descriptor> descriptors);
std::string render_mermaid(std::span<const binding_descriptor> descriptors);

}
```

Register at most one matching binding per request type and label in each injector. CtorWire checks conflicts when the injector type is instantiated, including registrations used only through `resolve_all`. Use distinct labels or `bind_many` for multiple implementations.

CtorWire resolves declared dependencies from left to right for value, shared and unique construction. A constructor can consume an immovable dependency through a const reference. A temporary dependency lives through the constructor call only. Copy the data or retain an owning handle if you need it later.

## Lifetimes

| Lifetime    | Behavior                                                                              |
|-------------|---------------------------------------------------------------------------------------|
| `transient` | a fresh instance is constructed each `resolve`                                        |
| `singleton` | one instance per injector, lazily constructed and reused on every resolve             |
| `scoped`    | one instance per active `scope`; each new scope produces a fresh instance             |

Singleton storage lives inside the binding object (held by the `injector`), so there is no global mutable registry and no dangling-reference risk for resolved `shared_ptr`s — the `shared_ptr` keeps the instance alive even after the injector goes away.

Each scoped binding has its own cache slot in a `ctorwire::scope`, even when multiple injectors or multi-binding entries use the same implementation. A scope retains its cached instances until you clear or destroy it. `ctorwire::scope` is non-copyable and non-movable so its cache address stays stable. Keep the scope and injector alive for the lifetime of the guard. Activate one with `injector.enter_scope(s)` (RAII guard); resolving a scoped binding without an active scope throws and is reported as a `ctorwire::error` if you use `try_resolve`.

Guards track active scopes through an intrusive list: destroying guards out of order is safe and leaves the remaining active scopes linked correctly. `exit_scope()` unlinks and deactivates the most recently entered still-active guard without destroying its guard object, so that guard's destructor later does nothing; calling `exit_scope()` when no scope is active is a safe no-op.

For a child injector, a scoped binding resolved through the child uses the nearest active scope found starting at the requesting child and walking up its ancestors — for both child-owned and ancestor-owned scoped bindings. If no scope is active anywhere in that chain, scoped resolution throws.

Scoped lookup is live for the requesting injector. A factory that calls `enter_scope` and then `resolver.resolve` of a scoped service sees the newly entered scope, matching a top-level `injector.resolve` of the same service.

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::bind<ISession>().to<Session>().as_scoped());

ctorwire::scope request;
auto guard = injector.enter_scope(request);
auto a = injector.resolve<std::shared_ptr<ISession>>();
auto b = injector.resolve<std::shared_ptr<ISession>>();
// a == b within this scope; a different scope yields a different instance.
```

**Scoped dependencies in cached services.** A singleton or memoized factory could accidentally retain the first request's state. During initialization, CtorWire rejects any scoped lookup on the same thread, including indirect requests, cache hits and calls through another injector. It throws `std::runtime_error` with `ctorwire: scoped dependency during singleton or memoized factory initialization`. A failed initialization can retry. Make the consumer scoped or pass request data to its methods instead. This check covers CtorWire lookups only. Callers remain responsible for handles captured outside resolution.

Creating a singleton or scoped binding allocates internal state and can throw `std::bad_alloc`. The service itself is still created lazily.

**Thread safety.** Singleton bindings use `std::call_once`, so concurrent `resolve` calls are guaranteed to construct the underlying instance exactly once. Memoized factories use the same initialization mechanism. Other paths (transient, scoped, ordinary factory, instance, ref) and the scope cache are not internally synchronized — synchronize externally if you mutate scope state or share a child injector across threads.

## Factories

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::factory<Config>([] {
      return Config{.path = "app.toml"};
    }),
    ctorwire::factory<Service>([](auto& resolver) {
      return Service{resolver.template resolve<Config>()};
    }));
```

Factories may be zero-argument or take the resolver by reference. If a callable supports both forms, the resolver-aware form is preferred. The `resolver` argument is a lightweight view supporting `resolve<T>()`, `create<T>()`, `construct_shared<Impl>()`, and `construct_unique<Impl>()` (not `resolve_all` or `try_resolve`). The resolver borrows the current call's state. It cannot be copied or moved. Use it synchronously within the callback and never retain its address or a reference to it.

An exact `factory<S>` registration supplies `resolve<S>()`, including `std::unique_ptr<I>`, `std::weak_ptr<I>` and `std::vector<std::shared_ptr<I>>`. For example, use `factory<std::unique_ptr<I>>` to create a fresh owner on each call. Registering both that factory and `as_unique()` for the same label is a compile-time error.

## Value-instance bindings

`ctorwire::instance<S>(value)` requires a copy-constructible service. Each `resolve<S>()` returns a copy. A registered `shared_ptr` can refer to a forward-declared service.

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::instance<Config>(Config{.path = "fixed.toml"}),
    ctorwire::instance<std::shared_ptr<ILogger>>(std::make_shared<ConsoleLogger>()));

auto cfg = injector.resolve<Config>();                      // returns a copy of the fixed Config
auto log = injector.resolve<std::shared_ptr<ILogger>>();    // returns the same shared_ptr each time
```

## Non-owning reference bindings

`bind<I>().to_ref(impl_instance)` binds an interface to an existing object owned outside of the injector. The binding keeps one `std::shared_ptr` control block with a no-op deleter and copies that handle on each resolve. The deleter does not delete the object. `resolve<std::weak_ptr<I>>()` stays valid while the injector (or any copied handle) keeps that control block alive.

```cpp
ConsoleLogger logger;  // lives at least as long as the injector
auto injector = ctorwire::make_injector(ctorwire::bind<ILogger>().to_ref(logger));
auto handle = injector.resolve<std::shared_ptr<ILogger>>();
// handle.get() == &logger; the binding and handle share one control block
```

The referenced object must outlive the injector and every resolved `shared_ptr` or `weak_ptr`. CtorWire does not extend the object's lifetime.

## Multi-bindings (plugin-style collections)

`bind_many<I>().to<A>().to<B>().to<C>()` registers a collection of implementations for an interface. Resolve them as `std::vector<std::shared_ptr<I>>`:

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::bind_many<IPlugin>().to<PluginA>().to<PluginB>().to<PluginC>());

auto plugins = injector.resolve<std::vector<std::shared_ptr<IPlugin>>>();
for (auto& p : plugins) {
  p->run();
}
```

Each implementation supports its own lifetime via the chain methods:

| Method                   | Per-impl lifetime |
|--------------------------|-------------------|
| `.to<X>()`               | transient (default) |
| `.to_singleton<X>()`     | singleton — one instance per multi-binding, lazy + thread-safe |
| `.to_scoped<X>()`        | scoped to the active `ctorwire::scope` |

An explicit vector instance or factory can supply the collection in place of `bind_many`. If no collection binding matches the request and label, resolution returns an empty vector.

## weak_ptr resolution

An explicit weak instance or factory with the requested label takes precedence, including one inherited from a parent. Otherwise, resolving `std::weak_ptr<I>` returns a non-owning view of the corresponding `shared_ptr<I>`. Useful for breaking shared-ownership cycles between application objects (consumer holds `weak_ptr`, producer keeps the singleton alive):

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::bind<ICache>().to<InMemoryCache>().as_singleton());

std::weak_ptr<ICache> w = injector.resolve<std::weak_ptr<ICache>>();
if (auto cache = w.lock()) {
  cache->generation();
}
```

The weak ref is alive as long as the injector keeps the singleton alive. In the scoped case, the `scope` cache retains the instance until `scope::clear()` or scope destruction, so the weak ref can still lock after `exit_scope()` until the scope cache is cleared or destroyed. For `to_ref`, a successful `lock()` only establishes that the control block is alive. The caller must keep the referenced object alive for the injector and every handle. For `instance<std::shared_ptr<I>>` the weak ref lives as long as the external `shared_ptr` (or binding copy); for `factory<std::shared_ptr<I>>` it depends on how long the factory's returned handle lives. Resolving `weak_ptr<I>` against a transient binding yields an immediately-expired weak ref — that's a misuse and is documented as such.

## Predicate-driven aggregation

Two helpers built on top of `resolve_all<I>()`:

- `resolve_filtered<I>(predicate)` — returns the subset for which `predicate(shared_ptr<I>)` is true.
- `fold_resolve<I>(init, op)` — folds `op(acc, shared_ptr<I>)` across every contribution.

```cpp
auto enabled = injector.resolve_filtered<IPlugin>(
    [](const std::shared_ptr<IPlugin>& p) { return p->is_enabled(); });

const int total_weight = injector.fold_resolve<IPlugin>(
    0, [](int acc, const std::shared_ptr<IPlugin>& p) { return acc + p->weight(); });
```

## Memoized factory

`memoized_factory<S>(callable)` is a factory binding that caches its result via `std::call_once`. Subsequent resolves return a copy of the cached value without invoking the callable again:

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::memoized_factory<Config>([] {
      return load_config_from_disk();          // runs exactly once, even concurrently
    }));

auto cfg1 = injector.resolve<Config>();
auto cfg2 = injector.resolve<Config>();        // returns a copy of cfg1, no second call
```

Service must be copy-constructible. The cache uses `std::call_once`, so concurrent first-resolves are safe.

## unique_ptr resolution

`bind<I>().to<Impl>().as_unique()` resolves through `std::unique_ptr<I>` — each call yields a fresh owner. Plain concrete types can be auto-constructed via `resolve<std::unique_ptr<Concrete>>()` without an explicit binding:

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::bind<IHandler>().to<DefaultHandler>().as_unique());

std::unique_ptr<IHandler> h1 = injector.resolve<std::unique_ptr<IHandler>>();
std::unique_ptr<IHandler> h2 = injector.resolve<std::unique_ptr<IHandler>>();
// h1 and h2 are independent owners.
```

Named labels apply to `as_unique` exactly like `as_singleton` / `as_transient`, so `bind<I, Tag>().to<Impl>().as_unique()` plus `resolve<named<Tag, std::unique_ptr<I>>>()` is supported.

## Pluggable allocator

For embedded targets or custom arenas, `injector::set_memory_resource(std::pmr::memory_resource*)` routes injector-constructed shared services through `std::allocate_shared` with a `std::pmr::polymorphic_allocator<T>`. Child injectors inherit the parent resource when their own is unset. Caller-supplied handles, factory allocations, reference bindings and internal bookkeeping use their own allocators.

```cpp
std::pmr::monotonic_buffer_resource arena{4096};
auto injector = ctorwire::make_injector(
    ctorwire::bind<IService>().to<Service>().as_singleton());
injector.set_memory_resource(&arena);
auto svc = injector.resolve<std::shared_ptr<IService>>(); // allocated from `arena`
```

The memory resource must outlive every `shared_ptr` and `weak_ptr` associated with its allocations, including handles in scope caches and singleton bindings. Even an expired weak reference can retain the control block. Release all handles and caches before destroying or resetting the resource. In the example above the `shared_ptr` and the injector are destroyed first because they are declared after the arena.

`unique_ptr` paths still use the default allocator (no clean way to type-erase the deleter without changing user-visible types). If you need pmr-allocated unique pointers, build them manually with `std::pmr::polymorphic_allocator::new_object` and a custom deleter.

## Named (tagged) bindings

For multiple distinct implementations of the same interface — e.g. primary vs. replica database, request-scoped vs. session-scoped logger — use a label type to disambiguate:

```cpp
struct Primary {};
struct Replica {};

auto injector = ctorwire::make_injector(
    ctorwire::bind<IDb, Primary>().to<PostgresDb>().as_singleton(),
    ctorwire::bind<IDb, Replica>().to<RedisDb>().as_singleton());

auto primary = injector.resolve<ctorwire::named<Primary, std::shared_ptr<IDb>>>();
auto replica = injector.resolve<ctorwire::named<Replica, std::shared_ptr<IDb>>>();
```

`try_resolve<named<Label, T>>()` returns `std::expected<T, error>`, and `resolve_or<named<Label, T>>(fallback)` accepts a fallback of type `T`. A named factory can depend on another label of the same type.

Labels work the same way for `factory<…, Label>(…)`, `instance<…, Label>(…)`, and `bind_many<…, Label>()`. To request a labeled dependency through the dependencies trait, wrap it in `ctorwire::named<Label, T>` — the constructor still takes `T`:

```cpp
struct App;

template <>
struct ctorwire::dependencies<App> {
  using type = ctorwire::types<ctorwire::named<Primary, std::shared_ptr<IDb>>,
                               ctorwire::named<Replica, std::shared_ptr<IDb>>>;
};

struct App {
  App(std::shared_ptr<IDb> primary, std::shared_ptr<IDb> replica);
};
```

## Auto-named bindings (`bind_one_of`)

When you have multiple implementations of an interface and the only thing distinguishing them is the implementation type itself, `bind_one_of<I, Impl>()` registers a binding using `Impl` as its own label — no need to invent tag types. Collect every contribution with `resolve_all<I>()`:

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::bind_one_of<IPlugin, AuthPlugin>().as_singleton(),
    ctorwire::bind_one_of<IPlugin, MetricsPlugin>().as_singleton(),
    ctorwire::bind_one_of<IPlugin, AuditPlugin>().as_transient());

auto plugins = injector.resolve_all<IPlugin>();  // shared services across labels
```

`resolve_all<I>()` combines registrations for `shared_ptr<I>` and `vector<shared_ptr<I>>` across all labels. This includes `to` bindings with shared ownership, `to_ref`, matching instances and factories, and `bind_many<I>`. Each collection contributes its elements in order. Parent contributions come first, followed by the child's registrations.

## Fallback resolves (`resolve_or` / `create_or`)

`resolve_or<T>(fallback)` and `create_or<T>(fallback)` catch exceptions thrown during resolution and return the supplied fallback. These operations are `noexcept` when their result type is nothrow move-constructible. Otherwise, an exception transferring the fallback propagates to the caller.

```cpp
auto config = injector.resolve_or<Config>(Config{.path = "defaults.toml"});
auto server = injector.create_or<Server>(Server{/* safe defaults */});
```

These are useful at startup paths where you'd rather degrade gracefully than abort. For richer error reporting, prefer `try_resolve<T>` / `try_create<T>` — they return `std::expected<T, error>` with a message and source location.

## Resolution logger

For debugging or observability, install a `resolution_logger` on an injector to receive a callback for every top-level `resolve` / `create`:

```cpp
injector.set_resolution_logger([](std::string_view type_name, std::string_view op) {
  std::println(stderr, "[ctorwire] {} {}", op, type_name);
});

// ... call resolve / create as usual ...

injector.clear_resolution_logger();
```

The callback receives a human-readable type spelling (extracted from `__PRETTY_FUNCTION__` / `__FUNCSIG__`, no mangling) and the operation literal `"resolve"` or `"create"`. The logger is per-injector; child injectors maintain their own.

### Graph-aware error messages

`try_resolve<T>()` and `try_create<T>()` wrap thrown exceptions in `std::expected<T, error>` with a message starting `ctorwire: resolve failed for <T>: ` or `ctorwire: create failed for <T>: ` (using the pretty type name of `T`). The message also appends `format_describe` output so the failure shows both the requested type and the bindings the injector actually has:

```text
ctorwire: resolve failed for Throwing: Throwing ctor exploded
Available bindings:
  to  Plain -> Plain  [transient]
  factory  Config -> <n/a>  [transient]
```

This is purely additive — `try_resolve<T>` continues to set `error::location` to the call-site `std::source_location` and exposes `error::message` as a `std::string`.

## Static dependency graph (`describe`)

`injector::describe()` is a `constexpr` member that returns `std::array<binding_descriptor, N>` describing every binding by `kind`, `service`, `impl`, `label` and `lifetime`. Tools can walk the array at compile time or runtime to render a graph, generate documentation, or assert invariants:

```cpp
constexpr auto graph = decltype(injector)::describe();
for (const auto& b : graph) {
  std::println("{:<8} {} -> {} ({}, label={})",
               b.kind, b.service, b.impl, b.lifetime, b.label);
}
```

Sample output:

```
to       ILogger -> ConsoleLogger (singleton, label=void)
factory  Config  -> <n/a>         (transient, label=void)
multi    IPlugin -> AuthPlugin    (singleton, label=void)
multi    IPlugin -> AuditPlugin   (scoped, label=void)
```

Each nonempty `bind_many` contributes one descriptor per entry in registration order. An empty collection contributes a single `<empty>` descriptor with lifetime `n/a`. Memoized factories report lifetime `memoized`. A child describes its own registrations.

Type-name fields are `std::string_view` slices into compiler-generated strings with static storage duration; fixed literals such as `kind` and `lifetime` are string literals, so `describe()` performs no heap allocations. `format_describe` formats each descriptor as `  <kind>  <service> -> <impl>  [<lifetime>]` plus an optional `, label=<label>` suffix.

### Render the graph as DOT or Mermaid

`render_dot(std::span<const binding_descriptor>)` and `render_mermaid(std::span<const binding_descriptor>)` turn the descriptor array into a copy-pasteable diagram for visualization tools. Quotes and backslashes inside fields are escaped:

```cpp
constexpr auto graph = decltype(injector)::describe();
std::println("{}", ctorwire::render_dot(graph));
std::println("{}", ctorwire::render_mermaid(graph));
```

DOT output:

```dot
digraph ctorwire {
  rankdir=LR;
  node [shape=box];
  "ILogger" -> "ConsoleLogger" [label="to / singleton"];
  "Config" -> "<n/a>" [label="factory / transient"];
}
```

Mermaid output (drop straight into Markdown / MkDocs / GitHub README):

```mermaid
flowchart LR
  n0s["ILogger"] -->|"to / singleton"| n0i["ConsoleLogger"]
  n1s["Config"] -->|"factory / transient"| n1i["<n/a>"]
```

Note: GitHub's Mermaid parser treats `<` and `>` inside node labels as HTML and refuses to render the block. The block above shows exact renderer output; when pasting output that contains `<n/a>` / `<empty>` / template parameters, replace `<` `>` with `&lt;` `&gt;` (or with parentheses) before committing.

## Hierarchical (parent / child) injectors

`make_child_injector(parent, bindings...)` returns a `child_injector` that forwards unmatched resolves to its parent. Child bindings shadow parent bindings of the same service, so child injectors are a clean way to scope per-request, per-test, or per-feature overrides:

```cpp
auto root = ctorwire::make_injector(
    ctorwire::bind<IClock>().to<SystemClock>().as_singleton(),
    ctorwire::bind<ILogger>().to<ConsoleLogger>().as_singleton());

auto request = ctorwire::make_child_injector(
    root,
    ctorwire::bind<ILogger>().to<RequestScopedLogger>().as_scoped());

ctorwire::scope request_scope;
auto guard = request.enter_scope(request_scope);
auto logger = request.resolve<std::shared_ptr<ILogger>>();  // child override
auto clock  = request.resolve<std::shared_ptr<IClock>>();   // falls through to root
```

Child injectors compose. Explicit ancestor bindings resolve in the injector that owns them. If no injector binds a concrete type, the requesting child constructs it locally for value, `shared_ptr` and `unique_ptr` requests. Its dependencies see the child overrides. Scoped bindings resolved through the child (including ancestor-owned scoped bindings) use the nearest active scope starting at the requesting child and walking up its parent chain.

`resolve<T>()` for a value uses an ancestor `instance<T>` or `factory<T>` when one exists, including through nested children. When no ancestor provides `T`, the child constructs `T` from `dependencies<T>`, so constructor arguments see the child's overrides. `create<T>()` always constructs in the child and does not consult ancestor factories.

`injector` and `child_injector` are immovable. `make_injector` and `make_child_injector` still initialize a local directly. A child stores its parent's address, and a scope guard stores the injector's address.

## Fallible resolution

`try_resolve<T>()` and `try_create<T>()` wrap their counterparts in `std::expected<T, ctorwire::error>` and capture both `std::exception::what()` and the call-site `std::source_location`:

```cpp
auto result = injector.try_resolve<std::shared_ptr<ISession>>();
if (!result) {
  std::println("resolve failed at {}: {}",
               result.error().location.file_name(),
               result.error().message);
}
```

## Diagnostics

Compile-time issues surface as `static_assert` messages prefixed with `ctorwire:`:

```text
ctorwire: implementation type must derive from service type
ctorwire: service type with derived implementation must have a virtual destructor
ctorwire: type is not constructible from declared dependencies
ctorwire: implementation is not constructible from declared dependencies
ctorwire: more than one binding matches requested service type
ctorwire: more than one factory binding matches requested service type
ctorwire: more than one instance binding matches requested service type
ctorwire: more than one reference binding matches requested service type
ctorwire: cannot have both instance and factory binding for the same service
ctorwire: conflicting bindings for the same service
ctorwire: factory callable must be invocable as f() or f(resolver&)
ctorwire: no binding found for requested service type
ctorwire: no unique binding found for requested service type
ctorwire: dependency cycle detected
ctorwire: more than one multi-binding matches requested service type
ctorwire: more than one unique binding matches requested service type
ctorwire: to_ref implementation type must derive from service type
ctorwire: instance requires a copy-constructible service type
ctorwire: memoized_factory requires a copy-constructible service type
```

The 23 compile-fail tests in `tests/compile_fail/` cover all 19 diagnostic messages. Each message has at least one matching `EXPECT-ERROR` case registered in `tests/meson.build`.

Calling `resolve` or `create` again on the same injector for a service already being resolved at top level on the same thread — including `resolve<std::shared_ptr<I>>()`, `resolve<std::unique_ptr<I>>()`, `resolve<std::weak_ptr<I>>()`, and `resolve_all<I>()` for that same `I` — throws `std::runtime_error` with `ctorwire: dependency cycle detected`. Child `resolve_all<I>()` marks ancestor injectors busy for `I` while it collects their contributions. The same runtime error is thrown for indirect reentry during singleton or memoized initialization on that thread, and for cross-injector `resolve`/`create` cycles that revisit an already-active injector and service. Independent injectors resolving the same type on one thread do not trigger a false cycle. After a throwing initialization or cycle failure, a later call may retry. Declared dependency cycles in `dependencies` and `resolve`/`create` chains are still compile-time `static_assert`s.

Resolving `std::shared_ptr<Concrete>` with no matching binding or factory constructs `Concrete` through its declared `dependencies<Concrete>` list. Resolving `std::shared_ptr<I>` for an abstract interface with no matching binding fails at compile time with `ctorwire: no binding found for requested service type`; `std::unique_ptr<I>` without an `as_unique` binding or matching factory fails with `ctorwire: no unique binding found for requested service type`.

`try_resolve<T>` and `try_create<T>` return runtime errors such as constructor exceptions, missing scopes and forbidden scoped dependencies through `std::expected<T, ctorwire::error>`. Allocating the error message itself can throw `std::bad_alloc`.

## Build

Use Meson 1.3 or newer, Ninja, and a C++23 toolchain with `std::expected` and `std::print`. Tests require Python 3. On Ubuntu 24.04 the CI toolchains are GCC 14 and Clang 20 with the GCC 14 standard library.

```sh
meson setup build
meson compile -C build
meson test -C build
```

Format check:

```sh
scripts/check-format.sh
```

clang-tidy (after a build directory exists):

```sh
python3 scripts/run-clang-tidy.py build
```

Sanitizer build (`UBSAN_OPTIONS=halt_on_error=1` makes UB fail tests instead of only printing to stderr):

```sh
meson setup build-asan-ubsan -Db_sanitize=address,undefined -Dbuildtype=debug
meson compile -C build-asan-ubsan
UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 meson test -C build-asan-ubsan
```

Leak detection (`ASAN_OPTIONS=detect_leaks=1`) works on Linux CI; Apple clang's ASan runtime on macOS does not support LeakSanitizer. If ASan conflicts with `b_lundef` for shared-library targets on Clang, add `-Db_lundef=false`.

### Meson options

| Option                | Default | Description                            |
|-----------------------|---------|----------------------------------------|
| `build_tests`         | `true`  | Build the test suite (Catch2 v3)       |
| `build_examples`      | `true`  | Build the examples                     |
| `enable_clang_tidy`   | `false` | Adds the `clang-tidy` run target |
| `enable_format_check` | `false` | Adds the `format-check` run target     |

### Tests

Tests use **Catch2 v3** via Meson WrapDB (`subprojects/catch2.wrap`). Meson downloads and builds Catch2 automatically the first time you configure. `meson test` runs 50 tests when `build_tests=true` and `build_examples=true` (defaults): 24 Catch2 suites, 23 compile-fail checks, and 3 example smoke runs.

## Consume CtorWire

CtorWire is header-only; whichever route you pick only adds an include path and a C++23 requirement.

### Meson

Vendor this repository as `subprojects/ctorwire`. The build file calls `meson.override_dependency('ctorwire', ctorwire_dep)`, so the downstream project can write:

```meson
ctorwire_dep = dependency('ctorwire')

executable(
  'app',
  'main.cpp',
  dependencies: [ctorwire_dep],
)
```

A git wrap does the same job once you pin a commit. This tree does not ship `subprojects/ctorwire.wrap`, because there is no release tarball to hash. Write the wrap yourself and replace `REVISION`:

```ini
[wrap-git]
url = https://github.com/kidoz/ctorwire.git
revision = REVISION
depth = 1

[provide]
ctorwire = ctorwire_dep
```

### pkg-config

After `meson install`, downstream projects can locate CtorWire through `pkg-config`:

```sh
pkg-config --cflags ctorwire
# -> -I${prefix}/include
```

### CMake

Meson installs the CMake import shim at `<prefix>/<libdir>/cmake/ctorwire/ctorwireConfig.cmake`. The library directory may include a platform name, such as `lib/x86_64-linux-gnu`.

```cmake
find_package(ctorwire CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE ctorwire::ctorwire)
```

If your install prefix is non-standard, point CMake at it via `-DCMAKE_PREFIX_PATH=<prefix>`.

The packaging smoke test checks installed headers, `ctorwire.pc` and the CMake shim in a temporary prefix. On minimal Ubuntu 24.04 images, install `pkg-config`, `cmake`, `make` and `dpkg-dev` alongside the build tools so Meson can identify the multiarch library directory.

```sh
scripts/run-packaging-smoke.sh
```

## Continuous integration

The recommended CI runs normal build, tests (including example smoke runs and compile-fail diagnostics), format check, clang-tidy, packaging consumption smoke, and ASan/UBSan. A GitHub Actions workflow is provided in `.github/workflows/ci.yml` with two jobs:

- **clang** — `meson setup`, `meson compile`, `meson test`, `scripts/check-format.sh`, `scripts/run-clang-tidy.py`, plus an `-Db_sanitize=address,undefined` rebuild and re-test with `UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1` and `ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1`.
- **gcc** — baseline build + tests under GCC 14 to catch compiler-specific divergence, plus `scripts/run-packaging-smoke.sh` (pkg-config and CMake consumer smoke against an installed prefix).

CI must not disable warnings-as-errors, downgrade C++23, skip tests, ignore clang-tidy findings, or ignore sanitizer failures. Fix the underlying issue instead.

## Safety policy

- no raw owning pointers
- no raw `new` / `delete` in shipped code
- no `reinterpret_cast`, no `void*` ownership
- no global mutable service registry
- no hidden service-locator pattern
- no macros for binding
- warnings as errors, clang-tidy clean, sanitizers green

## Limitations

- C++23 still has no standard static reflection — dependencies must be declared via the `dependencies<T>` trait specialization.
- `to_ref` does not delete or extend the referenced object. Keep that object alive at least as long as the injector and every resolved `shared_ptr` or `weak_ptr`. The `weak_ptr` expires when the injector's control block is released, which can be before the object itself is destroyed.
- A `memory_resource` must outlive all shared and weak handles to its allocations, including those held by injectors and scopes.
- Apart from singleton and memoized initialization (`std::call_once`), the library is not internally synchronized; external synchronization is required if a scope or child injector is shared across threads.
- `injector` and `child_injector` are immovable, and `scope` is non-copyable and non-movable. A child injector stores its parent's address, and a `scope_guard` stores the injector and scope addresses — keep them alive while the guard is active.
- Runtime reentry guards catch `resolve`/`create`/`resolve_all` cycles per injector for the same service, including pointer and collection wrappers of that service, plus singleton/memoized slot reentry. Child `resolve_all` also marks ancestor injectors busy. Declared dependency cycles in the resolved template chain are still a compile-time `static_assert`.

## Roadmap

- Coroutine-aware factory bindings (`std::generator<T>` for streaming providers)
- Per-injector clock/abi versioning for hot-reloaded plugins
- Concept-based binding constraints (e.g. require an Impl to satisfy a user concept)
- Optional Boost.PFR integration to auto-derive `dependencies<T>::type` for aggregates

## Repository

- Source: [github.com/kidoz/ctorwire](https://github.com/kidoz/ctorwire)
- Issues / discussion: [github.com/kidoz/ctorwire/issues](https://github.com/kidoz/ctorwire/issues)
- Author: Aleksandr Pavlov &lt;ckidoz@gmail.com&gt;

```sh
git clone https://github.com/kidoz/ctorwire.git
```

## License

MIT — see [`LICENSE`](LICENSE).
