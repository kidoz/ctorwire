// EXPECT-ERROR: ctorwire: to_ref implementation type must derive from service type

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

struct Other {};

int main() {
  Other other;
  auto injector = ctorwire::make_injector(ctorwire::bind<IService>().to_ref(other));
  (void)injector;
  return 0;
}
