#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <atomic>
#include <chrono>
#include <functional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

struct Config {
  int seed = 0;
};

} // namespace

TEST_CASE("memoized_factory invokes the callable at most once", "[memoized]") {
  std::atomic<int> calls{0};
  auto injector = ctorwire::make_injector(ctorwire::memoized_factory<Config>([&calls] {
    ++calls;
    return Config{.seed = 42};
  }));

  const auto first = injector.resolve<Config>();
  const auto second = injector.resolve<Config>();
  const auto third = injector.resolve<Config>();

  REQUIRE(calls.load() == 1);
  REQUIRE(first.seed == 42);
  REQUIRE(second.seed == 42);
  REQUIRE(third.seed == 42);
}

TEST_CASE("memoized_factory is thread-safe across concurrent resolves", "[memoized]") {
  std::atomic<int> calls{0};
  auto injector = ctorwire::make_injector(ctorwire::memoized_factory<Config>([&calls] {
    ++calls;
    std::this_thread::sleep_for(std::chrono::milliseconds{2});
    return Config{.seed = 7};
  }));

  constexpr int worker_count = 16;
  std::vector<std::thread> workers;
  workers.reserve(worker_count);
  std::vector<Config> results(worker_count);

  for (int i = 0; i < worker_count; ++i) {
    workers.emplace_back([&injector, &results, i] {
      results.at(static_cast<std::size_t>(i)) = injector.resolve<Config>();
    });
  }
  for (auto& t : workers) {
    t.join();
  }

  REQUIRE(calls.load() == 1);
  for (const auto& c : results) {
    REQUIRE(c.seed == 7);
  }
}

TEST_CASE("reentering resolve inside memoized_factory throws", "[memoized]") {
  std::function<int()> reenter;
  auto injector =
      ctorwire::make_injector(ctorwire::memoized_factory<int>([&reenter] { return reenter(); }));
  reenter = [&injector] { return injector.resolve<int>(); };

  try {
    injector.resolve<int>();
    FAIL("expected a dependency cycle");
  } catch (const std::runtime_error& ex) {
    REQUIRE(std::string{ex.what()}.contains("dependency cycle"));
  }

  reenter = [] { return 4; };
  REQUIRE(injector.resolve<int>() == 4);
}

template <> struct ctorwire::dependencies<Config> {
  using type = ctorwire::types<int>;
};

TEST_CASE("indirect reentry into memoized initialization fails and can retry", "[memoized]") {
  std::function<int()> callback;
  auto injector =
      ctorwire::make_injector(ctorwire::memoized_factory<int>([&callback] { return callback(); }));
  callback = [&injector] { return injector.resolve<int>(); };
  const auto result = injector.try_create<Config>();
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().message.contains("dependency cycle"));
  callback = [] { return 7; };
  REQUIRE(injector.create<Config>().seed == 7);
}

TEST_CASE("resolver-aware memoized_factory caches result and runs once", "[memoized]") {
  std::atomic<int> calls{0};
  auto injector = ctorwire::make_injector(
      ctorwire::instance<int>(41), ctorwire::memoized_factory<Config>([&calls](auto& resolver) {
        ++calls;
        const int base = resolver.template resolve<int>();
        return Config{.seed = base + 1};
      }));

  REQUIRE(injector.resolve<Config>().seed == 42);
  REQUIRE(injector.resolve<Config>().seed == 42);
  REQUIRE(calls.load() == 1);
}

namespace {

struct DualMemoCallable {
  int operator()() const {
    return 1;
  }
  template <typename Resolver> int operator()(Resolver& /*resolver*/) const {
    return 2;
  }
};

} // namespace

TEST_CASE("memoized_factory prefers resolver-aware overload when both forms are invocable",
          "[memoized]") {
  auto injector = ctorwire::make_injector(ctorwire::memoized_factory<int>(DualMemoCallable{}));
  REQUIRE(injector.resolve<int>() == 2);
}
