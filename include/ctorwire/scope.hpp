#ifndef CTORWIRE_SCOPE_HPP
#define CTORWIRE_SCOPE_HPP

#include <any>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <variant>

namespace ctorwire {

namespace detail {
struct ScopeSlot {};
using ScopeToken = std::shared_ptr<const ScopeSlot>;
} // namespace detail

class scope { // NOLINT(readability-identifier-naming)
public:
  scope() = default;
  scope(const scope&) = delete;
  scope(scope&&) noexcept = default;
  scope& operator=(const scope&) = delete;
  scope& operator=(scope&&) noexcept = default;
  ~scope() = default;

  template <typename Key, typename T, typename Creator>
  std::shared_ptr<T> get_or_create(Creator&& creator) {
    return lookup<T>(std::type_index{typeid(Key)}, std::forward<Creator>(creator));
  }

  // Retain the token so a later injector cannot reuse a destroyed binding's address.
  template <typename T, typename Creator>
  std::shared_ptr<T> get_or_create(const detail::ScopeToken& token, Creator&& creator) {
    return lookup<T>(token, std::forward<Creator>(creator));
  }

  void clear() noexcept {
    cache_.clear();
  }

  [[nodiscard]] bool empty() const noexcept {
    return cache_.empty();
  }

private:
  using KeyType = std::variant<std::type_index, detail::ScopeToken>;

  template <typename T, typename Creator>
  std::shared_ptr<T> lookup(const KeyType& key, Creator&& creator) {
    if (const auto it = cache_.find(key); it != cache_.end()) {
      return std::any_cast<std::shared_ptr<T>>(it->second);
    }
    std::shared_ptr<T> created = std::forward<Creator>(creator)();
    cache_.emplace(key, created);
    return created;
  }

  std::unordered_map<KeyType, std::any> cache_;
};

} // namespace ctorwire

#endif // CTORWIRE_SCOPE_HPP
