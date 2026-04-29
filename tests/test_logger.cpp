#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>
#include <string>
#include <vector>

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

struct StubLogger final : ILogger {
  [[nodiscard]] int kind() const override {
    return 1;
  }
};

struct App {
  std::shared_ptr<ILogger> logger;
};

} // namespace

template <> struct ctorwire::dependencies<App> {
  using type = ctorwire::types<std::shared_ptr<ILogger>>;
};

TEST_CASE("resolution logger fires on resolve and create", "[logger]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<StubLogger>().as_singleton());

  std::vector<std::string> events;
  injector.set_resolution_logger([&events](std::string_view type_name, std::string_view op) {
    events.emplace_back(std::string{op} + ":" + std::string{type_name});
  });

  injector.resolve<std::shared_ptr<ILogger>>();
  injector.create<App>();

  REQUIRE(events.size() == 2);
  REQUIRE(events.at(0).starts_with("resolve:"));
  REQUIRE(events.at(1).starts_with("create:"));
}

TEST_CASE("resolution logger reports demangled type names", "[logger]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<StubLogger>().as_singleton());

  std::vector<std::string> events;
  injector.set_resolution_logger([&events](std::string_view type_name, std::string_view op) {
    events.emplace_back(std::string{op} + ":" + std::string{type_name});
  });

  injector.resolve<std::shared_ptr<ILogger>>();
  injector.create<App>();

  REQUIRE(events.at(0).contains("ILogger"));
  REQUIRE(events.at(1).contains("App"));
}

TEST_CASE("clearing the logger silences future events", "[logger]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<StubLogger>().as_singleton());

  int hit = 0;
  injector.set_resolution_logger([&hit](std::string_view, std::string_view) { ++hit; });

  injector.resolve<std::shared_ptr<ILogger>>();
  injector.clear_resolution_logger();
  injector.resolve<std::shared_ptr<ILogger>>();
  injector.resolve<std::shared_ptr<ILogger>>();

  REQUIRE(hit == 1);
}

TEST_CASE("child injector has an independent logger from its parent", "[logger]") {
  auto parent = ctorwire::make_injector(ctorwire::bind<ILogger>().to<StubLogger>().as_singleton());
  auto child = ctorwire::make_child_injector(parent);

  int parent_hits = 0;
  int child_hits = 0;
  parent.set_resolution_logger(
      [&parent_hits](std::string_view, std::string_view) { ++parent_hits; });
  child.set_resolution_logger([&child_hits](std::string_view, std::string_view) { ++child_hits; });

  child.resolve<std::shared_ptr<ILogger>>(); // child fires; parent fall-through bypasses public API
  parent.resolve<std::shared_ptr<ILogger>>();

  REQUIRE(child_hits == 1);
  REQUIRE(parent_hits == 1);
}
