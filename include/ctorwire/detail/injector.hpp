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
#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "ctorwire/describe.hpp"
#include "ctorwire/detail/binding.hpp"
#include "ctorwire/detail/diagnostics.hpp"
#include "ctorwire/detail/lifetime.hpp"
#include "ctorwire/detail/type_list.hpp"
#include "ctorwire/error.hpp"
#include "ctorwire/scope.hpp"

namespace ctorwire::detail {

template <typename Tag, typename Service, typename Label = void, typename... Bindings>
struct BindingMatcher {
  static constexpr std::size_t count = 0;
  static constexpr std::ptrdiff_t index = -1;
};

template <typename Tag, typename Service, typename Label, typename Head, typename... Tail>
struct BindingMatcher<Tag, Service, Label, Head, Tail...> {
private:
  static constexpr bool matches = std::is_same_v<typename Head::tag, Tag> &&
                                  std::is_same_v<typename Head::service_type, Service> &&
                                  std::is_same_v<typename Head::label, Label>;
  using rest = BindingMatcher<Tag, Service, Label, Tail...>;

public:
  static constexpr std::size_t count = (matches ? 1U : 0U) + rest::count;
  static constexpr std::ptrdiff_t index =
      matches ? 0 : (rest::index < 0 ? rest::index : rest::index + 1);
};

template <typename Tag, typename Service, typename Label, typename... Bindings>
inline constexpr std::size_t binding_match_count_v =
    BindingMatcher<Tag, Service, Label, Bindings...>::count;

template <typename Tag, typename Service, typename Label, typename... Bindings>
inline constexpr std::ptrdiff_t binding_match_index_v =
    BindingMatcher<Tag, Service, Label, Bindings...>::index;

template <typename Injector, typename Visited> class chain_resolver {
public:
  explicit chain_resolver(Injector& inj) noexcept : inj_{&inj} {}

  template <typename T> decltype(auto) resolve() {
    return inj_->template resolve_chain_<T, Visited>();
  }

  template <typename T> T create() {
    return inj_->template create_chain_<T, Visited>();
  }

  template <typename Impl> std::shared_ptr<Impl> construct_shared_() {
    return inj_->template construct_shared_chain_<Impl, Visited>();
  }

  template <typename Impl> std::unique_ptr<Impl> construct_unique_() {
    return inj_->template construct_unique_chain_<Impl, Visited>();
  }

  template <typename Key, typename Impl, typename Creator>
  std::shared_ptr<Impl> scope_get_or_create_(Creator&& creator) {
    return inj_->template scope_get_or_create_<Key, Impl>(std::forward<Creator>(creator));
  }

private:
  Injector* inj_;
};

} // namespace ctorwire::detail

namespace ctorwire {

using resolution_logger = // NOLINT(readability-identifier-naming)
    std::function<void(std::string_view type_name, std::string_view operation)>;

template <typename... Bindings> class injector { // NOLINT(readability-identifier-naming)
private:
  template <typename FInjector, typename FVisited> friend class detail::chain_resolver;

public:
  template <typename... Args>
  explicit injector(Args&&... args) : bindings_{std::forward<Args>(args)...} {}

  injector(const injector&) = delete;
  injector(injector&&) noexcept = default;
  injector& operator=(const injector&) = delete;
  injector& operator=(injector&&) noexcept = default;
  ~injector() = default;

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
    return memory_;
  }

  template <typename T> T create() {
    log_<T>("create");
    return create_chain_<T, types<>>();
  }

  template <typename T> decltype(auto) resolve() {
    log_<T>("resolve");
    return resolve_chain_<T, types<>>();
  }

  template <typename T>
  [[nodiscard]] std::expected<T, error>
  try_resolve(std::source_location loc = std::source_location::current()) noexcept {
    try {
      return resolve<T>();
    } catch (const std::exception& ex) {
      return std::unexpected{error{format_failure_("resolve failed: ", ex.what()), loc}};
    } catch (...) {
      return std::unexpected{error{format_failure_("resolve failed: ", "unknown exception"), loc}};
    }
  }

  template <typename T>
  [[nodiscard]] std::expected<T, error>
  try_create(std::source_location loc = std::source_location::current()) noexcept {
    try {
      return create<T>();
    } catch (const std::exception& ex) {
      return std::unexpected{error{format_failure_("create failed: ", ex.what()), loc}};
    } catch (...) {
      return std::unexpected{error{format_failure_("create failed: ", "unknown exception"), loc}};
    }
  }

