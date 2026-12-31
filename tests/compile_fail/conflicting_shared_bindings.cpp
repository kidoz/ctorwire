// EXPECT-ERROR: ctorwire: conflicting bindings for the same service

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
  Impl1 existing;
  auto injector = ctorwire::make_injector(ctorwire::bind<IService>().to<Impl1>().as_transient(),
                                          ctorwire::bind<IService>().to_ref(existing));
  auto ptr = injector.resolve<std::shared_ptr<IService>>();
  (void)ptr;
  return 0;
}
