// EXPECT-ERROR: ctorwire: type is not constructible from declared dependencies

#include <ctorwire/ctorwire.hpp>

struct A {
  int value = 0;
};

struct B {
  // Only constructs from int, not from A.
  explicit B(int x) : v{x} {}
  int v;
};

template <> struct ctorwire::dependencies<B> {
  using type = ctorwire::types<A>;
};

int main() {
  auto injector = ctorwire::make_injector();
  auto b = injector.create<B>();
  (void)b;
  return 0;
}
