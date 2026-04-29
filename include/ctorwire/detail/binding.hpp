#ifndef CTORWIRE_DETAIL_BINDING_HPP
#define CTORWIRE_DETAIL_BINDING_HPP

#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "ctorwire/detail/diagnostics.hpp"
#include "ctorwire/detail/lifetime.hpp"
#include "ctorwire/detail/type_list.hpp"

namespace ctorwire::detail {

struct ToBindingTag {};
struct FactoryBindingTag {};
struct InstanceBindingTag {};
struct RefBindingTag {};
struct MultiBindingTag {};
struct UniqueBindingTag {};

template <typename Service, typename Impl, lifetime Lifetime, typename Label = void>
class ToBinding {
public:
  using tag = ToBindingTag;
  using service_type = Service;
  using impl_type = Impl;
  using label = Label;
  static constexpr lifetime lifetime_value = Lifetime;

  static_assert(std::is_same_v<Service, Impl> || std::is_base_of_v<Service, Impl>,
                "ctorwire: implementation type must derive from service type");
  static_assert(
      std::is_same_v<Service, Impl> || std::has_virtual_destructor_v<Service>,
      "ctorwire: service type with derived implementation must have a virtual destructor");

  ToBinding() {
    if constexpr (Lifetime == lifetime::singleton) {
      state_ = std::make_unique<SingletonState>();
    }
  }

