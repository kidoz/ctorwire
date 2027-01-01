// EXPECT-ERROR: ctorwire: more than one binding matches requested service type
#include <ctorwire/ctorwire.hpp>

struct Service {};

int main() {
  auto injector = ctorwire::make_injector(ctorwire::bind<Service>().to<Service>().as_transient(),
                                          ctorwire::bind<Service>().to<Service>().as_singleton());
  static_cast<void>(injector.resolve_all<Service>());
}
