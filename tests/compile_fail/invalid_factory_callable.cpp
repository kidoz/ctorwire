// EXPECT-ERROR: ctorwire: factory callable must be invocable as f() or f(resolver&)

#include <ctorwire/ctorwire.hpp>

#include <memory>

int main() {
  auto injector =
      ctorwire::make_injector(ctorwire::factory<int>([](int a, int b) { return a + b; }));
  return injector.resolve<int>();
}