  template <typename Resolver> std::shared_ptr<Service> produce(Resolver& resolver) {
    if constexpr (Lifetime == lifetime::singleton) {
      std::call_once(state_->once,
                     [&] { state_->instance = resolver.template construct_shared_<Impl>(); });
      return state_->instance;
    } else if constexpr (Lifetime == lifetime::scoped) {
      return resolver.template scope_get_or_create_<ToBinding, Impl>(
          [&] { return resolver.template construct_shared_<Impl>(); });
    } else {
      return resolver.template construct_shared_<Impl>();
    }
  }

private:
  struct SingletonState {
    std::once_flag once;
    std::shared_ptr<Service> instance;
  };
  std::unique_ptr<SingletonState> state_;
};

template <typename Service, typename Impl, typename Label = void> class UniqueBinding {
public:
  using tag = UniqueBindingTag;
  using service_type = Service;
  using impl_type = Impl;
  using label = Label;

  static_assert(std::is_same_v<Service, Impl> || std::is_base_of_v<Service, Impl>,
                "ctorwire: implementation type must derive from service type");
  static_assert(
      std::is_same_v<Service, Impl> || std::has_virtual_destructor_v<Service>,
      "ctorwire: service type with derived implementation must have a virtual destructor");

  template <typename Resolver> std::unique_ptr<Service> produce(Resolver& resolver) {
    return resolver.template construct_unique_<Impl>();
  }
};

template <typename Service, typename Impl, typename Label = void> class RefBinding {
public:
  using tag = RefBindingTag;
  using service_type = Service;
  using impl_type = Impl;
  using label = Label;

  static_assert(std::is_same_v<Service, Impl> || std::is_base_of_v<Service, Impl>,
                "ctorwire: to_ref implementation type must derive from service type");
  static_assert(
      std::is_same_v<Service, Impl> || std::has_virtual_destructor_v<Service>,
      "ctorwire: service type with derived implementation must have a virtual destructor");

  explicit RefBinding(Impl& ref) noexcept : ref_{&ref} {}

  template <typename Resolver>
  std::shared_ptr<Service> produce(Resolver& /*resolver*/) const noexcept {
    return std::shared_ptr<Service>{std::shared_ptr<void>{}, static_cast<Service*>(ref_)};
  }

private:
  Impl* ref_;
};

template <typename Callable, typename Resolver>
concept resolver_aware_factory =
    requires(Callable& callable, Resolver& resolver) { callable(resolver); };

template <typename Callable>
concept zero_arg_factory = requires(Callable& callable) { callable(); };

template <typename Service, typename Callable, typename Label = void> class FactoryBinding {
public:
  using tag = FactoryBindingTag;
  using service_type = Service;
  using label = Label;

  explicit FactoryBinding(Callable callable) : callable_{std::move(callable)} {}

  template <typename Resolver> Service produce(Resolver& resolver) {
    if constexpr (resolver_aware_factory<Callable, Resolver>) {
      return callable_(resolver);
    } else if constexpr (zero_arg_factory<Callable>) {
      return callable_();
    } else {
      static_assert(always_false_v<Callable>,
                    "ctorwire: factory callable must be invocable as f() or f(resolver&)");
    }
  }

private:
  Callable callable_;
};

// MemoizedFactoryBinding caches the result of the user callable using
// std::call_once, so repeated resolves return a copy of the same value.
// Service must be copy-constructible.
template <typename Service, typename Callable, typename Label = void> class MemoizedFactoryBinding {
public:
  using tag = FactoryBindingTag;
  using service_type = Service;
  using label = Label;

  static_assert(std::is_copy_constructible_v<Service>,
                "ctorwire: memoized_factory requires a copy-constructible service type");

  explicit MemoizedFactoryBinding(Callable callable)
      : callable_{std::move(callable)}, state_{std::make_unique<CacheState>()} {}

  template <typename Resolver> Service produce(Resolver& resolver) {
    std::call_once(state_->once, [&] {
      if constexpr (resolver_aware_factory<Callable, Resolver>) {
        state_->value.emplace(callable_(resolver));
      } else if constexpr (zero_arg_factory<Callable>) {
        state_->value.emplace(callable_());
      } else {
        static_assert(always_false_v<Callable>,
                      "ctorwire: factory callable must be invocable as f() or f(resolver&)");
      }
    });
    return *state_->value;
  }

private:
  struct CacheState {
    std::once_flag once;
    std::optional<Service> value;
  };
  Callable callable_;
  std::unique_ptr<CacheState> state_;
};

template <typename Service, typename Impl, lifetime Lifetime> class MultiEntry {
public:
  using impl_type = Impl;
  static constexpr lifetime lifetime_value = Lifetime;

  MultiEntry() {
    if constexpr (Lifetime == lifetime::singleton) {
      state_ = std::make_unique<SingletonState>();
    }
  }

  template <typename Resolver> std::shared_ptr<Service> resolve(Resolver& resolver) {
    if constexpr (Lifetime == lifetime::singleton) {
      std::call_once(state_->once,
                     [&] { state_->instance = resolver.template construct_shared_<Impl>(); });
      return state_->instance;
    } else if constexpr (Lifetime == lifetime::scoped) {
      return resolver.template scope_get_or_create_<MultiEntry, Impl>(
          [&] { return resolver.template construct_shared_<Impl>(); });
    } else {
      return resolver.template construct_shared_<Impl>();
    }
  }

private:
  struct SingletonState {
    std::once_flag once;
    std::shared_ptr<Service> instance;
  };
  std::unique_ptr<SingletonState> state_;
};

template <typename Service, typename Label = void, typename... Entries> class MultiBinding {
public:
  using tag = MultiBindingTag;
  using service_type = Service;
  using label = Label;

  template <typename Impl> [[nodiscard]] auto to() const noexcept {
    return chain_<Impl, lifetime::transient>();
  }

  template <typename Impl> [[nodiscard]] auto to_singleton() const noexcept {
    return chain_<Impl, lifetime::singleton>();
  }

  template <typename Impl> [[nodiscard]] auto to_scoped() const noexcept {
    return chain_<Impl, lifetime::scoped>();
  }

  template <typename Resolver> std::vector<std::shared_ptr<Service>> produce(Resolver& resolver) {
    std::vector<std::shared_ptr<Service>> result;
    if constexpr (sizeof...(Entries) > 0) {
      result.reserve(sizeof...(Entries));
      std::apply([&](auto&... es) { (result.push_back(es.resolve(resolver)), ...); }, entries_);
    }
    return result;
  }

private:
  template <typename Impl, lifetime Lifetime> [[nodiscard]] auto chain_() const noexcept {
    static_assert(std::is_same_v<Service, Impl> || std::is_base_of_v<Service, Impl>,
                  "ctorwire: implementation type must derive from service type");
    static_assert(
        std::is_same_v<Service, Impl> || std::has_virtual_destructor_v<Service>,
        "ctorwire: service type with derived implementation must have a virtual destructor");
    return MultiBinding<Service, Label, Entries..., MultiEntry<Service, Impl, Lifetime>>{};
  }

  std::tuple<Entries...> entries_;
};

template <typename Service, typename Label = void> class InstanceBinding {
public:
  using tag = InstanceBindingTag;
  using service_type = Service;
  using label = Label;

  explicit InstanceBinding(Service value) : value_{std::move(value)} {}

  template <typename Resolver> Service produce(Resolver& /*resolver*/) const {
    return value_;
  }

private:
  Service value_;
};

} // namespace ctorwire::detail

