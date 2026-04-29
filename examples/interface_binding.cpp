#include <ctorwire/ctorwire.hpp>

#include <memory>
#include <print>
#include <string_view>
#include <utility>

namespace {

struct ILogger {
  ILogger() = default;
  ILogger(const ILogger&) = default;
  ILogger(ILogger&&) = default;
  ILogger& operator=(const ILogger&) = default;
  ILogger& operator=(ILogger&&) = default;
  virtual ~ILogger() = default;
  virtual void log(std::string_view message) = 0;
};

struct ConsoleLogger final : ILogger {
  void log(std::string_view message) override {
    std::println("[log] {}", message);
  }
};

struct App {
  explicit App(std::shared_ptr<ILogger> logger) : logger_{std::move(logger)} {}
  void run() {
    logger_->log("CtorWire example: app running");
  }

private:
  std::shared_ptr<ILogger> logger_;
};

} // namespace

template <> struct ctorwire::dependencies<App> {
  using type = ctorwire::types<std::shared_ptr<ILogger>>;
};

int main() try {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<ConsoleLogger>().as_singleton());
  auto app = injector.create<App>();
  app.run();
  return 0;
} catch (...) {
  return 1;
}
