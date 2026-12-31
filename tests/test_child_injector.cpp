#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>
#include <string>
#include <type_traits>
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

struct Config {
  std::string path = "default"; // NOLINT(misc-non-private-member-variables-in-classes)
};

struct UsesConfig {
  Config config;                   // NOLINT(misc-non-private-member-variables-in-classes)
  std::shared_ptr<ILogger> logger; // NOLINT(misc-non-private-member-variables-in-classes)

  UsesConfig(Config config_arg, std::shared_ptr<ILogger> logger_arg)
      : config{std::move(config_arg)}, logger{std::move(logger_arg)} {}
};

struct Primary {};

} // namespace

template <> struct ctorwire::dependencies<App> {
  using type = ctorwire::types<std::shared_ptr<ILogger>, std::shared_ptr<IClock>>;
};

template <> struct ctorwire::dependencies<UsesConfig> {
  using type = ctorwire::types<Config, std::shared_ptr<ILogger>>;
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
  const auto logger = child.resolve<std::shared_ptr<ILogger>>();
  const auto clock = child.resolve<std::shared_ptr<IClock>>();

  REQUIRE(logger->kind() == 2);
  REQUIRE(clock->now() == 42);
}

TEST_CASE("create on a child resolves dependencies across both injectors", "[child]") {
  auto parent =
      ctorwire::make_injector(ctorwire::bind<IClock>().to<FixedClock>().as_singleton(),
                              ctorwire::bind<ILogger>().to<ParentLogger>().as_singleton());

  auto child = ctorwire::make_child_injector(
      parent, ctorwire::bind<ILogger>().to<ChildLogger>().as_singleton());

  const auto app = child.create<App>();
  REQUIRE(app.logger().kind() == 2);
  REQUIRE(app.clock().now() == 42);
}

