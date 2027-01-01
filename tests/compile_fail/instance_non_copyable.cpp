// EXPECT-ERROR: ctorwire: instance requires a copy-constructible service type
#include <ctorwire/ctorwire.hpp>

#include <memory>

int main() {
  static_cast<void>(ctorwire::instance<std::unique_ptr<int>>(std::make_unique<int>(1)));
}
