// EXPECT-ERROR: ctorwire: more than one instance binding matches requested service type

#include <ctorwire/ctorwire.hpp>

#include <memory>

int main() {
  auto injector = ctorwire::make_injector(ctorwire::instance<int>(1), ctorwire::instance<int>(2));
  return injector.resolve<int>();
}
