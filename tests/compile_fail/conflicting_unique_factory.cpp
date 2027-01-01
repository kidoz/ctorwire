// EXPECT-ERROR: ctorwire: conflicting bindings for the same service
#include <ctorwire/ctorwire.hpp>

#include <memory>

struct Service {};

int main() {
  auto injector = ctorwire::make_injector(
      ctorwire::bind<Service>().to<Service>().as_unique(),
      ctorwire::factory<std::unique_ptr<Service>>([] { return std::make_unique<Service>(); }));
  static_cast<void>(injector.resolve<std::unique_ptr<Service>>());
}
