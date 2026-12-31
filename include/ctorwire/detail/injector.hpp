#ifndef CTORWIRE_DETAIL_INJECTOR_HPP
#define CTORWIRE_DETAIL_INJECTOR_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <expected>
#include <functional>
#include <iterator>
#include <memory>
#include <memory_resource>
#include <new>
#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <vector>

#include "ctorwire/describe.hpp"
#include "ctorwire/detail/binding.hpp"
#include "ctorwire/detail/diagnostics.hpp"
#include "ctorwire/detail/lifetime.hpp"
#include "ctorwire/detail/lookup.hpp"
#include "ctorwire/detail/type_list.hpp"
#include "ctorwire/error.hpp"
#include "ctorwire/scope.hpp"

namespace ctorwire::detail {

// format_failure can throw std::bad_alloc. Let that propagate. Any other
// failure while building the rich message falls back to a shorter string.
template <typename MakeMessage>
[[nodiscard]] inline error error_from_exception(std::string_view phase, std::string_view what,
                                                MakeMessage make_message,
                                                std::source_location loc) {
  try {
    return error{make_message(phase, what), loc};
  } catch (const std::bad_alloc&) {
    throw;
  } catch (...) {
    std::string fallback = "ctorwire: ";
    fallback.append(phase);
    fallback.append(what);
    return error{std::move(fallback), loc};
  }
}

template <typename Injector, typename Visited> class ChainResolver {
public:
  explicit ChainResolver(Injector& inj) noexcept : inj_{&inj} {}

  template <typename T> decltype(auto) resolve() {
    return inj_->template resolve_chain<T, Visited>();
  }

  template <typename T> T create() {
    return inj_->template create_chain<T, Visited>();
  }

  template <typename Impl> std::shared_ptr<Impl> construct_shared() {
    return inj_->template construct_shared_chain<Impl, Visited>();
  }

  template <typename Impl> std::unique_ptr<Impl> construct_unique() {
    return inj_->template construct_unique_chain<Impl, Visited>();
  }

  template <typename Impl, typename Creator>
  std::shared_ptr<Impl> scope_get_or_create(const ScopeToken& token, Creator&& creator) {
    return inj_->template scope_get_or_create<Impl>(token, std::forward<Creator>(creator));
  }

private:
  Injector* inj_;
};

} // namespace ctorwire::detail

