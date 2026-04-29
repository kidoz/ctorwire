#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>
#include <string>
#include <string_view>

namespace {

struct ILogger {
  ILogger() = default;
  ILogger(const ILogger&) = default;
  ILogger(ILogger&&) = default;
  ILogger& operator=(const ILogger&) = default;
  ILogger& operator=(ILogger&&) = default;
  virtual ~ILogger() = default;

  virtual void log(std::string_view message) = 0;
  [[nodiscard]] virtual const std::string& last() const = 0;
};

struct MemoryLogger final : ILogger {
  void log(std::string_view message) override {
    messages_.assign(message);
  }
  [[nodiscard]] const std::string& last() const override {
    return messages_;
  }

private:
  std::string messages_;
};

struct App {
  explicit App(std::shared_ptr<ILogger> logger) : logger_{std::move(logger)} {}
  void announce() {
    logger_->log("ready");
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

TEST_CASE("interface binding resolves shared_ptr<Interface>", "[interface]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<MemoryLogger>().as_singleton());
  auto logger = injector.resolve<std::shared_ptr<ILogger>>();
  REQUIRE(logger != nullptr);
  logger->log("hello");
  REQUIRE(logger->last() == "hello");
}

TEST_CASE("root object receives interface dependency through constructor injection",
          "[interface]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<MemoryLogger>().as_singleton());
  auto app = injector.create<App>();
  app.announce();
  REQUIRE(app.logger().last() == "ready");
}
