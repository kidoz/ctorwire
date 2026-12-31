// EXPECT-ERROR: ctorwire: more than one factory binding matches requested service type

#include <ctorwire/ctorwire.hpp>

#include <memory>

int main() {
  auto injector = ctorwire::make_injector(ctorwire::factory<int>([] { return 1; }),
                                          ctorwire::factory<int>([] { return 2; }));
  return injector.resolve<int>();
}
