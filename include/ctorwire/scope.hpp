#ifndef CTORWIRE_SCOPE_HPP
#define CTORWIRE_SCOPE_HPP

#include <any>
#include <memory>
#include <unordered_map>
#include <utility>

namespace ctorwire {

namespace detail {
struct ScopeSlot {};
using ScopeToken = std::shared_ptr<const ScopeSlot>;
template <typename, typename> class ChainResolver;
} // namespace detail

class scope { // NOLINT(readability-identifier-naming)
public:
  scope() = default;
  scope(const scope&) = delete;
  scope(scope&&) = delete;
  scope& operator=(const scope&) = delete;
  scope& operator=(scope&&) = delete;
  ~scope() = default;

  void clear() noexcept {
    cache_.clear();
  }

  [[nodiscard]] bool empty() const noexcept {
    return cache_.empty();
  }

private:
  template <typename, typename> friend class detail::ChainResolver;

  // Retain the token so a later injector cannot reuse a destroyed binding's address.
  template <typename T, typename Creator>
  std::shared_ptr<T> get_or_create(const detail::ScopeToken& token, Creator&& creator) {
    if (const auto it = cache_.find(token); it != cache_.end()) {
      return std::any_cast<std::shared_ptr<T>>(it->second);
    }
    std::shared_ptr<T> created = std::forward<Creator>(creator)();
    // A reentrant creator may already have published this slot.
    if (const auto it = cache_.find(token); it != cache_.end()) {
      return std::any_cast<std::shared_ptr<T>>(it->second);
    }
    cache_.emplace(token, created);
    return created;
  }

  std::unordered_map<detail::ScopeToken, std::any> cache_;
};

} // namespace ctorwire

#endif // CTORWIRE_SCOPE_HPP
