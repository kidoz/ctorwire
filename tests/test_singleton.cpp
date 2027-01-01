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

namespace {

struct ILoop {
  ILoop() = default;
  ILoop(const ILoop&) = default;
  ILoop(ILoop&&) = default;
  ILoop& operator=(const ILoop&) = default;
  ILoop& operator=(ILoop&&) = default;
  virtual ~ILoop() = default;
};

struct LoopImpl final : ILoop {};

struct CrossValue {
  int value = 0;
};

} // namespace

TEST_CASE("resolve_all factory reentry throws immediately instead of recursing",
          "[singleton][cycle]") {
  std::function<void()> callback;
  auto injector = ctorwire::make_injector(ctorwire::factory<std::shared_ptr<ILoop>>([&callback] {
    if (callback) {
      callback();
    }
    return std::make_shared<LoopImpl>();
  }));
  callback = [&injector] { static_cast<void>(injector.resolve_all<ILoop>()); };

  try {
    static_cast<void>(injector.resolve_all<ILoop>());
    FAIL("expected dependency cycle error");
  } catch (const std::runtime_error& ex) {
    REQUIRE(std::string{ex.what()}.contains("dependency cycle"));
  }

  callback = nullptr;
  REQUIRE(injector.resolve_all<ILoop>().size() == 1);
}

TEST_CASE("nested resolve of same type on independent injectors is not a cycle",
          "[singleton][cycle]") {
  auto inj_b = ctorwire::make_injector(ctorwire::instance<CrossValue>(CrossValue{.value = 99}));
  auto inj_a = ctorwire::make_injector(ctorwire::factory<CrossValue>([&inj_b] {
    const auto from_b = inj_b.resolve<CrossValue>();
    return CrossValue{.value = from_b.value + 1};
  }));
  REQUIRE(inj_a.resolve<CrossValue>().value == 100);
}

TEST_CASE("resolve_all reentry through resolve<shared_ptr> throws immediately",
          "[singleton][cycle]") {
  std::function<void()> callback;
  int calls = 0;
  auto injector = ctorwire::make_injector(ctorwire::factory<std::shared_ptr<ILoop>>([&] {
    ++calls;
    if (callback) {
      callback();
    }
    return std::make_shared<LoopImpl>();
  }));
  callback = [&injector] { static_cast<void>(injector.resolve<std::shared_ptr<ILoop>>()); };

  REQUIRE_THROWS_AS(injector.resolve_all<ILoop>(), std::runtime_error);
  REQUIRE(calls == 1);

  callback = nullptr;
  REQUIRE(injector.resolve_all<ILoop>().size() == 1);
}

TEST_CASE("child resolve_all marks ancestor injectors busy", "[singleton][cycle]") {
  std::function<void()> callback;
  int calls = 0;
  auto parent = ctorwire::make_injector(ctorwire::factory<std::shared_ptr<ILoop>>([&] {
    ++calls;
    if (callback) {
      callback();
    }
    return std::make_shared<LoopImpl>();
  }));
  auto child = ctorwire::make_child_injector(parent);
  callback = [&parent] { static_cast<void>(parent.resolve_all<ILoop>()); };

  REQUIRE_THROWS_AS(child.resolve_all<ILoop>(), std::runtime_error);
  REQUIRE(calls == 1);

  callback = nullptr;
  REQUIRE(child.resolve_all<ILoop>().size() == 1);
}

TEST_CASE("true cross-injector cycle still throws at runtime", "[singleton][cycle]") {
  std::function<int()> to_b;
  std::function<int()> to_a;
  auto inj_a = ctorwire::make_injector(ctorwire::factory<int>([&to_b] { return to_b(); }));
  auto inj_b = ctorwire::make_injector(ctorwire::factory<int>([&to_a] { return to_a(); }));
  to_b = [&inj_b] { return inj_b.resolve<int>() + 1; };
  to_a = [&inj_a] { return inj_a.resolve<int>() + 1; };

  try {
    static_cast<void>(inj_a.resolve<int>());
    FAIL("expected cross-injector cycle error");
  } catch (const std::runtime_error& ex) {
    REQUIRE(std::string{ex.what()}.contains("dependency cycle"));
  }
}
