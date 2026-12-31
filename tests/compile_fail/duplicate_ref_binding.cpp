// EXPECT-ERROR: ctorwire: more than one reference binding matches requested service type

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
  Impl1 a;
  Impl1 b;
  auto injector = ctorwire::make_injector(ctorwire::bind<IService>().to_ref(a),
                                          ctorwire::bind<IService>().to_ref(b));
  auto ptr = injector.resolve<std::shared_ptr<IService>>();
  (void)ptr;
  return 0;
}
