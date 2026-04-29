// EXPECT-ERROR: ctorwire: no binding found for requested service type
//
// Resolving an abstract interface with no binding must fail at compile time
// with the documented "no binding found" diagnostic.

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

int main() {
  auto injector = ctorwire::make_injector();
  auto svc = injector.resolve<std::shared_ptr<IService>>();
  (void)svc;
  return 0;
}