TEST_CASE("child injector preserves parent singleton identity", "[child]") {
  auto parent = ctorwire::make_injector(ctorwire::bind<IClock>().to<FixedClock>().as_singleton());

  const auto direct = parent.resolve<std::shared_ptr<IClock>>();

  auto child = ctorwire::make_child_injector(parent);
  const auto via_child = child.resolve<std::shared_ptr<IClock>>();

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

  const auto app = child.resolve<App>();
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

TEST_CASE("child resolve uses a parent factory for value types", "[child]") {
  auto parent = ctorwire::make_injector(
      ctorwire::factory<Config>([] { return Config{.path = "from-factory"}; }));
  auto child = ctorwire::make_child_injector(parent);

  REQUIRE(child.resolve<Config>().path == "from-factory");
}

TEST_CASE("child resolve uses a parent instance for value types", "[child]") {
  auto parent = ctorwire::make_injector(ctorwire::instance<int>(7));
  auto child = ctorwire::make_child_injector(parent);

  REQUIRE(child.resolve<int>() == 7);
}

TEST_CASE("child factory shadows a parent factory", "[child]") {
  auto parent =
      ctorwire::make_injector(ctorwire::factory<Config>([] { return Config{.path = "parent"}; }));
  auto child = ctorwire::make_child_injector(
      parent, ctorwire::factory<Config>([] { return Config{.path = "child"}; }));

  REQUIRE(child.resolve<Config>().path == "child");
}

TEST_CASE("nested child resolve finds an ancestor value factory", "[child]") {
  auto root =
      ctorwire::make_injector(ctorwire::factory<Config>([] { return Config{.path = "root"}; }));
  auto mid = ctorwire::make_child_injector(root);
  auto leaf = ctorwire::make_child_injector(mid);

  REQUIRE(leaf.resolve<Config>().path == "root");
}

TEST_CASE("child resolve keeps a named parent instance", "[child]") {
  auto parent = ctorwire::make_injector(ctorwire::instance<int, Primary>(42));
  auto child = ctorwire::make_child_injector(parent);

  REQUIRE(child.resolve<ctorwire::named<Primary, int>>() == 42);
  REQUIRE(child.resolve<int>() == 0);
}

TEST_CASE("child constructs an unbound value so dependency overrides still apply", "[child]") {
  auto parent = ctorwire::make_injector(
      ctorwire::factory<Config>([] { return Config{.path = "from-factory"}; }),
      ctorwire::bind<ILogger>().to<ParentLogger>().as_singleton());
  auto child = ctorwire::make_child_injector(
      parent, ctorwire::bind<ILogger>().to<ChildLogger>().as_singleton());

  const auto uses = child.resolve<UsesConfig>();
  REQUIRE(uses.config.path == "from-factory");
  REQUIRE(uses.logger->kind() == 2);
}

TEST_CASE("child create constructs locally when the parent has a factory", "[child]") {
  auto parent = ctorwire::make_injector(
      ctorwire::factory<Config>([] { return Config{.path = "from-factory"}; }));
  auto child = ctorwire::make_child_injector(parent);

  REQUIRE(child.create<Config>().path == "default");
  REQUIRE(child.resolve<Config>().path == "from-factory");
}

TEST_CASE("injectors are immovable", "[child]") {
  auto parent = ctorwire::make_injector();
  const auto child = ctorwire::make_child_injector(parent);

  static_assert(!std::is_copy_constructible_v<decltype(parent)>);
  static_assert(!std::is_copy_assignable_v<decltype(parent)>);
  static_assert(!std::is_move_constructible_v<decltype(parent)>);
  static_assert(!std::is_move_assignable_v<decltype(parent)>);
  static_assert(!std::is_copy_constructible_v<decltype(child)>);
  static_assert(!std::is_copy_assignable_v<decltype(child)>);
  static_assert(!std::is_move_constructible_v<decltype(child)>);
  static_assert(!std::is_move_assignable_v<decltype(child)>);
}

TEST_CASE("unbound concrete pointers use the nearest overrides", "[child]") {
  auto root = ctorwire::make_injector(ctorwire::instance<Config>(Config{"root"}),
                                      ctorwire::bind<ILogger>().to<ParentLogger>().as_singleton());
  auto mid = ctorwire::make_child_injector(root);
  auto leaf = ctorwire::make_child_injector(mid, ctorwire::instance<Config>(Config{"leaf"}));
  REQUIRE(leaf.resolve<std::shared_ptr<UsesConfig>>()->config.path == "leaf");
  REQUIRE(leaf.resolve<std::unique_ptr<UsesConfig>>()->config.path == "leaf");
  REQUIRE(leaf.resolve<std::shared_ptr<ILogger>>() == root.resolve<std::shared_ptr<ILogger>>());
}

TEST_CASE("scoped overrides own distinct slots even with identical binding types", "[child]") {
  auto root = ctorwire::make_injector(ctorwire::instance<Config>(Config{"root"}),
                                      ctorwire::bind<ILogger>().to<ParentLogger>().as_singleton(),
                                      ctorwire::bind<UsesConfig>().to<UsesConfig>().as_scoped());
  auto child =
      ctorwire::make_child_injector(root, ctorwire::instance<Config>(Config{"child"}),
                                    ctorwire::bind<UsesConfig>().to<UsesConfig>().as_scoped());
  ctorwire::scope request;
  const auto guard = root.enter_scope(request);
  using Handle = std::shared_ptr<UsesConfig>;
  const auto parent_instance = root.resolve<Handle>();
  const auto local = child.resolve<Handle>();
  REQUIRE(local != parent_instance);
  REQUIRE(parent_instance->config.path == "root");
  REQUIRE(local->config.path == "child");
  REQUIRE(child.resolve<Handle>() == local);
}

TEST_CASE("automatic pointer construction respects explicit ancestor bindings", "[child]") {
  auto root = ctorwire::make_injector(ctorwire::instance<Config>(Config{"root"}),
                                      ctorwire::bind<ILogger>().to<ParentLogger>().as_singleton(),
                                      ctorwire::bind<UsesConfig>().to<UsesConfig>().as_unique(),
                                      ctorwire::bind<UsesConfig>().to<UsesConfig>().as_singleton());
  auto mid = ctorwire::make_child_injector(root);
  auto leaf = ctorwire::make_child_injector(mid, ctorwire::instance<Config>(Config{"leaf"}));
  REQUIRE(leaf.resolve<std::unique_ptr<UsesConfig>>()->config.path == "root");
  REQUIRE(leaf.resolve<std::shared_ptr<UsesConfig>>() ==
          root.resolve<std::shared_ptr<UsesConfig>>());
}

TEST_CASE("an ancestor factory resolves its own binding even inside a child override", "[child]") {
  auto root = ctorwire::make_injector(ctorwire::instance<int>(41),
                                      ctorwire::factory<long>([](auto& resolver) {
                                        return static_cast<long>(resolver.template resolve<int>());
                                      }));
  auto child = ctorwire::make_child_injector(
      root, ctorwire::factory<int>([](auto& resolver) {
        return static_cast<int>(resolver.template resolve<long>()) + 1;
      }));
  REQUIRE(child.resolve<int>() == 42);
}

TEST_CASE("child scope applies to parent-owned scoped bindings resolved via child",
          "[child][scoped]") {
  auto parent = ctorwire::make_injector(ctorwire::bind<ILogger>().to<ParentLogger>().as_scoped());
  auto child = ctorwire::make_child_injector(parent);
  ctorwire::scope parent_scope;
  ctorwire::scope child_scope;
  const auto pg = parent.enter_scope(parent_scope);
  const auto cg = child.enter_scope(child_scope);

  const auto from_child = child.resolve<std::shared_ptr<ILogger>>();
  const auto from_parent = parent.resolve<std::shared_ptr<ILogger>>();
  REQUIRE(from_child != nullptr);
  REQUIRE(from_parent != nullptr);
  // Nearest active scope is child_scope, so both share one instance even when the
  // binding belongs to parent; parent_scope separately holds its own instance.
  REQUIRE(from_child.get() == child.resolve<std::shared_ptr<ILogger>>().get());
  REQUIRE(from_child.get() != from_parent.get());
}

TEST_CASE("child-owned scoped binding uses nearest active ancestor scope when none on child",
          "[child][scoped]") {
  auto parent = ctorwire::make_injector();
  auto child = ctorwire::make_child_injector(
      parent, ctorwire::bind<ILogger>().to<ChildLogger>().as_scoped());
  ctorwire::scope parent_scope;
  const auto pg = parent.enter_scope(parent_scope);

  const auto first = child.resolve<std::shared_ptr<ILogger>>();
  REQUIRE(first != nullptr);
  REQUIRE(child.resolve<std::shared_ptr<ILogger>>() == first);
  REQUIRE(child.current_scope() == nullptr);
}

TEST_CASE("nearest active scope in a multi-level hierarchy wins", "[child][scoped]") {
  auto root = ctorwire::make_injector(ctorwire::bind<ILogger>().to<ParentLogger>().as_scoped());
  auto mid = ctorwire::make_child_injector(root);
  auto leaf = ctorwire::make_child_injector(mid);
  ctorwire::scope root_scope;
  ctorwire::scope mid_scope;
  const auto rg = root.enter_scope(root_scope);
  const auto mg = mid.enter_scope(mid_scope);

  REQUIRE(leaf.resolve<std::shared_ptr<ILogger>>() == mid.resolve<std::shared_ptr<ILogger>>());
  REQUIRE(leaf.resolve<std::shared_ptr<ILogger>>() != root.resolve<std::shared_ptr<ILogger>>());
}
