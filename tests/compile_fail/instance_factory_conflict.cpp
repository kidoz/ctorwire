// EXPECT-ERROR: ctorwire: cannot have both instance and factory binding for the same service

#include <ctorwire/ctorwire.hpp>

#include <memory>

int main() {
  auto injector =
      ctorwire::make_injector(ctorwire::instance<int>(1), ctorwire::factory<int>([] { return 2; }));
  return injector.resolve<int>();
}
