// EXPECT-ERROR: ctorwire: dependency cycle detected

#include <ctorwire/ctorwire.hpp>

struct Primary {};
struct Replica {};

int main() {
  using First = ctorwire::named<Primary, int>;
  using Second = ctorwire::named<Replica, int>;
  auto injector = ctorwire::make_injector(ctorwire::factory<int, Primary>([](auto& resolver) {
                                            return resolver.template resolve<Second>();
                                          }),
                                          ctorwire::factory<int, Replica>([](auto& resolver) {
                                            return resolver.template resolve<First>();
                                          }));
  return injector.resolve<First>();
}
