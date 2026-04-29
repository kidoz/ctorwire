// EXPECT-ERROR: ctorwire: dependency cycle detected
//
// A depends on shared_ptr<B>; B depends on shared_ptr<A>. Without cycle
// detection the compiler would hit max template instantiation depth. With
// cycle detection it must fail at compile time with the documented diagnostic.

#include <ctorwire/ctorwire.hpp>

#include <memory>

struct A;
struct B;

struct A {
  std::shared_ptr<B> b;
};

struct B {
  std::shared_ptr<A> a;
};

template <> struct ctorwire::dependencies<A> {
  using type = ctorwire::types<std::shared_ptr<B>>;
};

template <> struct ctorwire::dependencies<B> {
  using type = ctorwire::types<std::shared_ptr<A>>;
};

int main() {
  auto injector = ctorwire::make_injector();
  auto a = injector.create<A>();
  (void)a;
  return 0;
}
