#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <exception>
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
  const auto v = injector.resolve_or<Plain>(Plain{.value = -1});
  REQUIRE(v.value == 99);
}

TEST_CASE("resolve_or returns the fallback when factory throws", "[resolve_or]") {
  auto injector = ctorwire::make_injector(
      ctorwire::factory<Plain>([] -> Plain { throw std::runtime_error{"boom"}; }));

  const auto v = injector.resolve_or<Plain>(Plain{.value = 7});
  REQUIRE(v.value == 7);
}

TEST_CASE("create_or yields fallback when a dependency factory throws", "[resolve_or]") {
  auto injector = ctorwire::make_injector(
      ctorwire::factory<Settings>([] -> Settings { throw std::runtime_error{"missing"}; }));

  const auto server = injector.create_or<Server>(Server{.settings = Settings{.port = 8080}});
  REQUIRE(server.settings.port == 8080);
}

namespace {
struct FallbackMoveError final : std::exception {};

struct ThrowingMove {
  ThrowingMove() = default;
  ThrowingMove(const ThrowingMove&) = delete;
  ThrowingMove& operator=(const ThrowingMove&) = delete;
  ThrowingMove& operator=(ThrowingMove&&) = delete;
  ~ThrowingMove() = default;
  // A deliberately throwing move exercises the fallback's exception contract.
  // NOLINTNEXTLINE(bugprone-unsafe-to-allow-exceptions)
  ThrowingMove(ThrowingMove&& /*other*/) noexcept(false) {
    throw FallbackMoveError{};
  }
};
} // namespace

TEST_CASE("fallback transfer can propagate an exception", "[fallback]") {
  auto injector = ctorwire::make_injector();
  injector.set_resolution_logger(
      [](std::string_view, std::string_view) { throw std::runtime_error{"resolution"}; });
  STATIC_REQUIRE(noexcept(injector.resolve_or(0)));
  STATIC_REQUIRE_FALSE(noexcept(injector.resolve_or(ThrowingMove{})));
  STATIC_REQUIRE_FALSE(noexcept(injector.create_or(ThrowingMove{})));
  REQUIRE_THROWS_AS(injector.resolve_or(ThrowingMove{}), FallbackMoveError);
  REQUIRE_THROWS_AS(injector.create_or(ThrowingMove{}), FallbackMoveError);
  STATIC_REQUIRE_FALSE(noexcept(ctorwire::bind<Plain>().to<Plain>().as_singleton()));
  STATIC_REQUIRE_FALSE(noexcept(ctorwire::bind_many<Plain>().to_singleton<Plain>()));
}