  template <typename T> [[nodiscard]] T resolve_or(T fallback) noexcept {
    try {
      return resolve<T>();
    } catch (...) {
      return fallback;
    }
  }

  template <typename T> [[nodiscard]] T create_or(T fallback) noexcept {
    try {
      return create<T>();
    } catch (...) {
      return fallback;
    }
  }

  template <typename I> [[nodiscard]] std::vector<std::shared_ptr<I>> resolve_all() {
    std::vector<std::shared_ptr<I>> out;
    std::apply([&](auto&... bs) { (collect_for_<I>(out, bs), ...); }, bindings_);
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
    auto all = resolve_all<I>();
    for (auto& p : all) {
      init = op(std::move(init), p);
    }
    return init;
  }

  [[nodiscard]] static constexpr std::array<binding_descriptor, sizeof...(Bindings)>
  describe() noexcept {
    return {detail::make_descriptor<Bindings>()...};
  }

  class scope_guard {
  public:
    scope_guard(injector& inj, scope* prev) noexcept : injector_{&inj}, prev_{prev} {}
    scope_guard(const scope_guard&) = delete;
    scope_guard(scope_guard&&) = delete;
    scope_guard& operator=(const scope_guard&) = delete;
    scope_guard& operator=(scope_guard&&) = delete;
    ~scope_guard() {
      injector_->current_scope_ = prev_;
    }

  private:
    injector* injector_;
    scope* prev_;
  };

  [[nodiscard]] scope_guard enter_scope(scope& s) noexcept {
    scope* prev = current_scope_;
    current_scope_ = &s;
    return scope_guard{*this, prev};
  }

  void exit_scope() noexcept {
    current_scope_ = nullptr;
  }

  [[nodiscard]] scope* current_scope() noexcept {
    return current_scope_;
  }

  // ---------------------------------------------------------------------------
  // Internal contract — public for cross-template access (parent/child injectors
  // and detail::chain_resolver). The trailing underscore marks them as not part
  // of the user-facing API. Do not call directly from application code.
  // ---------------------------------------------------------------------------

  template <typename Key, typename Impl, typename Creator>
  std::shared_ptr<Impl> scope_get_or_create_(Creator&& creator) {
    if (current_scope_ == nullptr) {
      throw std::runtime_error{"ctorwire: scoped binding resolved without an active scope; "
                               "use injector.enter_scope(scope&) first"};
    }
    return current_scope_->template get_or_create<Key, Impl>(std::forward<Creator>(creator));
  }

  template <typename T, typename... Args> std::shared_ptr<T> allocate_shared_(Args&&... args) {
    if (memory_ != nullptr) {
      return std::allocate_shared<T>(std::pmr::polymorphic_allocator<T>{memory_},
                                     std::forward<Args>(args)...);
    }
    return std::make_shared<T>(std::forward<Args>(args)...);
  }

