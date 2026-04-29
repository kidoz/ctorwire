#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>

namespace {

struct IHandler {
  IHandler() = default;
  IHandler(const IHandler&) = default;
  IHandler(IHandler&&) = default;
  IHandler& operator=(const IHandler&) = default;
  IHandler& operator=(IHandler&&) = default;
  virtual ~IHandler() = default;
  [[nodiscard]] virtual int kind() const = 0;
};

struct DefaultHandler final : IHandler {
  [[nodiscard]] int kind() const override {
    return 7;
  }
};

struct Concrete {
  int value = 11;
};

} // namespace

TEST_CASE("as_unique resolves through unique_ptr", "[unique]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<IHandler>().to<DefaultHandler>().as_unique());

  auto first = injector.resolve<std::unique_ptr<IHandler>>();
  auto second = injector.resolve<std::unique_ptr<IHandler>>();

  REQUIRE(first);
  REQUIRE(second);
  REQUIRE(first.get() != second.get()); // each call yields a fresh owner
  REQUIRE(first->kind() == 7);
}

TEST_CASE("resolve<unique_ptr<Concrete>> auto-constructs when no binding exists", "[unique]") {
  auto injector = ctorwire::make_injector();
  auto value = injector.resolve<std::unique_ptr<Concrete>>();
  REQUIRE(value);
  REQUIRE(value->value == 11);
}

TEST_CASE("named unique binding resolves with label", "[unique]") {
  struct Primary {};
  struct AltHandler final : IHandler {
    [[nodiscard]] int kind() const override {
      return 99;
    }
  };

  auto injector =
      ctorwire::make_injector(ctorwire::bind<IHandler, Primary>().to<AltHandler>().as_unique());

  auto handler = injector.resolve<ctorwire::named<Primary, std::unique_ptr<IHandler>>>();
  REQUIRE(handler->kind() == 99);
}
