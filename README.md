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
#include <string_view>
#include <utility>

struct ILogger {
  virtual ~ILogger() = default;
  virtual void log(std::string_view message) = 0;
};

struct ConsoleLogger final : ILogger {
  void log(std::string_view message) override;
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
//   resolve<T>()                                 -> T              (instance > factory > deps)
//   resolve<std::shared_ptr<I>>()                -> shared_ptr<I>  (instance > ref > to-binding > factory > auto-construct)
//   resolve<std::unique_ptr<I>>()                -> unique_ptr<I>  (as_unique binding > auto-construct)
//   resolve<std::weak_ptr<I>>()                  -> weak_ptr<I>    (non-owning view of the singleton/scoped instance)
//   resolve<std::vector<std::shared_ptr<I>>>()   -> vector<shared_ptr<I>>  (multi-binding)
//   resolve<named<Label, T>>()                   -> T              (label-disambiguated)
//   resolve_or<T>(fallback)                      -> T              (noexcept; returns fallback on throw)
//   create_or<T>(fallback)                       -> T              (noexcept; returns fallback on throw)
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

## Lifetimes

| Lifetime    | Behavior                                                                              |
|-------------|---------------------------------------------------------------------------------------|
| `transient` | a fresh instance is constructed each `resolve`                                        |
| `singleton` | one instance per injector, lazily constructed and reused on every resolve             |
| `scoped`    | one instance per active `scope`; each new scope produces a fresh instance             |

Singleton storage lives inside the binding object (held by the `injector`), so there is no global mutable registry and no dangling-reference risk for resolved `shared_ptr`s — the `shared_ptr` keeps the instance alive even after the injector goes away.

Scoped bindings store their cache in a `ctorwire::scope`. Activate one with `injector.enter_scope(s)` (RAII guard); resolving a scoped binding without an active scope throws and is reported as a `ctorwire::error` if you use `try_resolve`.

```cpp
auto injector = ctorwire::make_injector(
    ctorwire::bind<ISession>().to<Session>().as_scoped());

ctorwire::scope request;
auto guard = injector.enter_scope(request);
auto a = injector.resolve<std::shared_ptr<ISession>>();
auto b = injector.resolve<std::shared_ptr<ISession>>();
// a == b within this scope; a different scope yields a different instance.
```

**Thread safety.** Singleton bindings use `std::call_once`, so concurrent `resolve` calls are guaranteed to construct the underlying instance exactly once. Other paths (transient, scoped, factory, instance, ref) and the scope cache are not internally synchronized — synchronize externally if you mutate scope state or share a child injector across threads.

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

`bind<I>().to_ref(impl_instance)` binds an interface to an existing object owned outside of the injector. `resolve<std::shared_ptr<I>>()` returns an aliasing `std::shared_ptr<I>` (no ref count, no ownership):

```cpp
ConsoleLogger logger;  // lives at least as long as the injector
auto injector = ctorwire::make_injector(ctorwire::bind<ILogger>().to_ref(logger));
auto handle = injector.resolve<std::shared_ptr<ILogger>>();
// handle.get() == &logger; handle.use_count() == 0
```

⚠ The referenced object **must** outlive every resolved handle. CtorWire does not extend its lifetime.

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

The weak ref is alive as long as the injector keeps the singleton alive (or for the duration of the active scope, in the scoped case). Resolving `weak_ptr<I>` against a transient binding yields an immediately-expired weak ref — that's a misuse and is documented as such.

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

For embedded targets or custom arenas, `injector::set_memory_resource(std::pmr::memory_resource*)` routes every `shared_ptr` allocation through `std::allocate_shared` with a `std::pmr::polymorphic_allocator<T>`. Child injectors inherit the parent resource when their own is unset.

```cpp
std::pmr::monotonic_buffer_resource arena{4096};
auto injector = ctorwire::make_injector(
    ctorwire::bind<IService>().to<Service>().as_singleton());
injector.set_memory_resource(&arena);
auto svc = injector.resolve<std::shared_ptr<IService>>(); // allocated from `arena`
```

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

Labels work the same way for `factory<…, Label>(…)`, `instance<…, Label>(…)`, and `bind_many<…, Label>()`. To request a labeled dependency through the dependencies trait, wrap it in `ctorwire::named<Label, T>` — the constructor still takes `T`:

```cpp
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

`resolve_or<T>(fallback)` and `create_or<T>(fallback)` are `noexcept` shortcuts that catch any exception thrown during resolution and return the supplied fallback instead:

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
multi    IPlugin -> <multi>       (transient, label=void)
```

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

Note: GitHub's Mermaid parser treats `<` and `>` inside node labels as HTML and refuses to render the block. When pasting `render_mermaid(...)` output that contains `<n/a>` / `<multi>` / template parameters, replace `<` `>` with `&lt;` `&gt;` (or with parentheses, as above) before committing.

## Hierarchical (parent / child) injectors

`make_child_injector(parent, bindings...)` returns a `child_injector` that forwards unmatched resolves to its parent. Child bindings shadow parent bindings of the same service, so child injectors are a clean way to scope per-request, per-test, or per-feature overrides:

```cpp
auto root = ctorwire::make_injector(
    ctorwire::bind<IClock>().to<SystemClock>().as_singleton(),
    ctorwire::bind<ILogger>().to<ConsoleLogger>().as_singleton());

auto request = ctorwire::make_child_injector(
    root,
    ctorwire::bind<ILogger>().to<RequestScopedLogger>().as_scoped());

auto logger = request.resolve<std::shared_ptr<ILogger>>();  // child override
auto clock  = request.resolve<std::shared_ptr<IClock>>();   // falls through to root
```

Child injectors compose: chain a child off another child to stack overrides. Cycle detection threads across the parent boundary.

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

Each of these messages is locked in by a compile-fail test in `tests/compile_fail/`.

Resolving `std::shared_ptr<Concrete>` with no matching binding or factory constructs `Concrete` through its declared `dependencies<Concrete>` list. Resolving `std::shared_ptr<I>` for an abstract interface with no matching binding fails at compile time with `ctorwire: no binding found for requested service type`.

Runtime errors (throwing constructors, missing scope, allocation failure) are surfaced through `try_resolve<T>` / `try_create<T>` as `std::expected<T, ctorwire::error>`.

## Build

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
| `enable_clang_tidy`   | `false` | Reserved for opt-in clang-tidy targets |
| `enable_format_check` | `false` | Reserved for opt-in format targets     |

### Tests

Tests use **Catch2 v3** via Meson WrapDB (`subprojects/catch2.wrap`). Meson downloads and builds Catch2 automatically the first time you configure.

## Consume CtorWire

CtorWire is header-only; whichever route you pick only adds an include path and a C++23 requirement.

### Meson

Copy `subprojects/ctorwire.wrap` (or use a git wrap) into your project, then:

```meson
ctorwire_dep = dependency('ctorwire')

executable(
  'app',
  'main.cpp',
  dependencies: [ctorwire_dep],
)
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
- `to_ref` does not extend the lifetime of the referenced object; the caller must keep it alive at least as long as the injector and any resolved handles.
- Apart from singleton initialization (`std::call_once`), the library is not internally synchronized; external synchronization is required if a scope or child injector is shared across threads.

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