namespace ctorwire {

using resolution_logger = // NOLINT(readability-identifier-naming)
    std::function<void(std::string_view type_name, std::string_view operation)>;

namespace detail {
struct NoParent {};

template <typename Parent, typename... Bindings> class ResolutionEngine {
  template <typename, typename> friend class ChainResolver;
  template <typename, typename...> friend class ResolutionEngine;
  // Identical requests in a child override and an ancestor are different graph nodes.
  template <typename T> struct Construction {};
  template <typename Label, typename T> struct Request {};
  static constexpr bool has_parent = !std::is_same_v<Parent, NoParent>;

protected:
  template <typename... Args>
  explicit ResolutionEngine(Parent* parent, Args&&... args)
      : parent_{parent}, bindings_{std::forward<Args>(args)...} {}
  ~ResolutionEngine() = default;

public:
  ResolutionEngine(const ResolutionEngine&) = delete;
  ResolutionEngine(ResolutionEngine&&) = delete;
  ResolutionEngine& operator=(const ResolutionEngine&) = delete;
  ResolutionEngine& operator=(ResolutionEngine&&) = delete;

  void set_resolution_logger(resolution_logger logger) noexcept {
    logger_ = std::move(logger);
  }

  void clear_resolution_logger() noexcept {
    logger_ = nullptr;
  }

  // Pluggable allocator: when set, std::allocate_shared via polymorphic_allocator
  // routes shared_ptr allocations through the supplied memory resource. unique_ptr
  // paths still use the default allocator.
  void set_memory_resource(std::pmr::memory_resource* mr) noexcept {
    memory_ = mr;
  }

  void clear_memory_resource() noexcept {
    memory_ = nullptr;
  }

  [[nodiscard]] std::pmr::memory_resource* memory_resource() const noexcept {
    if constexpr (has_parent) {
      if (memory_ == nullptr) {
        return parent_->memory_resource();
      }
    }
    return memory_;
  }

  template <typename T> T create() {
    const ActiveGuard guard{std::type_index{typeid(T)}};
    log<T>("create");
    return create_chain<T, types<>>();
  }

  template <typename T> decltype(auto) resolve() {
    const ActiveGuard guard{std::type_index{typeid(T)}};
    log<T>("resolve");
    return resolve_chain<T, types<>>();
  }

  template <typename T>
  [[nodiscard]] std::expected<named_inner_t<T>, error>
  try_resolve(std::source_location loc = std::source_location::current()) {
    return attempt<named_inner_t<T>>("resolve failed: ", loc, [this] { return resolve<T>(); });
  }

  template <typename T>
  [[nodiscard]] std::expected<T, error>
  try_create(std::source_location loc = std::source_location::current()) {
    return attempt<T>("create failed: ", loc, [this] { return create<T>(); });
  }

  template <typename T>
    requires(!is_named_v<T>)
  [[nodiscard]] T resolve_or(T fallback) noexcept(std::is_nothrow_move_constructible_v<T>) {
    try {
      return resolve<T>();
    } catch (...) {
      return fallback;
    }
  }

  template <typename T>
    requires is_named_v<T>
  [[nodiscard]] named_inner_t<T> resolve_or(named_inner_t<T> fallback) noexcept(
      std::is_nothrow_move_constructible_v<named_inner_t<T>>) {
    try {
      return resolve<T>();
    } catch (...) {
      return fallback;
    }
  }

  template <typename T>
  [[nodiscard]] T create_or(T fallback) noexcept(std::is_nothrow_move_constructible_v<T>) {
    try {
      return create<T>();
    } catch (...) {
      return fallback;
    }
  }

  template <typename I> [[nodiscard]] std::vector<std::shared_ptr<I>> resolve_all() {
    std::vector<std::shared_ptr<I>> out;

    if constexpr (has_parent) {
      out = parent_->template resolve_all<I>();
    }
    std::apply([&](auto&... bs) { (collect_for<I>(out, bs), ...); }, bindings_);
    return out;
  }

  // Resolve every binding for I and keep only those for which the predicate
  // returns true. Useful for plugin-style aggregation where some impls are
  // gated on runtime configuration.
  template <typename I, typename Pred>
  [[nodiscard]] std::vector<std::shared_ptr<I>> resolve_filtered(Pred predicate) {
    auto all = resolve_all<I>();
    std::erase_if(all, [&](const std::shared_ptr<I>& p) { return !predicate(p); });
    return all;
  }

  // Fold across every resolve_all<I>() contribution. The accumulator is moved
  // into and out of the operator on each step.
  template <typename I, typename Acc, typename Op> [[nodiscard]] Acc fold_resolve(Acc init, Op op) {
    for (const auto& p : resolve_all<I>()) {
      init = op(std::move(init), p);
    }
    return init;
  }

  [[nodiscard]] static constexpr auto describe() noexcept {
    return describe_bindings<Bindings...>();
  }

  // Constructed in place in the caller's variable. The address is the frame
  // exit_scope() pops, so the destructor must not put that scope back.
  class scope_guard { // NOLINT(readability-identifier-naming)
  public:
    scope_guard(ResolutionEngine& inj, scope& entered) noexcept
        : injector_{&inj}, prev_{inj.current_scope_}, previous_guard_{inj.current_guard_} {
      inj.current_scope_ = &entered;
      inj.current_guard_ = this;
    }
    scope_guard(const scope_guard&) = delete;
    scope_guard(scope_guard&&) = delete;
    scope_guard& operator=(const scope_guard&) = delete;
    scope_guard& operator=(scope_guard&&) = delete;
    ~scope_guard() {
      if (injector_->current_guard_ == this) {
        pop();
      }
    }

  private:
    friend class ResolutionEngine;

    void pop() noexcept {
      injector_->current_scope_ = prev_;
      injector_->current_guard_ = previous_guard_;
    }

    ResolutionEngine* injector_;
    scope* prev_;
    scope_guard* previous_guard_;
  };

  [[nodiscard]] scope_guard enter_scope(scope& s) noexcept {
    return scope_guard{*this, s};
  }

  // Pop one scope. The guard that entered it does not restore it later.
  void exit_scope() noexcept {
    if (current_guard_ == nullptr) {
      current_scope_ = nullptr;
      return;
    }
    current_guard_->pop();
  }

  [[nodiscard]] scope* current_scope() noexcept {
    return current_scope_;
  }

private:
  template <typename T, typename Operation>
  static std::expected<T, error> attempt(std::string_view phase, std::source_location loc,
                                         Operation operation) {
    try {
      return operation();
    } catch (const std::exception& ex) {
      return std::unexpected{error_from_exception(phase, ex.what(), format_failure, loc)};
    } catch (...) {
      return std::unexpected{error_from_exception(phase, "unknown exception", format_failure, loc)};
    }
  }

  template <typename Impl, typename Creator>
  std::shared_ptr<Impl> scope_get_or_create(const ScopeToken& token, Creator&& creator) {
    if (current_scope_ != nullptr) {
      return current_scope_->template get_or_create<Impl>(token, std::forward<Creator>(creator));
    }
    if constexpr (has_parent) {
      return parent_->template scope_get_or_create<Impl>(token, std::forward<Creator>(creator));
    } else {
      throw std::runtime_error{"ctorwire: scoped binding resolved without an active scope; "
                               "use injector.enter_scope(scope&) first"};
    }
  }

  template <typename T, typename... Args> std::shared_ptr<T> allocate_shared(Args&&... args) {
    auto* mr = memory_resource();
    if (mr != nullptr) {
      return std::allocate_shared<T>(std::pmr::polymorphic_allocator<T>{mr},
                                     std::forward<Args>(args)...);
    }
    return std::make_shared<T>(std::forward<Args>(args)...);
  }

  template <typename T, typename Label> static constexpr bool provides() noexcept {
    if constexpr (Lookup<T, Label, Bindings...>::found) {
      return true;
    } else if constexpr (has_parent) {
      return Parent::template provides<T, Label>();
    } else {
      return false;
    }
  }

  template <typename T, typename Visited> named_inner_t<T> resolve_chain() {
    using Inner = named_inner_t<T>;
    using Label = named_label_t<T>;
    if constexpr (is_weak_ptr_v<Inner>) {
      using Shared = std::shared_ptr<weak_ptr_element_t<Inner>>;
      return std::weak_ptr<weak_ptr_element_t<Inner>>{resolve_request<Shared, Label, Visited>()};
    } else {
      return resolve_request<Inner, Label, Visited>();
    }
  }

  // Delegate explicit bindings to their owner. Automatic construction always
  // stays at the requesting injector so its dependency overrides remain visible.
  template <typename T, typename Label, typename Visited> T resolve_request() {
    using Key = Request<Label, T>;
    using Local = Lookup<T, Label, Bindings...>;
    if constexpr (contains_type_v<Key, Visited>) {
      static_assert(always_false_v<Key>, "ctorwire: dependency cycle detected");
    } else if constexpr (Local::found) {
      ChainResolver<ResolutionEngine, extend_visited_t<Visited, Key>> view{*this};
      return std::get<Local::index()>(bindings_).produce(view);
    } else if constexpr (provides<T, Label>()) {
      return parent_->template resolve_request<T, Label, Visited>();
    } else {
      return construct_unbound<T, Label, extend_visited_t<Visited, Key>>();
    }
  }

  template <typename T, typename Label, typename Visited> T construct_unbound() {
    if constexpr (is_shared_ptr_v<T>) {
      using Service = shared_ptr_element_t<T>;
      if constexpr (std::is_same_v<Label, void> && !std::is_abstract_v<Service>) {
        return construct_shared_chain<Service, Visited>();
      } else {
        static_assert(always_false_v<Service>,
                      "ctorwire: no binding found for requested service type");
      }
    } else if constexpr (is_unique_ptr_v<T>) {
      using Service = unique_ptr_element_t<T>;
      if constexpr (std::is_same_v<Label, void> && !std::is_abstract_v<Service>) {
        return construct_unique_chain<Service, Visited>();
      } else {
        static_assert(always_false_v<Service>,
                      "ctorwire: no unique binding found for requested service type");
      }
    } else if constexpr (is_vector_of_shared_v<T>) {
      return {};
    } else {
      return create_chain<T, Visited>();
    }
  }

  template <typename T, typename Visited> T create_chain() {
    using Key = Construction<T>;
    if constexpr (contains_type_v<Key, Visited>) {
      static_assert(always_false_v<T>, "ctorwire: dependency cycle detected");
    } else {
      return create_value_chain<T, extend_visited_t<Visited, Key>>(dependencies_t<T>{});
    }
  }

  template <typename Impl, typename Visited> std::shared_ptr<Impl> construct_shared_chain() {
    using Key = Construction<Impl>;
    if constexpr (contains_type_v<Key, Visited>) {
      static_assert(always_false_v<Impl>, "ctorwire: dependency cycle detected");
    } else {
      return make_shared_with_deps_chain<Impl, extend_visited_t<Visited, Key>>(
          dependencies_t<Impl>{});
    }
  }

  template <typename Impl, typename Visited> std::unique_ptr<Impl> construct_unique_chain() {
    using Key = Construction<Impl>;
    if constexpr (contains_type_v<Key, Visited>) {
      static_assert(always_false_v<Impl>, "ctorwire: dependency cycle detected");
    } else {
      return make_unique_with_deps_chain<Impl, extend_visited_t<Visited, Key>>(
          dependencies_t<Impl>{});
    }
  }

  template <typename T, typename Visited, typename... Ds>
  T create_value_chain(types<Ds...> /*tag*/) {
    if constexpr (std::is_constructible_v<T, detail::named_inner_t<Ds>...>) {
      return T(resolve_chain<Ds, Visited>()...);
    } else {
      static_assert(detail::always_false_v<T>,
                    "ctorwire: type is not constructible from declared dependencies");
    }
  }

  template <typename Impl, typename Visited, typename... Ds>
  std::shared_ptr<Impl> make_shared_with_deps_chain(types<Ds...> /*tag*/) {
    if constexpr (std::is_constructible_v<Impl, detail::named_inner_t<Ds>...>) {
      return allocate_shared<Impl>(resolve_chain<Ds, Visited>()...);
    } else {
      static_assert(detail::always_false_v<Impl>,
                    "ctorwire: implementation is not constructible from declared dependencies");
    }
  }

  template <typename Impl, typename Visited, typename... Ds>
  std::unique_ptr<Impl> make_unique_with_deps_chain(types<Ds...> /*tag*/) {
    if constexpr (std::is_constructible_v<Impl, detail::named_inner_t<Ds>...>) {
      return std::make_unique<Impl>(resolve_chain<Ds, Visited>()...);
    } else {
      static_assert(detail::always_false_v<Impl>,
                    "ctorwire: implementation is not constructible from declared dependencies");
    }
  }

  template <typename T> void log(std::string_view operation) const {
    if (logger_) {
      logger_(detail::pretty_type_name<T>(), operation);
    }
  }

  [[nodiscard]] static std::string format_failure(std::string_view phase,
                                                  std::string_view what_text) {
    std::string msg = "ctorwire: ";
    msg.append(phase);
    msg.append(what_text);
    msg.append("\nAvailable bindings:\n");
    msg.append(format_describe(describe()));
    return msg;
  }

  template <typename I, typename Binding>
  void collect_for(std::vector<std::shared_ptr<I>>& out, Binding& binding) {
    using Result = Binding::request_type;
    using Key = Request<typename Binding::label, Result>;
    if constexpr (std::is_same_v<Result, std::shared_ptr<I>>) {
      ChainResolver<ResolutionEngine, types<Key>> view{*this};
      out.push_back(binding.produce(view));
    } else if constexpr (std::is_same_v<typename Binding::tag, MultiBindingTag> &&
                         std::is_same_v<typename Binding::service_type, I>) {
      ChainResolver<ResolutionEngine, types<Key>> view{*this};
      auto values = binding.produce(view);
      out.insert(out.end(), std::make_move_iterator(values.begin()),
                 std::make_move_iterator(values.end()));
    }
  }

  Parent* parent_;
  std::tuple<Bindings...> bindings_;
  scope* current_scope_ = nullptr;
  scope_guard* current_guard_ = nullptr;
  std::pmr::memory_resource* memory_ = nullptr;
  resolution_logger logger_;
};

} // namespace detail

template <typename... Bindings>
// NOLINTNEXTLINE(readability-identifier-naming)
class injector : public detail::ResolutionEngine<detail::NoParent, Bindings...> {
  using Base = detail::ResolutionEngine<detail::NoParent, Bindings...>;

public:
  template <typename... Args>
    requires std::is_constructible_v<std::tuple<Bindings...>, Args...>
  explicit injector(Args&&... args) : Base{nullptr, std::forward<Args>(args)...} {}
};

template <typename Parent, typename... Bindings>
// NOLINTNEXTLINE(readability-identifier-naming)
class child_injector : public detail::ResolutionEngine<Parent, Bindings...> {
  using Base = detail::ResolutionEngine<Parent, Bindings...>;

public:
  template <typename... Args>
    requires std::is_constructible_v<std::tuple<Bindings...>, Args...>
  explicit child_injector(Parent& parent, Args&&... args)
      : Base{&parent, std::forward<Args>(args)...} {}
};

template <typename... Bindings> [[nodiscard]] auto make_injector(Bindings&&... bindings) {
  return injector<std::decay_t<Bindings>...>{std::forward<Bindings>(bindings)...};
}

template <typename Parent, typename... Bindings>
[[nodiscard]] auto make_child_injector(Parent& parent, Bindings&&... bindings) {
  return child_injector<Parent, std::decay_t<Bindings>...>{
      parent,
      std::forward<Bindings>(bindings)...,
  };
}

} // namespace ctorwire

#endif // CTORWIRE_DETAIL_INJECTOR_HPP
