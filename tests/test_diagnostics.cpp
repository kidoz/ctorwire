#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <expected>
#include <type_traits>

namespace {

struct Plain {};

struct Multi {
  int a = 0;
  int b = 0;
};

struct Dep {
  int value = 1;
};

} // namespace

template <> struct ctorwire::dependencies<Multi> {
  using type = ctorwire::types<int, int>;
};

template <> struct ctorwire::dependencies<Dep> {
  using type = ctorwire::types<>;
};

TEST_CASE("default dependencies trait yields empty list", "[diagnostics]") {
  STATIC_REQUIRE(std::is_same_v<ctorwire::dependencies_t<Plain>, ctorwire::types<>>);
  STATIC_REQUIRE(ctorwire::dependencies_t<Plain>::size == 0);
}

TEST_CASE("specialized dependencies trait reports declared parameters", "[diagnostics]") {
  STATIC_REQUIRE(std::is_same_v<ctorwire::dependencies_t<Multi>, ctorwire::types<int, int>>);
  STATIC_REQUIRE(ctorwire::dependencies_t<Multi>::size == 2);
}

TEST_CASE("explicitly empty dependencies still default-construct", "[diagnostics]") {
  auto injector = ctorwire::make_injector();
  const auto dep = injector.create<Dep>();
  REQUIRE(dep.value == 1);
}

TEST_CASE("lifetime enum values are distinct", "[diagnostics]") {
  STATIC_REQUIRE(ctorwire::lifetime::transient != ctorwire::lifetime::singleton);
}

namespace {

struct ThrowingDiag {
  ThrowingDiag() {
    throw 42; // NOLINT(bugprone-std-exception-baseclass) intentionally non-std for catch(...) test
  }
};

struct Tag {};

} // namespace

TEST_CASE("error record exposes message, default and explicit location", "[diagnostics]") {
  const ctorwire::error def;
  REQUIRE(def.message.empty());
  const auto loc = std::source_location::current();
  const ctorwire::error explicit_err{"boom", loc};
  REQUIRE(explicit_err.message == "boom");
  REQUIRE(explicit_err.location.line() == loc.line());
}

TEST_CASE("try_resolve error identifies requested type, operation, and unknown exception",
          "[diagnostics]") {
  auto injector = ctorwire::make_injector();
  const auto res = injector.try_resolve<ThrowingDiag>();
  REQUIRE_FALSE(res.has_value());
  REQUIRE(res.error().message.starts_with("ctorwire: resolve failed for "));
  REQUIRE(res.error().message.contains("ThrowingDiag"));
  REQUIRE(res.error().message.contains("unknown exception"));
}

TEST_CASE("try_create error identifies requested type and operation", "[diagnostics]") {
  auto injector = ctorwire::make_injector();
  const auto res = injector.try_create<ThrowingDiag>();
  REQUIRE_FALSE(res.has_value());
  REQUIRE(res.error().message.starts_with("ctorwire: create failed for "));
  REQUIRE(res.error().message.contains("ThrowingDiag"));
}

TEST_CASE("try_resolve on named type yields expected of unwrapped inner type", "[diagnostics]") {
  auto injector = ctorwire::make_injector(ctorwire::instance<int, Tag>(5));
  const auto res = injector.try_resolve<ctorwire::named<Tag, int>>();
  static_assert(std::is_same_v<std::decay_t<decltype(res)>, std::expected<int, ctorwire::error>>);
  REQUIRE(res.has_value());
  REQUIRE(*res == 5);
}

TEST_CASE("try_resolve named failure identifies the labeled request type", "[diagnostics]") {
  auto injector = ctorwire::make_injector(ctorwire::factory<ThrowingDiag, Tag>(
      [] -> ThrowingDiag { throw 42; })); // NOLINT(bugprone-std-exception-baseclass)
  const auto res = injector.try_resolve<ctorwire::named<Tag, ThrowingDiag>>();
  REQUIRE_FALSE(res.has_value());
  REQUIRE(res.error().message.contains("Tag"));
  REQUIRE(res.error().message.contains("ThrowingDiag"));
}
