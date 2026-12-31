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

TEST_CASE("to_ref shares one control block and does not delete the object", "[to_ref]") {
  CountingLogger logger;
  auto injector = ctorwire::make_injector(ctorwire::bind<ILogger>().to_ref(logger));

  const auto handle = injector.resolve<std::shared_ptr<ILogger>>();
  REQUIRE(handle.get() == &logger);
  // The binding holds one owner and the handle is a second copy.
  REQUIRE(handle.use_count() == 2);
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

  const auto a = injector.resolve<std::shared_ptr<ILogger>>();
  const auto b = injector.resolve<std::shared_ptr<ILogger>>();

  REQUIRE(a.get() == b.get());
  REQUIRE(a.get() == &logger);
  // binding + a + b
  REQUIRE(a.use_count() == 3);
}

TEST_CASE("weak_ptr from to_ref stays alive while the injector holds the binding", "[to_ref]") {
  CountingLogger logger;
  std::weak_ptr<ILogger> weak;
  {
    auto injector = ctorwire::make_injector(ctorwire::bind<ILogger>().to_ref(logger));
    weak = injector.resolve<std::weak_ptr<ILogger>>();
    REQUIRE_FALSE(weak.expired());
    const auto locked = weak.lock();
    REQUIRE(locked.get() == &logger);
  }
  REQUIRE(weak.expired());
  REQUIRE(logger.count() == 0);
}

namespace {

struct LeftSide {
  int left_value = 5;
};

struct MultiBaseLogger final : LeftSide, ILogger {
  int n = 0; // NOLINT(misc-non-private-member-variables-in-classes)
  [[nodiscard]] int count() const override {
    return n;
  }
  void bump() override {
    ++n;
  }
};

struct VirtBaseLogger final : virtual ILogger {
  int n = 0; // NOLINT(misc-non-private-member-variables-in-classes)
  [[nodiscard]] int count() const override {
    return n;
  }
  void bump() override {
    ++n;
  }
};

} // namespace

TEST_CASE("to_ref adjusts base-subobject pointers for multiple and virtual bases", "[to_ref]") {
  MultiBaseLogger multi;
  VirtBaseLogger virt;
  struct VirtTag {};
  auto injector = ctorwire::make_injector(ctorwire::bind<ILogger>().to_ref(multi),
                                          ctorwire::bind<ILogger, VirtTag>().to_ref(virt));

  const auto multi_handle = injector.resolve<std::shared_ptr<ILogger>>();
  const auto virt_handle = injector.resolve<ctorwire::named<VirtTag, std::shared_ptr<ILogger>>>();
  REQUIRE(multi_handle.get() == static_cast<ILogger*>(&multi));
  REQUIRE(virt_handle.get() == static_cast<ILogger*>(&virt));
  multi_handle->bump();
  virt_handle->bump();
  REQUIRE(multi.n == 1);
  REQUIRE(virt.n == 1);
}
