#ifndef CTORWIRE_DETAIL_TYPE_LIST_HPP
#define CTORWIRE_DETAIL_TYPE_LIST_HPP

#include <cstddef>
#include <memory>
#include <type_traits>
#include <vector>

namespace ctorwire {

template <typename... Ts> struct types { // NOLINT(readability-identifier-naming)
  static constexpr std::size_t size = sizeof...(Ts);
};

template <typename T> struct dependencies { // NOLINT(readability-identifier-naming)
  using type = types<>;
};

template <typename T> using dependencies_t = dependencies<T>::type;

// named<Label, T> wraps a dependency type with a tag for named-binding resolution.
// Use it inside `dependencies<T>::type` when a constructor argument should be resolved
// against a labeled binding, e.g. `types<named<PrimaryDb, std::shared_ptr<IDb>>>`.
template <typename Label, typename T> struct named { // NOLINT(readability-identifier-naming)
};

} // namespace ctorwire

namespace ctorwire::detail {

template <typename T> struct IsTypesList : std::false_type {};

template <typename... Ts> struct IsTypesList<types<Ts...>> : std::true_type {};

template <typename T> inline constexpr bool is_types_list_v = IsTypesList<T>::value;

template <typename T> struct IsSharedPtr : std::false_type {};

template <typename T> struct IsSharedPtr<std::shared_ptr<T>> : std::true_type {
  using element_type = T;
};

template <typename T> inline constexpr bool is_shared_ptr_v = IsSharedPtr<T>::value;

template <typename T> struct SharedPtrElement {};

template <typename T> struct SharedPtrElement<std::shared_ptr<T>> {
  using type = T;
};

template <typename T> using shared_ptr_element_t = SharedPtrElement<T>::type;

template <typename T> struct IsVectorOfShared : std::false_type {};

template <typename U, typename A>
struct IsVectorOfShared<std::vector<std::shared_ptr<U>, A>> : std::true_type {};

template <typename T> inline constexpr bool is_vector_of_shared_v = IsVectorOfShared<T>::value;

template <typename T> struct VectorOfSharedElement {};

template <typename U, typename A> struct VectorOfSharedElement<std::vector<std::shared_ptr<U>, A>> {
  using type = U;
};

template <typename T> using vector_of_shared_element_t = VectorOfSharedElement<T>::type;

template <typename T> struct IsUniquePtr : std::false_type {};

template <typename U, typename D> struct IsUniquePtr<std::unique_ptr<U, D>> : std::true_type {};

template <typename T> inline constexpr bool is_unique_ptr_v = IsUniquePtr<T>::value;

template <typename T> struct UniquePtrElement {};

template <typename U, typename D> struct UniquePtrElement<std::unique_ptr<U, D>> {
  using type = U;
};

template <typename T> using unique_ptr_element_t = UniquePtrElement<T>::type;

template <typename T> struct IsWeakPtr : std::false_type {};

template <typename U> struct IsWeakPtr<std::weak_ptr<U>> : std::true_type {};

template <typename T> inline constexpr bool is_weak_ptr_v = IsWeakPtr<T>::value;

template <typename T> struct WeakPtrElement {};

template <typename U> struct WeakPtrElement<std::weak_ptr<U>> {
  using type = U;
};

template <typename T> using weak_ptr_element_t = WeakPtrElement<T>::type;

template <typename Needle, typename List> struct ContainsType : std::false_type {};

template <typename Needle, typename... Hs>
struct ContainsType<Needle, types<Hs...>>
    : std::bool_constant<(std::is_same_v<Needle, Hs> || ...)> {};

template <typename Needle, typename List>
inline constexpr bool contains_type_v = ContainsType<Needle, List>::value;

template <typename List, typename T> struct ExtendVisited;

template <typename... Vs, typename T> struct ExtendVisited<types<Vs...>, T> {
  using type = types<Vs..., T>;
};

template <typename List, typename T> using extend_visited_t = ExtendVisited<List, T>::type;

template <typename T> struct IsNamed : std::false_type {};

template <typename L, typename T> struct IsNamed<named<L, T>> : std::true_type {};

template <typename T> inline constexpr bool is_named_v = IsNamed<T>::value;

template <typename T> struct NamedLabel {
  using type = void;
};

template <typename L, typename T> struct NamedLabel<named<L, T>> {
  using type = L;
};

template <typename T> using named_label_t = NamedLabel<T>::type;

template <typename T> struct NamedInner {
  using type = T;
};

template <typename L, typename T> struct NamedInner<named<L, T>> {
  using type = T;
};

template <typename T> using named_inner_t = NamedInner<T>::type;

// Runtime cycle keys collapse pointer/collection wrappers onto the service type
// so resolve<shared_ptr<I>> and resolve_all<I> share one reentry family.
template <typename T> struct CycleService {
  using type = T;
};

template <typename T> struct CycleService<std::shared_ptr<T>> {
  using type = T;
};

template <typename T, typename D> struct CycleService<std::unique_ptr<T, D>> {
  using type = T;
};

template <typename T> struct CycleService<std::weak_ptr<T>> {
  using type = T;
};

template <typename T, typename A> struct CycleService<std::vector<std::shared_ptr<T>, A>> {
  using type = T;
};

template <typename T> using cycle_service_t = CycleService<T>::type;

template <typename T> struct CycleKeyType {
  using type = cycle_service_t<T>;
};

template <typename Label, typename T> struct CycleKeyType<named<Label, T>> {
  using type = named<Label, cycle_service_t<T>>;
};

template <typename T> using cycle_key_type_t = CycleKeyType<T>::type;

} // namespace ctorwire::detail

#endif // CTORWIRE_DETAIL_TYPE_LIST_HPP
