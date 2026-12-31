// EXPECT-ERROR: ctorwire: no unique binding found for requested service type

#include <ctorwire/ctorwire.hpp>

#include <memory>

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

int main() {
  auto injector = ctorwire::make_injector();
  auto ptr = injector.resolve<std::unique_ptr<IService>>();
  (void)ptr;
  return 0;
}
