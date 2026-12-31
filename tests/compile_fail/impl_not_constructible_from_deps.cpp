// EXPECT-ERROR: ctorwire: implementation is not constructible from declared dependencies

#include <ctorwire/ctorwire.hpp>

#include <memory>

struct IService {
  virtual ~IService() = default;
  virtual void noop() = 0;
};

struct Impl final : IService {
  explicit Impl(int) {}
  void noop() override {}
};

template <> struct ctorwire::dependencies<Impl> {
  using type = ctorwire::types<>;
};

int main() {
  auto injector = ctorwire::make_injector(ctorwire::bind<IService>().to<Impl>().as_transient());
  auto ptr = injector.resolve<std::shared_ptr<IService>>();
  (void)ptr;
  return 0;
}
