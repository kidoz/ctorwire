#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>
#include <utility>

namespace {

struct ILogger {
  ILogger() = default;
  ILogger(const ILogger&) = default;
  ILogger(ILogger&&) = default;
  ILogger& operator=(const ILogger&) = default;
  ILogger& operator=(ILogger&&) = default;
  virtual ~ILogger() = default;
  [[nodiscard]] virtual int kind() const = 0;
};

struct ParentLogger final : ILogger {
  [[nodiscard]] int kind() const override {
    return 1;
  }
};

struct ChildLogger final : ILogger {
  [[nodiscard]] int kind() const override {
    return 2;
  }
};

struct IClock {
  IClock() = default;
  IClock(const IClock&) = default;
  IClock(IClock&&) = default;
  IClock& operator=(const IClock&) = default;
  IClock& operator=(IClock&&) = default;
  virtual ~IClock() = default;
  [[nodiscard]] virtual int now() const = 0;
};

struct FixedClock final : IClock {
  [[nodiscard]] int now() const override {
    return 42;
  }
};

struct App {
  explicit App(std::shared_ptr<ILogger> logger, std::shared_ptr<IClock> clock)
      : logger_{std::move(logger)}, clock_{std::move(clock)} {}

  [[nodiscard]] ILogger& logger() const {
    return *logger_;
  }
  [[nodiscard]] IClock& clock() const {
    return *clock_;
  }

private:
  std::shared_ptr<ILogger> logger_;
  std::shared_ptr<IClock> clock_;
};

} // namespace

template <> struct ctorwire::dependencies<App> {
  using type = ctorwire::types<std::shared_ptr<ILogger>, std::shared_ptr<IClock>>;
};

TEST_CASE("child injector falls back to parent for missing bindings", "[child]") {
  auto parent =
      ctorwire::make_injector(ctorwire::bind<IClock>().to<FixedClock>().as_singleton(),
                              ctorwire::bind<ILogger>().to<ParentLogger>().as_singleton());

  auto child = ctorwire::make_child_injector(parent);

  auto logger = child.resolve<std::shared_ptr<ILogger>>();
  auto clock = child.resolve<std::shared_ptr<IClock>>();

  REQUIRE(logger != nullptr);
  REQUIRE(clock != nullptr);
  REQUIRE(logger->kind() == 1);
  REQUIRE(clock->now() == 42);
}

TEST_CASE("child injector overrides parent bindings locally", "[child]") {
  auto parent =
      ctorwire::make_injector(ctorwire::bind<IClock>().to<FixedClock>().as_singleton(),
                              ctorwire::bind<ILogger>().to<ParentLogger>().as_singleton());

  auto child = ctorwire::make_child_injector(
      parent, ctorwire::bind<ILogger>().to<ChildLogger>().as_singleton());

  // ILogger comes from the child override; IClock falls through to parent.
  auto logger = child.resolve<std::shared_ptr<ILogger>>();
  auto clock = child.resolve<std::shared_ptr<IClock>>();

  REQUIRE(logger->kind() == 2);
  REQUIRE(clock->now() == 42);
}

TEST_CASE("create on a child resolves dependencies across both injectors", "[child]") {
  auto parent =
      ctorwire::make_injector(ctorwire::bind<IClock>().to<FixedClock>().as_singleton(),
                              ctorwire::bind<ILogger>().to<ParentLogger>().as_singleton());

  auto child = ctorwire::make_child_injector(
      parent, ctorwire::bind<ILogger>().to<ChildLogger>().as_singleton());

  auto app = child.create<App>();
  REQUIRE(app.logger().kind() == 2);
  REQUIRE(app.clock().now() == 42);
}

TEST_CASE("child injector preserves parent singleton identity", "[child]") {
  auto parent = ctorwire::make_injector(ctorwire::bind<IClock>().to<FixedClock>().as_singleton());

  auto direct = parent.resolve<std::shared_ptr<IClock>>();

  auto child = ctorwire::make_child_injector(parent);
  auto via_child = child.resolve<std::shared_ptr<IClock>>();

  REQUIRE(direct.get() == via_child.get());
}

TEST_CASE("child resolve<App> applies child overrides for unbound concrete types", "[child]") {
  // Regression: child.resolve<App>() previously delegated to the parent for
  // any value-type without a local factory/instance binding, which silently
  // bypassed child overrides for App's dependencies.
  auto parent =
      ctorwire::make_injector(ctorwire::bind<IClock>().to<FixedClock>().as_singleton(),
                              ctorwire::bind<ILogger>().to<ParentLogger>().as_singleton());

  auto child = ctorwire::make_child_injector(
      parent, ctorwire::bind<ILogger>().to<ChildLogger>().as_singleton());

  auto app = child.resolve<App>();
  REQUIRE(app.logger().kind() == 2); // child's ChildLogger, not parent's ParentLogger
  REQUIRE(app.clock().now() == 42);
}

TEST_CASE("nested child injectors stack overrides correctly", "[child]") {
  auto parent =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<ParentLogger>().as_singleton());
  auto level1 = ctorwire::make_child_injector(
      parent, ctorwire::bind<IClock>().to<FixedClock>().as_singleton());
  auto level2 = ctorwire::make_child_injector(
      level1, ctorwire::bind<ILogger>().to<ChildLogger>().as_singleton());

  REQUIRE(level2.resolve<std::shared_ptr<ILogger>>()->kind() == 2);
  REQUIRE(level2.resolve<std::shared_ptr<IClock>>()->now() == 42);
  REQUIRE(level1.resolve<std::shared_ptr<ILogger>>()->kind() == 1);
}
