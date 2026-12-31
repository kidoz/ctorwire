#include <ctorwire/ctorwire.hpp>

#include <print>

namespace {

struct Settings {
  int port = 8080;
};

struct Server {
  Settings settings; // NOLINT(misc-non-private-member-variables-in-classes)

  void serve() const {
    std::println("server listening on port {}", settings.port);
  }
};

} // namespace

template <> struct ctorwire::dependencies<Server> {
  using type = ctorwire::types<Settings>;
};

int main() try {
  auto injector = ctorwire::make_injector();
  const auto server = injector.create<Server>();
  server.serve();
  return 0;
} catch (...) {
  return 1;
}
