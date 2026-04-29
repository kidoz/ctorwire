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
  [[nodiscard]] virtual int count() const = 0;
  virtual void bump() = 0;
};

struct CountingLogger final : ILogger {
  int n = 0; // NOLINT(misc-non-private-member-variables-in-classes)
  [[nodiscard]] int count() const override {
    return n;
  }
  void bump() override {
    ++n;
  }
};

struct App {
  explicit App(std::shared_ptr<ILogger> logger) : logger_{std::move(logger)} {}
  void run() {
    logger_->bump();
  }
  [[nodiscard]] ILogger& logger() const {
    return *logger_;
  }

private:
  std::shared_ptr<ILogger> logger_;
};

} // namespace

template <> struct ctorwire::dependencies<App> {
  using type = ctorwire::types<std::shared_ptr<ILogger>>;
};

TEST_CASE("to_ref returns aliasing shared_ptr that does not own", "[to_ref]") {
  CountingLogger logger;
  auto injector = ctorwire::make_injector(ctorwire::bind<ILogger>().to_ref(logger));

  auto handle = injector.resolve<std::shared_ptr<ILogger>>();
  REQUIRE(handle.get() == &logger);
  REQUIRE(handle.use_count() == 0); // aliasing-only shared_ptr has zero use count
}

TEST_CASE("to_ref binding mutates the original referenced object", "[to_ref]") {
  CountingLogger logger;
  auto injector = ctorwire::make_injector(ctorwire::bind<ILogger>().to_ref(logger));

  auto app = injector.create<App>();
  app.run();
  app.run();
  app.run();

  REQUIRE(logger.n == 3);
  REQUIRE(app.logger().count() == 3);
}

TEST_CASE("to_ref returns the same underlying object for every resolve", "[to_ref]") {
  CountingLogger logger;
  auto injector = ctorwire::make_injector(ctorwire::bind<ILogger>().to_ref(logger));

  auto a = injector.resolve<std::shared_ptr<ILogger>>();
  auto b = injector.resolve<std::shared_ptr<ILogger>>();

  REQUIRE(a.get() == b.get());
  REQUIRE(a.get() == &logger);
}
