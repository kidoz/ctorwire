#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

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
