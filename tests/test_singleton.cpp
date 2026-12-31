#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <functional>
#include <memory>
#include <stdexcept>
#include <string>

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

struct Reenter {
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
  static inline std::function<void()> on_construct{};

  Reenter() {
    if (on_construct) {
      on_construct();
    }
  }
};

} // namespace

TEST_CASE("singleton binding returns same instance across resolves", "[singleton]") {
  CountedCounter::constructed = 0;
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ICounter>().to<CountedCounter>().as_singleton());

  const auto first = injector.resolve<std::shared_ptr<ICounter>>();
  const auto second = injector.resolve<std::shared_ptr<ICounter>>();

  REQUIRE(first.get() == second.get());
  REQUIRE(first->instance_id() == second->instance_id());
  REQUIRE(CountedCounter::constructed == 1);
}

TEST_CASE("singleton survives multiple intermediate resolves", "[singleton]") {
  CountedCounter::constructed = 0;
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ICounter>().to<CountedCounter>().as_singleton());

  for (int i = 0; i < 5; ++i) {
    const auto handle = injector.resolve<std::shared_ptr<ICounter>>();
    REQUIRE(handle->instance_id() == 1);
  }
  REQUIRE(CountedCounter::constructed == 1);
}

TEST_CASE("reentering resolve while a singleton is under construction throws", "[singleton]") {
  auto injector = ctorwire::make_injector(ctorwire::bind<Reenter>().to<Reenter>().as_singleton());
  Reenter::on_construct = [&injector] { injector.resolve<std::shared_ptr<Reenter>>(); };

  try {
    injector.resolve<std::shared_ptr<Reenter>>();
    FAIL("expected a dependency cycle");
  } catch (const std::runtime_error& ex) {
    REQUIRE(std::string{ex.what()}.contains("dependency cycle"));
  }

  Reenter::on_construct = nullptr;
  const auto created = injector.resolve<std::shared_ptr<Reenter>>();
  REQUIRE(created != nullptr);
}

TEST_CASE("aggregate singleton initialization rejects reentry and permits a retry", "[singleton]") {
  auto injector = ctorwire::make_injector(ctorwire::bind_many<Reenter>().to_singleton<Reenter>());
  Reenter::on_construct = [&injector] { static_cast<void>(injector.resolve_all<Reenter>()); };
  REQUIRE_THROWS_AS(injector.resolve_all<Reenter>(), std::runtime_error);
  Reenter::on_construct = nullptr;
  REQUIRE(injector.resolve_all<Reenter>().size() == 1);
}
