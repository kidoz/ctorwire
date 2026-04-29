// EXPECT-ERROR: ctorwire: implementation type must derive from service type

#include <ctorwire/ctorwire.hpp>

struct IService {
  IService() = default;
  IService(const IService&) = default;
  IService(IService&&) = default;
  IService& operator=(const IService&) = default;
  IService& operator=(IService&&) = default;
  virtual ~IService() = default;
  virtual void noop() = 0;
};

struct Unrelated {
  int value = 0;
};

int main() {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<IService>().to<Unrelated>().as_singleton());
  (void)injector;
  return 0;
}
