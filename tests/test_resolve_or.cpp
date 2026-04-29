#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <stdexcept>

namespace {

struct Plain {
  int value = 5;
};

struct Settings {
  int port = 0;
};

struct Server {
  Settings settings;
};

} // namespace

template <> struct ctorwire::dependencies<Server> {
  using type = ctorwire::types<Settings>;
};

TEST_CASE("resolve_or returns the resolved value on success", "[resolve_or]") {
  auto injector = ctorwire::make_injector(ctorwire::instance<Plain>(Plain{.value = 99}));
  auto v = injector.resolve_or<Plain>(Plain{.value = -1});
  REQUIRE(v.value == 99);
}

TEST_CASE("resolve_or returns the fallback when factory throws", "[resolve_or]") {
  auto injector = ctorwire::make_injector(
      ctorwire::factory<Plain>([]() -> Plain { throw std::runtime_error{"boom"}; }));

  auto v = injector.resolve_or<Plain>(Plain{.value = 7});
  REQUIRE(v.value == 7);
}

TEST_CASE("create_or yields fallback when a dependency factory throws", "[resolve_or]") {
  auto injector = ctorwire::make_injector(
      ctorwire::factory<Settings>([]() -> Settings { throw std::runtime_error{"missing"}; }));

  auto server = injector.create_or<Server>(Server{.settings = Settings{.port = 8080}});
  REQUIRE(server.settings.port == 8080);
}
