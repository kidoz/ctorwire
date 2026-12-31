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
//   resolve<std::unique_ptr<I>>()                -> unique_ptr<I>  (as_unique binding > auto-construct)
//   resolve<std::weak_ptr<I>>()                  -> weak_ptr<I>    (non-owning view of the singleton/scoped instance)
//   resolve<std::vector<std::shared_ptr<I>>>()   -> vector<shared_ptr<I>>  (multi-binding)
//   resolve<named<Label, T>>()                   -> T              (label-disambiguated)
//   resolve_or<T>(fallback)                      -> T              (returns fallback on resolution failure)
//   create_or<T>(fallback)                       -> T              (returns fallback on resolution failure)
//   resolve_all<I>()                             -> vector<shared_ptr<I>>  (every label, every kind)
//   resolve_filtered<I>(predicate)               -> vector<shared_ptr<I>>  (filter resolve_all)
//   fold_resolve<I>(init, op)                    -> Acc                    (fold across resolve_all)
//   try_resolve<T>() / try_create<T>()           -> std::expected<T, error>
//   enter_scope(scope&)                          -> RAII scope guard for scoped bindings
//   set_resolution_logger(fn) / clear_resolution_logger()
//   set_memory_resource(mr) / clear_memory_resource() / memory_resource()
//   describe()                                   -> std::array<binding_descriptor, N>  (constexpr)

}
```

Register at most one matching binding per request type and label in each injector. Conflicting bindings are compile-time errors. Use distinct labels or `bind_many` for multiple implementations.

## Lifetimes

| Lifetime    | Behavior                                                                              |
|-------------|---------------------------------------------------------------------------------------|
| `transient` | a fresh instance is constructed each `resolve`                                        |
| `singleton` | one instance per injector, lazily constructed and reused on every resolve             |
| `scoped`    | one instance per active `scope`; each new scope produces a fresh instance             |

Singleton storage lives inside the binding object (held by the `injector`), so there is no global mutable registry and no dangling-reference risk for resolved `shared_ptr`s — the `shared_ptr` keeps the instance alive even after the injector goes away.

Each scoped binding has its own cache slot in a `ctorwire::scope`, even when multiple injectors or multi-binding entries use the same implementation. A scope retains its cached instances until you clear or destroy it. Keep the scope and injector alive for the lifetime of the guard. Activate one with `injector.enter_scope(s)` (RAII guard); resolving a scoped binding without an active scope throws and is reported as a `ctorwire::error` if you use `try_resolve`. `exit_scope()` pops one scope. The guard that entered that scope does not put it back when the guard is destroyed.

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::bind<ISession>().to<Session>().as_scoped());

ctorwire::scope request;
auto guard = injector.enter_scope(request);
auto a = injector.resolve<std::shared_ptr<ISession>>();
auto b = injector.resolve<std::shared_ptr<ISession>>();
// a == b within this scope; a different scope yields a different instance.
```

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

Factories may be zero-argument or take the resolver by reference. The factory binding's service type matches the value `injector.resolve<Service>()` returns.

## Value-instance bindings

`ctorwire::instance<S>(value)` binds an already-constructed value (or shared pointer) so that every `resolve<S>()` returns a copy of that value:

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

If no multi-binding is registered for an interface, the resolved vector is empty.

## weak_ptr resolution

Resolving `std::weak_ptr<I>` returns a non-owning view of the underlying `shared_ptr<I>`. Useful for breaking shared-ownership cycles between application objects (consumer holds `weak_ptr`, producer keeps the singleton alive):

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::bind<ICache>().to<InMemoryCache>().as_singleton());

std::weak_ptr<ICache> w = injector.resolve<std::weak_ptr<ICache>>();
if (auto cache = w.lock()) {
  cache->generation();
}
```

The weak ref is alive as long as the injector keeps the singleton alive (or for the duration of the active scope, in the scoped case). A `to_ref` binding keeps the same kind of control block, so its `weak_ptr` stays alive while the injector does. Resolving `weak_ptr<I>` against a transient binding yields an immediately-expired weak ref — that's a misuse and is documented as such.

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

auto plugins = injector.resolve_all<IPlugin>();  // every label, every kind
```

`resolve_all<I>()` aggregates **all** bindings whose service type is `I` regardless of label or kind: `to`, `ref`, `instance<shared_ptr<I>>`, `factory<shared_ptr<I>>`, and `bind_many<I>` contributions are all combined. Child injectors append their own contributions to the parent's.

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

`try_resolve<T>()` and `try_create<T>()` already wrap thrown exceptions in `std::expected<T, error>`. The error message also includes the output of `describe()` so the failure points at the shape of the bindings the injector actually has, not just `what()`:

