// EXPECT-ERROR: ctorwire: service type with derived implementation must have a virtual destructor

#include <ctorwire/ctorwire.hpp>

struct PlainBase {
  int value = 0;
};

struct Derived final : PlainBase {};

int main() {
  auto binding = ctorwire::bind<PlainBase>().to<Derived>();
  (void)binding;
  return 0;
}
