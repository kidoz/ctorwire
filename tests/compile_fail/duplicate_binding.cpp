// EXPECT-ERROR: ctorwire: more than one binding matches requested service type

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

struct Impl2 final : IService {
  void noop() override {}
};

int main() {
  auto injector = ctorwire::make_injector(ctorwire::bind<IService>().to<Impl1>().as_singleton(),
                                          ctorwire::bind<IService>().to<Impl2>().as_singleton());
  auto svc = injector.resolve<std::shared_ptr<IService>>();
  (void)svc;
  return 0;
}
