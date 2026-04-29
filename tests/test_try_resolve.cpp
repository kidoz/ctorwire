#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <stdexcept>
#include <string>

namespace {

struct Throwing {
  Throwing() {
    throw std::runtime_error{"ctor exploded"};
  }
};

struct Plain {
  int value = 7;
};

struct Composite {
  explicit Composite(Throwing /*unused*/, Plain p) : plain{p} {}
  Plain plain; // NOLINT(misc-non-private-member-variables-in-classes)
};

} // namespace

template <> struct ctorwire::dependencies<Composite> {
  using type = ctorwire::types<Throwing, Plain>;
};

TEST_CASE("try_resolve returns the value on success", "[try_resolve]") {
  auto injector = ctorwire::make_injector(ctorwire::instance<Plain>(Plain{.value = 11}));
  auto result = injector.try_resolve<Plain>();
  REQUIRE(result.has_value());
  REQUIRE(result->value == 11);
}

TEST_CASE("try_resolve captures throwing constructor as ctorwire::error", "[try_resolve]") {
  auto injector = ctorwire::make_injector();
  auto result = injector.try_resolve<Throwing>();
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().message.starts_with("ctorwire:"));
  REQUIRE(result.error().message.contains("ctor exploded"));
}

TEST_CASE("try_resolve carries source_location", "[try_resolve]") {
  auto injector = ctorwire::make_injector();
  auto result = injector.try_resolve<Throwing>();
  REQUIRE_FALSE(result.has_value());
  // The default source_location is taken at the call site of try_resolve.
  REQUIRE(std::string{result.error().location.file_name()}.contains("test_try_resolve.cpp"));
}

TEST_CASE("try_create propagates throwing dependency", "[try_resolve]") {
  auto injector = ctorwire::make_injector(ctorwire::instance<Plain>(Plain{.value = 3}));
  auto result = injector.try_create<Composite>();
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().message.contains("ctor exploded"));
}

TEST_CASE("try_resolve error message lists available bindings", "[try_resolve]") {
  auto injector = ctorwire::make_injector(ctorwire::instance<Plain>(Plain{.value = 3}));
  auto result = injector.try_resolve<Throwing>();
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().message.contains("Available bindings:"));
  REQUIRE(result.error().message.contains("Plain"));
}
