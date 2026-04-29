#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <vector>

namespace {

struct IService {
  IService() = default;
  IService(const IService&) = default;
  IService(IService&&) = default;
  IService& operator=(const IService&) = default;
  IService& operator=(IService&&) = default;
  virtual ~IService() = default;
  [[nodiscard]] virtual int marker() const = 0;
};

struct SlowSingletonImpl final : IService {
  SlowSingletonImpl() {
    ++constructed;
    // Force concurrent threads to overlap inside the singleton's first construction.
    std::this_thread::sleep_for(std::chrono::milliseconds{5});
  }
  [[nodiscard]] int marker() const override {
    return 42;
  }
  static inline std::atomic<int> constructed{
      0}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
};

} // namespace

TEST_CASE("singleton is constructed exactly once across concurrent resolves", "[thread_safety]") {
  SlowSingletonImpl::constructed = 0;
  auto injector =
      ctorwire::make_injector(ctorwire::bind<IService>().to<SlowSingletonImpl>().as_singleton());

  constexpr int worker_count = 16;
  std::vector<std::thread> workers;
  workers.reserve(worker_count);
  std::vector<std::shared_ptr<IService>> handles(worker_count);

  for (int i = 0; i < worker_count; ++i) {
    workers.emplace_back([&injector, &handles, i] {
      handles.at(static_cast<std::size_t>(i)) = injector.resolve<std::shared_ptr<IService>>();
    });
  }
  for (auto& t : workers) {
    t.join();
  }

  REQUIRE(SlowSingletonImpl::constructed.load() == 1);
  for (const auto& h : handles) {
    REQUIRE(h);
    REQUIRE(h.get() == handles.front().get());
    REQUIRE(h->marker() == 42);
  }
}
