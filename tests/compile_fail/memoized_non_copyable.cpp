// EXPECT-ERROR: ctorwire: memoized_factory requires a copy-constructible service type

#include <ctorwire/ctorwire.hpp>

#include <memory>

int main() {
  auto injector = ctorwire::make_injector(
      ctorwire::memoized_factory<std::unique_ptr<int>>([] { return std::make_unique<int>(1); }));
  (void)injector;
  return 0;
}
