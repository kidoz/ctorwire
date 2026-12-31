// EXPECT-ERROR: ctorwire: dependency cycle detected

#include <ctorwire/ctorwire.hpp>

#include <memory>

#include <vector>

struct IService {
  IService() = default;
  IService(const IService&) = default;
  IService(IService&&) = default;
  IService& operator=(const IService&) = default;
  IService& operator=(IService&&) = default;
  virtual ~IService() = default;
  virtual void noop() = 0;
};

struct Impl1 final : IService {
  void noop() override {}
};

struct SelfAware final : IService {
  explicit SelfAware(std::vector<std::shared_ptr<IService>>) {}
  void noop() override {}
};

template <> struct ctorwire::dependencies<SelfAware> {
  using type = ctorwire::types<std::vector<std::shared_ptr<IService>>>;
};

int main() {
  auto injector = ctorwire::make_injector(ctorwire::bind_many<IService>().to<SelfAware>());
  auto all = injector.resolve<std::vector<std::shared_ptr<IService>>>();
  (void)all;
  return 0;
}
