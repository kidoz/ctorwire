// EXPECT-ERROR: ctorwire: more than one multi-binding matches requested service type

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
  auto injector = ctorwire::make_injector(ctorwire::bind_many<IService>().to<Impl1>(),
                                          ctorwire::bind_many<IService>().to<Impl1>());
  auto all = injector.resolve<std::vector<std::shared_ptr<IService>>>();
  (void)all;
  return 0;
}