  template <typename T, typename Visited, typename Label = void> T create_chain_() {
    static_assert(!detail::contains_type_v<T, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, T>;
    return create_value_chain_<T, next>(dependencies_t<T>{});
  }

  template <typename T, typename Visited, typename Label = void> decltype(auto) resolve_chain_() {
    using inner_t = detail::named_inner_t<T>;
    using effective_label =
        std::conditional_t<detail::is_named_v<T>, detail::named_label_t<T>, Label>;
    static_assert(!detail::contains_type_v<inner_t, Visited>,
                  "ctorwire: dependency cycle detected");
    if constexpr (detail::is_shared_ptr_v<inner_t>) {
      using element = detail::shared_ptr_element_t<inner_t>;
      return resolve_shared_chain_<element, Visited, effective_label>();
    } else if constexpr (detail::is_unique_ptr_v<inner_t>) {
      using element = detail::unique_ptr_element_t<inner_t>;
      return resolve_unique_chain_<element, Visited, effective_label>();
    } else if constexpr (detail::is_weak_ptr_v<inner_t>) {
      using element = detail::weak_ptr_element_t<inner_t>;
      auto sp = resolve_shared_chain_<element, Visited, effective_label>();
      return std::weak_ptr<element>{sp};
    } else if constexpr (detail::is_vector_of_shared_v<inner_t>) {
      using element = detail::vector_of_shared_element_t<inner_t>;
      return resolve_multi_chain_<element, Visited, effective_label>();
    } else {
      constexpr std::size_t instance_count =
          detail::binding_match_count_v<detail::InstanceBindingTag, inner_t, effective_label,
                                        Bindings...>;
      constexpr std::size_t factory_count =
          detail::binding_match_count_v<detail::FactoryBindingTag, inner_t, effective_label,
                                        Bindings...>;
      static_assert(instance_count <= 1,
                    "ctorwire: more than one instance binding matches requested service type");
      static_assert(factory_count <= 1,
                    "ctorwire: more than one factory binding matches requested service type");
      static_assert(instance_count == 0 || factory_count == 0,
                    "ctorwire: cannot have both instance and factory binding for the same service");
      if constexpr (instance_count == 1) {
        constexpr std::ptrdiff_t idx =
            detail::binding_match_index_v<detail::InstanceBindingTag, inner_t, effective_label,
                                          Bindings...>;
        auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
        detail::chain_resolver<injector, detail::extend_visited_t<Visited, inner_t>> view{*this};
        return binding.produce(view);
      } else if constexpr (factory_count == 1) {
        constexpr std::ptrdiff_t idx =
            detail::binding_match_index_v<detail::FactoryBindingTag, inner_t, effective_label,
                                          Bindings...>;
        auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
        detail::chain_resolver<injector, detail::extend_visited_t<Visited, inner_t>> view{*this};
        return binding.produce(view);
      } else {
        return create_chain_<inner_t, Visited, effective_label>();
      }
    }
  }

  template <typename Impl, typename Visited> std::shared_ptr<Impl> construct_shared_chain_() {
    static_assert(!detail::contains_type_v<Impl, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, Impl>;
    return make_shared_with_deps_chain_<Impl, next>(dependencies_t<Impl>{});
  }

  template <typename Impl, typename Visited> std::unique_ptr<Impl> construct_unique_chain_() {
    static_assert(!detail::contains_type_v<Impl, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, Impl>;
    return make_unique_with_deps_chain_<Impl, next>(dependencies_t<Impl>{});
  }

private:
  template <typename T, typename Visited, typename... Ds>
  T create_value_chain_(types<Ds...> /*tag*/) {
    if constexpr (std::is_constructible_v<T, detail::named_inner_t<Ds>...>) {
      return T(resolve_chain_<Ds, Visited>()...);
    } else {
      static_assert(detail::always_false_v<T>,
                    "ctorwire: type is not constructible from declared dependencies");
    }
  }

  template <typename Impl, typename Visited, typename... Ds>
  std::shared_ptr<Impl> make_shared_with_deps_chain_(types<Ds...> /*tag*/) {
    if constexpr (std::is_constructible_v<Impl, detail::named_inner_t<Ds>...>) {
      return allocate_shared_<Impl>(resolve_chain_<Ds, Visited>()...);
    } else {
      static_assert(detail::always_false_v<Impl>,
                    "ctorwire: implementation is not constructible from declared dependencies");
    }
  }

  template <typename Impl, typename Visited, typename... Ds>
  std::unique_ptr<Impl> make_unique_with_deps_chain_(types<Ds...> /*tag*/) {
    if constexpr (std::is_constructible_v<Impl, detail::named_inner_t<Ds>...>) {
      return std::make_unique<Impl>(resolve_chain_<Ds, Visited>()...);
    } else {
      static_assert(detail::always_false_v<Impl>,
                    "ctorwire: implementation is not constructible from declared dependencies");
    }
  }

  template <typename Service, typename Visited, typename Label = void>
  std::unique_ptr<Service> resolve_unique_chain_() {
    using key = std::unique_ptr<Service>;
    static_assert(!detail::contains_type_v<key, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, key>;

    constexpr std::size_t unique_count =
        detail::binding_match_count_v<detail::UniqueBindingTag, Service, Label, Bindings...>;
    static_assert(unique_count <= 1,
                  "ctorwire: more than one unique binding matches requested service type");
    if constexpr (unique_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::UniqueBindingTag, Service, Label, Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<injector, next> view{*this};
      return binding.produce(view);
    } else if constexpr (std::is_same_v<Label, void> && !std::is_abstract_v<Service>) {
      return construct_unique_chain_<Service, next>();
    } else {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: no unique binding found for requested service type");
    }
  }

  template <typename Service, typename Visited, typename Label = void>
  std::shared_ptr<Service> resolve_shared_chain_() {
    using key = std::shared_ptr<Service>;
    static_assert(!detail::contains_type_v<key, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, key>;

    constexpr std::size_t to_count =
        detail::binding_match_count_v<detail::ToBindingTag, Service, Label, Bindings...>;
    constexpr std::size_t ref_count =
        detail::binding_match_count_v<detail::RefBindingTag, Service, Label, Bindings...>;
    constexpr std::size_t factory_count =
        detail::binding_match_count_v<detail::FactoryBindingTag, std::shared_ptr<Service>, Label,
                                      Bindings...>;
    constexpr std::size_t instance_count =
        detail::binding_match_count_v<detail::InstanceBindingTag, std::shared_ptr<Service>, Label,
                                      Bindings...>;

    if constexpr (to_count > 1) {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: more than one binding matches requested service type");
    } else if constexpr (ref_count > 1) {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: more than one reference binding matches requested service type");
    } else if constexpr (factory_count > 1) {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: more than one factory binding matches requested service type");
    } else if constexpr (instance_count > 1) {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: more than one instance binding matches requested service type");
    } else if constexpr ((to_count + factory_count + instance_count + ref_count) > 1) {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: conflicting bindings for the same service");
    } else if constexpr (instance_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::InstanceBindingTag, std::shared_ptr<Service>, Label,
                                        Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<injector, next> view{*this};
      return binding.produce(view);
    } else if constexpr (ref_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::RefBindingTag, Service, Label, Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<injector, next> view{*this};
      return binding.produce(view);
    } else if constexpr (to_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::ToBindingTag, Service, Label, Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<injector, next> view{*this};
      return binding.produce(view);
    } else if constexpr (factory_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::FactoryBindingTag, std::shared_ptr<Service>, Label,
                                        Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<injector, next> view{*this};
      return binding.produce(view);
    } else if constexpr (std::is_same_v<Label, void> && !std::is_abstract_v<Service>) {
      return construct_shared_chain_<Service, next>();
    } else {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: no binding found for requested service type");
    }
  }

  template <typename Service, typename Visited, typename Label = void>
  std::vector<std::shared_ptr<Service>> resolve_multi_chain_() {
    using key = std::vector<std::shared_ptr<Service>>;
    static_assert(!detail::contains_type_v<key, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, key>;

    constexpr std::size_t multi_count =
        detail::binding_match_count_v<detail::MultiBindingTag, Service, Label, Bindings...>;
    static_assert(multi_count <= 1,
                  "ctorwire: more than one multi-binding matches requested service type");
    if constexpr (multi_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::MultiBindingTag, Service, Label, Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<injector, next> view{*this};
      return binding.produce(view);
    } else {
      return {};
    }
  }

  template <typename T> void log_(std::string_view operation) const {
    if (logger_) {
      logger_(detail::pretty_type_name<T>(), operation);
    }
  }

  [[nodiscard]] static std::string format_failure_(std::string_view phase,
                                                   std::string_view what_text) {
    std::string msg = "ctorwire: ";
    msg.append(phase);
    msg.append(what_text);
    msg.append("\nAvailable bindings:\n");
    msg.append(format_describe(describe()));
    return msg;
  }

  template <typename I, typename Binding>
  void collect_for_(std::vector<std::shared_ptr<I>>& out, Binding& b) {
    using btag = typename Binding::tag;
    detail::chain_resolver<injector, types<>> view{*this};
    if constexpr (std::is_same_v<btag, detail::ToBindingTag> &&
                  std::is_same_v<typename Binding::service_type, I>) {
      out.push_back(b.produce(view));
    } else if constexpr (std::is_same_v<btag, detail::RefBindingTag> &&
                         std::is_same_v<typename Binding::service_type, I>) {
      out.push_back(b.produce(view));
    } else if constexpr (std::is_same_v<btag, detail::InstanceBindingTag> &&
                         std::is_same_v<typename Binding::service_type, std::shared_ptr<I>>) {
      out.push_back(b.produce(view));
    } else if constexpr (std::is_same_v<btag, detail::FactoryBindingTag> &&
                         std::is_same_v<typename Binding::service_type, std::shared_ptr<I>>) {
      out.push_back(b.produce(view));
    } else if constexpr (std::is_same_v<btag, detail::MultiBindingTag> &&
                         std::is_same_v<typename Binding::service_type, I>) {
      auto v = b.produce(view);
      out.insert(out.end(), std::make_move_iterator(v.begin()), std::make_move_iterator(v.end()));
    }
  }

  std::tuple<Bindings...> bindings_;
  scope* current_scope_ = nullptr;
  std::pmr::memory_resource* memory_ = nullptr;
  resolution_logger logger_;
};

template <typename... Bindings> [[nodiscard]] auto make_injector(Bindings&&... bindings) {
  return injector<std::decay_t<Bindings>...>{std::forward<Bindings>(bindings)...};
}

// Child injector: forwards unresolved bindings to a parent injector. Cycle detection,
// scoped lifetimes, and chain threading work transparently across the parent boundary.
template <typename Parent, typename... Bindings>
class child_injector { // NOLINT(readability-identifier-naming)
private:
  template <typename FInjector, typename FVisited> friend class detail::chain_resolver;

public:
  template <typename... Args>
  child_injector(Parent& parent, Args&&... args)
      : parent_{&parent}, bindings_{std::forward<Args>(args)...} {}

  child_injector(const child_injector&) = delete;
  child_injector(child_injector&&) noexcept = default;
  child_injector& operator=(const child_injector&) = delete;
  child_injector& operator=(child_injector&&) noexcept = default;
  ~child_injector() = default;

  void set_resolution_logger(resolution_logger logger) noexcept {
    logger_ = std::move(logger);
  }

  void clear_resolution_logger() noexcept {
    logger_ = nullptr;
  }

  void set_memory_resource(std::pmr::memory_resource* mr) noexcept {
    memory_ = mr;
  }

  void clear_memory_resource() noexcept {
    memory_ = nullptr;
  }

  [[nodiscard]] std::pmr::memory_resource* memory_resource() const noexcept {
    return memory_ ? memory_ : parent_->memory_resource();
  }

  template <typename T, typename... Args> std::shared_ptr<T> allocate_shared_(Args&&... args) {
    auto* mr = memory_resource();
    if (mr != nullptr) {
      return std::allocate_shared<T>(std::pmr::polymorphic_allocator<T>{mr},
                                     std::forward<Args>(args)...);
    }
    return std::make_shared<T>(std::forward<Args>(args)...);
  }

  template <typename T> T create() {
    log_<T>("create");
    return create_chain_<T, types<>>();
  }

  template <typename T> decltype(auto) resolve() {
    log_<T>("resolve");
    return resolve_chain_<T, types<>>();
  }

  template <typename T> [[nodiscard]] T resolve_or(T fallback) noexcept {
    try {
      return resolve<T>();
    } catch (...) {
      return fallback;
    }
  }

  template <typename T> [[nodiscard]] T create_or(T fallback) noexcept {
    try {
      return create<T>();
    } catch (...) {
      return fallback;
    }
  }

  template <typename I> [[nodiscard]] std::vector<std::shared_ptr<I>> resolve_all() {
    auto local = collect_local_all_<I>();
    auto from_parent = parent_->template resolve_all<I>();
    local.insert(local.end(), std::make_move_iterator(from_parent.begin()),
                 std::make_move_iterator(from_parent.end()));
    return local;
  }

  template <typename I, typename Pred>
  [[nodiscard]] std::vector<std::shared_ptr<I>> resolve_filtered(Pred predicate) {
    auto all = resolve_all<I>();
    std::erase_if(all, [&](const std::shared_ptr<I>& p) { return !predicate(p); });
    return all;
  }

  template <typename I, typename Acc, typename Op> [[nodiscard]] Acc fold_resolve(Acc init, Op op) {
    auto all = resolve_all<I>();
    for (auto& p : all) {
      init = op(std::move(init), p);
    }
    return init;
  }

  [[nodiscard]] static constexpr std::array<binding_descriptor, sizeof...(Bindings)>
  describe() noexcept {
    return {detail::make_descriptor<Bindings>()...};
  }

  template <typename T>
  [[nodiscard]] std::expected<T, error>
  try_resolve(std::source_location loc = std::source_location::current()) noexcept {
    try {
      return resolve<T>();
    } catch (const std::exception& ex) {
      return std::unexpected{error{format_failure_("resolve failed: ", ex.what()), loc}};
    } catch (...) {
      return std::unexpected{error{format_failure_("resolve failed: ", "unknown exception"), loc}};
    }
  }

  template <typename T>
  [[nodiscard]] std::expected<T, error>
  try_create(std::source_location loc = std::source_location::current()) noexcept {
    try {
      return create<T>();
    } catch (const std::exception& ex) {
      return std::unexpected{error{format_failure_("create failed: ", ex.what()), loc}};
    } catch (...) {
      return std::unexpected{error{format_failure_("create failed: ", "unknown exception"), loc}};
    }
  }

  template <typename Key, typename Impl, typename Creator>
  std::shared_ptr<Impl> scope_get_or_create_(Creator&& creator) {
    if (current_scope_ != nullptr) {
      return current_scope_->template get_or_create<Key, Impl>(std::forward<Creator>(creator));
    }
    return parent_->template scope_get_or_create_<Key, Impl>(std::forward<Creator>(creator));
  }

  class scope_guard {
  public:
    scope_guard(child_injector& inj, scope* prev) noexcept : injector_{&inj}, prev_{prev} {}
    scope_guard(const scope_guard&) = delete;
    scope_guard(scope_guard&&) = delete;
    scope_guard& operator=(const scope_guard&) = delete;
    scope_guard& operator=(scope_guard&&) = delete;
    ~scope_guard() {
      injector_->current_scope_ = prev_;
    }

  private:
    child_injector* injector_;
    scope* prev_;
  };

  [[nodiscard]] scope_guard enter_scope(scope& s) noexcept {
    scope* prev = current_scope_;
    current_scope_ = &s;
    return scope_guard{*this, prev};
  }

  [[nodiscard]] scope* current_scope() noexcept {
    return current_scope_;
  }

  template <typename T, typename Visited, typename Label = void> T create_chain_() {
    static_assert(!detail::contains_type_v<T, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, T>;
    return create_value_chain_<T, next>(dependencies_t<T>{});
  }

  template <typename T, typename Visited, typename Label = void> decltype(auto) resolve_chain_() {
    using inner_t = detail::named_inner_t<T>;
    using effective_label =
        std::conditional_t<detail::is_named_v<T>, detail::named_label_t<T>, Label>;
    static_assert(!detail::contains_type_v<inner_t, Visited>,
                  "ctorwire: dependency cycle detected");
    if constexpr (detail::is_shared_ptr_v<inner_t>) {
      using element = detail::shared_ptr_element_t<inner_t>;
      return resolve_shared_chain_<element, Visited, effective_label>();
    } else if constexpr (detail::is_unique_ptr_v<inner_t>) {
      using element = detail::unique_ptr_element_t<inner_t>;
      return resolve_unique_chain_<element, Visited, effective_label>();
    } else if constexpr (detail::is_weak_ptr_v<inner_t>) {
      using element = detail::weak_ptr_element_t<inner_t>;
      auto sp = resolve_shared_chain_<element, Visited, effective_label>();
      return std::weak_ptr<element>{sp};
    } else if constexpr (detail::is_vector_of_shared_v<inner_t>) {
      using element = detail::vector_of_shared_element_t<inner_t>;
      return resolve_multi_chain_<element, Visited, effective_label>();
    } else {
      constexpr std::size_t instance_count =
          detail::binding_match_count_v<detail::InstanceBindingTag, inner_t, effective_label,
                                        Bindings...>;
      constexpr std::size_t factory_count =
          detail::binding_match_count_v<detail::FactoryBindingTag, inner_t, effective_label,
                                        Bindings...>;
      static_assert(instance_count <= 1,
                    "ctorwire: more than one instance binding matches requested service type");
      static_assert(factory_count <= 1,
                    "ctorwire: more than one factory binding matches requested service type");
      static_assert(instance_count == 0 || factory_count == 0,
                    "ctorwire: cannot have both instance and factory binding for the same service");
      if constexpr (instance_count == 1) {
        constexpr std::ptrdiff_t idx =
            detail::binding_match_index_v<detail::InstanceBindingTag, inner_t, effective_label,
                                          Bindings...>;
        auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
        detail::chain_resolver<child_injector, detail::extend_visited_t<Visited, inner_t>> view{
            *this};
        return binding.produce(view);
      } else if constexpr (factory_count == 1) {
        constexpr std::ptrdiff_t idx =
            detail::binding_match_index_v<detail::FactoryBindingTag, inner_t, effective_label,
                                          Bindings...>;
        auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
        detail::chain_resolver<child_injector, detail::extend_visited_t<Visited, inner_t>> view{
            *this};
        return binding.produce(view);
      } else {
        // No local instance/factory binding for value-type T. To honour the
        // shadowing promise (child overrides apply to T's dependencies), we
        // construct T via the dependencies trait in the CHILD's context here
        // instead of delegating the whole resolve to the parent. If you need
        // a parent's factory<T> from a child injector, either re-declare it
        // in the child or call parent.resolve<T>() explicitly.
        return create_chain_<inner_t, Visited, effective_label>();
      }
    }
  }

  template <typename Impl, typename Visited> std::shared_ptr<Impl> construct_shared_chain_() {
    static_assert(!detail::contains_type_v<Impl, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, Impl>;
    return make_shared_with_deps_chain_<Impl, next>(dependencies_t<Impl>{});
  }

  template <typename Impl, typename Visited> std::unique_ptr<Impl> construct_unique_chain_() {
    static_assert(!detail::contains_type_v<Impl, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, Impl>;
    return make_unique_with_deps_chain_<Impl, next>(dependencies_t<Impl>{});
  }

private:
  template <typename T, typename Visited, typename... Ds>
  T create_value_chain_(types<Ds...> /*tag*/) {
    if constexpr (std::is_constructible_v<T, detail::named_inner_t<Ds>...>) {
      return T(resolve_chain_<Ds, Visited>()...);
    } else {
      static_assert(detail::always_false_v<T>,
                    "ctorwire: type is not constructible from declared dependencies");
    }
  }

  template <typename Impl, typename Visited, typename... Ds>
  std::shared_ptr<Impl> make_shared_with_deps_chain_(types<Ds...> /*tag*/) {
    if constexpr (std::is_constructible_v<Impl, detail::named_inner_t<Ds>...>) {
      return allocate_shared_<Impl>(resolve_chain_<Ds, Visited>()...);
    } else {
      static_assert(detail::always_false_v<Impl>,
                    "ctorwire: implementation is not constructible from declared dependencies");
    }
  }

  template <typename Impl, typename Visited, typename... Ds>
  std::unique_ptr<Impl> make_unique_with_deps_chain_(types<Ds...> /*tag*/) {
    if constexpr (std::is_constructible_v<Impl, detail::named_inner_t<Ds>...>) {
      return std::make_unique<Impl>(resolve_chain_<Ds, Visited>()...);
    } else {
      static_assert(detail::always_false_v<Impl>,
                    "ctorwire: implementation is not constructible from declared dependencies");
    }
  }

  template <typename Service, typename Visited, typename Label = void>
  std::unique_ptr<Service> resolve_unique_chain_() {
    using key = std::unique_ptr<Service>;
    static_assert(!detail::contains_type_v<key, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, key>;

    constexpr std::size_t unique_count =
        detail::binding_match_count_v<detail::UniqueBindingTag, Service, Label, Bindings...>;
    static_assert(unique_count <= 1,
                  "ctorwire: more than one unique binding matches requested service type");
    if constexpr (unique_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::UniqueBindingTag, Service, Label, Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<child_injector, next> view{*this};
      return binding.produce(view);
    } else {
      // No local unique binding — delegate to parent.
      if constexpr (std::is_same_v<Label, void>) {
        return parent_->template resolve_chain_<key, Visited>();
      } else {
        return parent_->template resolve_chain_<named<Label, key>, Visited>();
      }
    }
  }

  template <typename Service, typename Visited, typename Label = void>
  std::shared_ptr<Service> resolve_shared_chain_() {
    using key = std::shared_ptr<Service>;
    static_assert(!detail::contains_type_v<key, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, key>;

    constexpr std::size_t to_count =
        detail::binding_match_count_v<detail::ToBindingTag, Service, Label, Bindings...>;
    constexpr std::size_t ref_count =
        detail::binding_match_count_v<detail::RefBindingTag, Service, Label, Bindings...>;
    constexpr std::size_t factory_count =
        detail::binding_match_count_v<detail::FactoryBindingTag, std::shared_ptr<Service>, Label,
                                      Bindings...>;
    constexpr std::size_t instance_count =
        detail::binding_match_count_v<detail::InstanceBindingTag, std::shared_ptr<Service>, Label,
                                      Bindings...>;

    if constexpr (to_count > 1) {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: more than one binding matches requested service type");
    } else if constexpr (ref_count > 1) {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: more than one reference binding matches requested service type");
    } else if constexpr (factory_count > 1) {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: more than one factory binding matches requested service type");
    } else if constexpr (instance_count > 1) {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: more than one instance binding matches requested service type");
    } else if constexpr ((to_count + factory_count + instance_count + ref_count) > 1) {
      static_assert(detail::always_false_v<Service>,
                    "ctorwire: conflicting bindings for the same service");
    } else if constexpr (instance_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::InstanceBindingTag, std::shared_ptr<Service>, Label,
                                        Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<child_injector, next> view{*this};
      return binding.produce(view);
    } else if constexpr (ref_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::RefBindingTag, Service, Label, Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<child_injector, next> view{*this};
      return binding.produce(view);
    } else if constexpr (to_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::ToBindingTag, Service, Label, Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<child_injector, next> view{*this};
      return binding.produce(view);
    } else if constexpr (factory_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::FactoryBindingTag, std::shared_ptr<Service>, Label,
                                        Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<child_injector, next> view{*this};
      return binding.produce(view);
    } else {
      // No local binding for the interface — delegate to parent.
      if constexpr (std::is_same_v<Label, void>) {
        return parent_->template resolve_chain_<key, Visited>();
      } else {
        return parent_->template resolve_chain_<named<Label, key>, Visited>();
      }
    }
  }

  template <typename Service, typename Visited, typename Label = void>
  std::vector<std::shared_ptr<Service>> resolve_multi_chain_() {
    using key = std::vector<std::shared_ptr<Service>>;
    static_assert(!detail::contains_type_v<key, Visited>, "ctorwire: dependency cycle detected");
    using next = detail::extend_visited_t<Visited, key>;

    constexpr std::size_t multi_count =
        detail::binding_match_count_v<detail::MultiBindingTag, Service, Label, Bindings...>;
    static_assert(multi_count <= 1,
                  "ctorwire: more than one multi-binding matches requested service type");
    if constexpr (multi_count == 1) {
      constexpr std::ptrdiff_t idx =
          detail::binding_match_index_v<detail::MultiBindingTag, Service, Label, Bindings...>;
      auto& binding = std::get<static_cast<std::size_t>(idx)>(bindings_);
      detail::chain_resolver<child_injector, next> view{*this};
      return binding.produce(view);
    } else {
      // No local multi-binding — delegate to parent.
      if constexpr (std::is_same_v<Label, void>) {
        return parent_->template resolve_chain_<key, Visited>();
      } else {
        return parent_->template resolve_chain_<named<Label, key>, Visited>();
      }
    }
  }

  template <typename T> void log_(std::string_view operation) const {
    if (logger_) {
      logger_(detail::pretty_type_name<T>(), operation);
    }
  }

  [[nodiscard]] static std::string format_failure_(std::string_view phase,
                                                   std::string_view what_text) {
    std::string msg = "ctorwire: ";
    msg.append(phase);
    msg.append(what_text);
    msg.append("\nAvailable bindings:\n");
    msg.append(format_describe(describe()));
    return msg;
  }

  template <typename I> std::vector<std::shared_ptr<I>> collect_local_all_() {
    std::vector<std::shared_ptr<I>> out;
    std::apply([&](auto&... bs) { (collect_for_<I>(out, bs), ...); }, bindings_);
    return out;
  }

  template <typename I, typename Binding>
  void collect_for_(std::vector<std::shared_ptr<I>>& out, Binding& b) {
    using btag = typename Binding::tag;
    detail::chain_resolver<child_injector, types<>> view{*this};
    if constexpr (std::is_same_v<btag, detail::ToBindingTag> &&
                  std::is_same_v<typename Binding::service_type, I>) {
      out.push_back(b.produce(view));
    } else if constexpr (std::is_same_v<btag, detail::RefBindingTag> &&
                         std::is_same_v<typename Binding::service_type, I>) {
      out.push_back(b.produce(view));
    } else if constexpr (std::is_same_v<btag, detail::InstanceBindingTag> &&
                         std::is_same_v<typename Binding::service_type, std::shared_ptr<I>>) {
      out.push_back(b.produce(view));
    } else if constexpr (std::is_same_v<btag, detail::FactoryBindingTag> &&
                         std::is_same_v<typename Binding::service_type, std::shared_ptr<I>>) {
      out.push_back(b.produce(view));
    } else if constexpr (std::is_same_v<btag, detail::MultiBindingTag> &&
                         std::is_same_v<typename Binding::service_type, I>) {
      auto v = b.produce(view);
      out.insert(out.end(), std::make_move_iterator(v.begin()), std::make_move_iterator(v.end()));
    }
  }

  Parent* parent_;
  std::tuple<Bindings...> bindings_;
  scope* current_scope_ = nullptr;
  std::pmr::memory_resource* memory_ = nullptr;
  resolution_logger logger_;
};

template <typename Parent, typename... Bindings>
[[nodiscard]] auto make_child_injector(Parent& parent, Bindings&&... bindings) {
  return child_injector<Parent, std::decay_t<Bindings>...>{parent,
                                                           std::forward<Bindings>(bindings)...};
}

} // namespace ctorwire

#endif // CTORWIRE_DETAIL_INJECTOR_HPP
