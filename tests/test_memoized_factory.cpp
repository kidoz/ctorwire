#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <atomic>
#include <chrono>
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

  auto first = injector.resolve<Config>();
  auto second = injector.resolve<Config>();
  auto third = injector.resolve<Config>();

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