```text
ctorwire: resolve failed: Throwing ctor exploded
Available bindings:
  to       Plain   -> Plain          [transient]
  factory  Config  -> <n/a>          [transient]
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

All field values are `std::string_view` slices into compiler-generated strings, so no allocations are required.

### Render the graph as DOT or Mermaid

`render_dot(span<binding_descriptor>)` and `render_mermaid(span<binding_descriptor>)` turn the descriptor array into a copy-pasteable diagram for visualization tools:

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
  n1s["Config"] -->|"factory / transient"| n1i["(n/a)"]
```

Note: GitHub's Mermaid parser treats `<` and `>` inside node labels as HTML and refuses to render the block. When pasting `render_mermaid(...)` output that contains `<n/a>` / `<empty>` / template parameters, replace `<` `>` with `&lt;` `&gt;` (or with parentheses, as above) before committing.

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

Child injectors compose. Explicit ancestor bindings resolve in the injector that owns them. If no injector binds a concrete type, the requesting child constructs it locally for value, `shared_ptr` and `unique_ptr` requests. Its dependencies see the child overrides. A local scoped binding uses the nearest active scope, starting at its own injector.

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
ctorwire: dependency cycle detected
ctorwire: more than one multi-binding matches requested service type
```

Six negative tests cover five of these messages:

- `tests/compile_fail/missing_binding.cpp` — no binding found for requested service type
- `tests/compile_fail/duplicate_binding.cpp` — more than one binding matches requested service type
- `tests/compile_fail/impl_not_derived.cpp` — implementation type must derive from service type
- `tests/compile_fail/not_constructible_from_deps.cpp` — type is not constructible from declared dependencies
- `tests/compile_fail/dependency_cycle.cpp` and `tests/compile_fail/named_dependency_cycle.cpp` — dependency cycle detected

The other `ctorwire:` lines above are `static_assert` text in the headers and do not each have a compile-fail test. Calling `resolve` or `create` again for a type that is already being resolved on the same thread throws `std::runtime_error` with `ctorwire: dependency cycle detected`. The same diagnostic applies to indirect reentry during singleton or memoized initialization on that thread. After an initialization exception, a later call may retry.

Resolving `std::shared_ptr<Concrete>` with no matching binding or factory constructs `Concrete` through its declared `dependencies<Concrete>` list. Resolving `std::shared_ptr<I>` for an abstract interface with no matching binding fails at compile time with `ctorwire: no binding found for requested service type`.

Runtime errors (throwing constructors, missing scope, allocation failure) are surfaced through `try_resolve<T>` / `try_create<T>` as `std::expected<T, ctorwire::error>`.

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

Sanitizer build:

```sh
meson setup build-asan-ubsan -Db_sanitize=address,undefined -Dbuildtype=debug
meson compile -C build-asan-ubsan
meson test -C build-asan-ubsan
```

If ASan conflicts with `b_lundef` for shared-library targets on Clang, add `-Db_lundef=false`.

### Meson options

| Option                | Default | Description                            |
|-----------------------|---------|----------------------------------------|
| `build_tests`         | `true`  | Build the test suite (Catch2 v3)       |
| `build_examples`      | `true`  | Build the examples                     |
| `enable_clang_tidy`   | `false` | Adds the `clang-tidy` run target |
| `enable_format_check` | `false` | Adds the `format-check` run target     |

### Tests

Tests use **Catch2 v3** via Meson WrapDB (`subprojects/catch2.wrap`). Meson downloads and builds Catch2 automatically the first time you configure.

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

After `meson install`, CtorWire ships an import shim at `<prefix>/lib/cmake/ctorwire/ctorwireConfig.cmake`. Consumers do:

```cmake
find_package(ctorwire CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE ctorwire::ctorwire)
```

If your install prefix is non-standard, point CMake at it via `-DCMAKE_PREFIX_PATH=<prefix>`.

## Continuous integration

The recommended CI runs normal build, tests, format check, clang-tidy, and ASan/UBSan. A GitHub Actions workflow is provided in `.github/workflows/ci.yml` with two jobs:

- **clang** — `meson setup`, `meson compile`, `meson test`, `scripts/check-format.sh`, `scripts/run-clang-tidy.py`, plus an `-Db_sanitize=address,undefined` rebuild and re-test.
- **gcc** — same baseline build + tests under GCC 14 to catch compiler-specific divergence.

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
- `injector` and `child_injector` are immovable. A child injector and a `scope_guard` store the injector's address.
- Re-entering `resolve` or `create` for a type already being resolved on this thread throws. Declared dependency cycles are still a compile-time `static_assert`.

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
