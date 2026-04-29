#ifndef CTORWIRE_SCOPE_HPP
#define CTORWIRE_SCOPE_HPP

#include <memory>
#include <typeindex>
#include <unordered_map>
#include <utility>

namespace ctorwire {

class scope { // NOLINT(readability-identifier-naming)
public:
  scope() = default;
  scope(const scope&) = delete;
  scope(scope&&) noexcept = default;
  scope& operator=(const scope&) = delete;
  scope& operator=(scope&&) noexcept = default;
  ~scope() = default;

  // get_or_create caches one shared_ptr<T> per Key, where Key is a binding's
  // own type. This keeps two scoped bindings with the same Impl but different
  // labels (or different services) cached as distinct instances within a scope.
  template <typename Key, typename T, typename Creator>
  std::shared_ptr<T> get_or_create(Creator&& creator) {
    const auto idx = std::type_index{typeid(Key)};
    if (const auto it = cache_.find(idx); it != cache_.end()) {
      return std::static_pointer_cast<T>(it->second);
    }
    std::shared_ptr<T> created = std::forward<Creator>(creator)();
    cache_.emplace(idx, std::static_pointer_cast<void>(created));
    return created;
  }

  void clear() noexcept {
    cache_.clear();
  }

  [[nodiscard]] bool empty() const noexcept {
    return cache_.empty();
  }

private:
  std::unordered_map<std::type_index, std::shared_ptr<void>> cache_;
};

} // namespace ctorwire

#endif // CTORWIRE_SCOPE_HPP
