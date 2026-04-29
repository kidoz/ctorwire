#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>

namespace {

struct ICounter {
  ICounter() = default;
  ICounter(const ICounter&) = default;
  ICounter(ICounter&&) = default;
  ICounter& operator=(const ICounter&) = default;
  ICounter& operator=(ICounter&&) = default;
  virtual ~ICounter() = default;
  [[nodiscard]] virtual int instance_id() const = 0;
};

struct CountedCounter final : ICounter {
  CountedCounter() = default;
  [[nodiscard]] int instance_id() const override {
    return id_;
  }

  static inline int constructed = 0; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

private:
  int id_{++constructed};
};

} // namespace

TEST_CASE("singleton binding returns same instance across resolves", "[singleton]") {
  CountedCounter::constructed = 0;
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ICounter>().to<CountedCounter>().as_singleton());

  auto first = injector.resolve<std::shared_ptr<ICounter>>();
  auto second = injector.resolve<std::shared_ptr<ICounter>>();

  REQUIRE(first.get() == second.get());
  REQUIRE(first->instance_id() == second->instance_id());
  REQUIRE(CountedCounter::constructed == 1);
}

TEST_CASE("singleton survives multiple intermediate resolves", "[singleton]") {
  CountedCounter::constructed = 0;
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ICounter>().to<CountedCounter>().as_singleton());

  for (int i = 0; i < 5; ++i) {
    auto handle = injector.resolve<std::shared_ptr<ICounter>>();
    REQUIRE(handle->instance_id() == 1);
  }
  REQUIRE(CountedCounter::constructed == 1);
}