namespace ctorwire {

template <typename Service, typename Impl, typename Label = void>
class binding_with_target { // NOLINT(readability-identifier-naming)
public:
  [[nodiscard]] auto as_singleton() const noexcept {
    return detail::ToBinding<Service, Impl, lifetime::singleton, Label>{};
  }

  [[nodiscard]] auto as_transient() const noexcept {
    return detail::ToBinding<Service, Impl, lifetime::transient, Label>{};
  }

  [[nodiscard]] auto as_scoped() const noexcept {
    return detail::ToBinding<Service, Impl, lifetime::scoped, Label>{};
  }

  [[nodiscard]] auto as_unique() const noexcept {
    return detail::UniqueBinding<Service, Impl, Label>{};
  }
};

template <typename Service, typename Label = void>
class binding_builder { // NOLINT(readability-identifier-naming)
public:
  template <typename Impl> [[nodiscard]] auto to() const noexcept {
    static_assert(std::is_same_v<Service, Impl> || std::is_base_of_v<Service, Impl>,
                  "ctorwire: implementation type must derive from service type");
    static_assert(
        std::is_same_v<Service, Impl> || std::has_virtual_destructor_v<Service>,
        "ctorwire: service type with derived implementation must have a virtual destructor");
    return binding_with_target<Service, Impl, Label>{};
  }

  template <typename Impl> [[nodiscard]] auto to_ref(Impl& ref) const noexcept {
    return detail::RefBinding<Service, Impl, Label>{ref};
  }
};

template <typename Service, typename Label = void> [[nodiscard]] auto bind() noexcept {
  return binding_builder<Service, Label>{};
}

template <typename Service, typename Label = void, typename Callable>
[[nodiscard]] auto factory(Callable&& callable) {
  return detail::FactoryBinding<Service, std::decay_t<Callable>, Label>{
      std::forward<Callable>(callable)};
}

template <typename Service, typename Label = void, typename Callable>
[[nodiscard]] auto memoized_factory(Callable&& callable) {
  return detail::MemoizedFactoryBinding<Service, std::decay_t<Callable>, Label>{
      std::forward<Callable>(callable)};
}

template <typename Service, typename Label = void> [[nodiscard]] auto instance(Service value) {
  return detail::InstanceBinding<Service, Label>{std::move(value)};
}

template <typename Service, typename Label = void> [[nodiscard]] auto bind_many() noexcept {
  return detail::MultiBinding<Service, Label>{};
}

// bind_one_of<I, Impl>() registers Impl as one contribution to interface I, using Impl
// itself as the disambiguating label. This lets you write multiple bindings for the same
// interface without inventing tag types; resolve them all together via resolve_all<I>().
template <typename Service, typename Impl> [[nodiscard]] auto bind_one_of() noexcept {
  static_assert(std::is_same_v<Service, Impl> || std::is_base_of_v<Service, Impl>,
                "ctorwire: implementation type must derive from service type");
  static_assert(
      std::is_same_v<Service, Impl> || std::has_virtual_destructor_v<Service>,
      "ctorwire: service type with derived implementation must have a virtual destructor");
  return binding_with_target<Service, Impl, Impl>{};
}

} // namespace ctorwire

#endif // CTORWIRE_DETAIL_BINDING_HPP
