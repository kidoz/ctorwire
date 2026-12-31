// Synthetic translation unit that includes every public CtorWire header so
// scripts/run-clang-tidy.py exercises them through compile_commands.json.
// This catches header hygiene issues that would otherwise only show up in a
// downstream consumer (missing includes, stray definitions, etc).

#include <ctorwire/config.hpp>             // NOLINT(misc-include-cleaner)
#include <ctorwire/ctorwire.hpp>           // NOLINT(misc-include-cleaner)
#include <ctorwire/describe.hpp>           // NOLINT(misc-include-cleaner)
#include <ctorwire/detail/binding.hpp>     // NOLINT(misc-include-cleaner)
#include <ctorwire/detail/diagnostics.hpp> // NOLINT(misc-include-cleaner)
#include <ctorwire/detail/injector.hpp>    // NOLINT(misc-include-cleaner)
#include <ctorwire/detail/lifetime.hpp>    // NOLINT(misc-include-cleaner)
#include <ctorwire/detail/lookup.hpp>      // NOLINT(misc-include-cleaner)
#include <ctorwire/detail/type_list.hpp>   // NOLINT(misc-include-cleaner)
#include <ctorwire/error.hpp>              // NOLINT(misc-include-cleaner)
#include <ctorwire/scope.hpp>              // NOLINT(misc-include-cleaner)

#include <memory>

namespace {

// Distinct services for each binding kind so no two bindings collide on
// (service, label). The goal is to instantiate every template at least once.
struct ITo {
  ITo() = default;
  ITo(const ITo&) = default;
  ITo(ITo&&) = default;
  ITo& operator=(const ITo&) = default;
  ITo& operator=(ITo&&) = default;
  virtual ~ITo() = default;
  virtual void poke() = 0;
};
struct ToImpl final : ITo {
  void poke() override {}
};

struct IRef {
  IRef() = default;
  IRef(const IRef&) = default;
  IRef(IRef&&) = default;
  IRef& operator=(const IRef&) = default;
  IRef& operator=(IRef&&) = default;
  virtual ~IRef() = default;
  virtual void poke() = 0;
};
struct RefImpl final : IRef {
  void poke() override {}
};

struct IUnique {
  IUnique() = default;
  IUnique(const IUnique&) = default;
  IUnique(IUnique&&) = default;
  IUnique& operator=(const IUnique&) = default;
  IUnique& operator=(IUnique&&) = default;
  virtual ~IUnique() = default;
  virtual void poke() = 0;
};
struct UniqueImpl final : IUnique {
  void poke() override {}
};

struct IMulti {
  IMulti() = default;
  IMulti(const IMulti&) = default;
  IMulti(IMulti&&) = default;
  IMulti& operator=(const IMulti&) = default;
  IMulti& operator=(IMulti&&) = default;
  virtual ~IMulti() = default;
  virtual void poke() = 0;
};
struct MultiA final : IMulti {
  void poke() override {}
};

[[maybe_unused]] inline void instantiate_all() {
  RefImpl ref_target;
  auto injector = ctorwire::make_injector(
      ctorwire::bind<ITo>().to<ToImpl>().as_singleton(), ctorwire::bind<IRef>().to_ref(ref_target),
      ctorwire::bind<IUnique>().to<UniqueImpl>().as_unique(),
      ctorwire::factory<int>([] { return 0; }), ctorwire::memoized_factory<long>([] { return 0L; }),
      ctorwire::instance<unsigned>(0U), ctorwire::bind_many<IMulti>().to<MultiA>());

  using injector_t = decltype(injector);
  static_cast<void>(injector_t::describe());
  static_cast<void>(injector.resolve<std::shared_ptr<ITo>>());
  static_cast<void>(injector.resolve<std::weak_ptr<ITo>>());
  static_cast<void>(injector.resolve<std::unique_ptr<IUnique>>());
  static_cast<void>(injector.resolve<std::vector<std::shared_ptr<IMulti>>>());
  static_cast<void>(injector.resolve_all<ITo>());
  const auto result = injector.try_resolve<std::shared_ptr<ITo>>();
  static_cast<void>(result);
}

} // namespace

int main() try {
  instantiate_all();
  return 0;
} catch (...) {
  return 1;
}
