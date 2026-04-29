#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>

namespace {

struct ISession {
  ISession() = default;
  ISession(const ISession&) = default;
  ISession(ISession&&) = default;
  ISession& operator=(const ISession&) = default;
  ISession& operator=(ISession&&) = default;
  virtual ~ISession() = default;
  [[nodiscard]] virtual int id() const = 0;
};

struct Session final : ISession {
  Session() = default;
  [[nodiscard]] int id() const override {
    return id_;
  }

  static inline int constructed = 0; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

private:
  int id_{++constructed};
};

} // namespace

TEST_CASE("scoped binding returns same instance within an active scope", "[scoped]") {
  Session::constructed = 0;
  auto injector = ctorwire::make_injector(ctorwire::bind<ISession>().to<Session>().as_scoped());

  ctorwire::scope s;
  auto guard = injector.enter_scope(s);

  auto first = injector.resolve<std::shared_ptr<ISession>>();
  auto second = injector.resolve<std::shared_ptr<ISession>>();

  REQUIRE(first.get() == second.get());
  REQUIRE(Session::constructed == 1);
}

TEST_CASE("different scopes get fresh instances", "[scoped]") {
  Session::constructed = 0;
  auto injector = ctorwire::make_injector(ctorwire::bind<ISession>().to<Session>().as_scoped());

  std::shared_ptr<ISession> first;
  std::shared_ptr<ISession> second;
  {
    ctorwire::scope a;
    auto ga = injector.enter_scope(a);
    first = injector.resolve<std::shared_ptr<ISession>>();
  }
  {
    ctorwire::scope b;
    auto gb = injector.enter_scope(b);
    second = injector.resolve<std::shared_ptr<ISession>>();
  }

  REQUIRE(first);
  REQUIRE(second);
  REQUIRE(first.get() != second.get());
  REQUIRE(Session::constructed == 2);
}

TEST_CASE("scope_guard restores previous scope on destruction", "[scoped]") {
  Session::constructed = 0;
  auto injector = ctorwire::make_injector(ctorwire::bind<ISession>().to<Session>().as_scoped());

  ctorwire::scope outer;
  ctorwire::scope inner;

  std::shared_ptr<ISession> outer_first;
  std::shared_ptr<ISession> outer_second;
  std::shared_ptr<ISession> inner_only;

  auto outer_guard = injector.enter_scope(outer);
  outer_first = injector.resolve<std::shared_ptr<ISession>>();
  {
    auto inner_guard = injector.enter_scope(inner);
    inner_only = injector.resolve<std::shared_ptr<ISession>>();
  }
  outer_second = injector.resolve<std::shared_ptr<ISession>>();

  REQUIRE(outer_first.get() == outer_second.get());
  REQUIRE(outer_first.get() != inner_only.get());
}

TEST_CASE("scoped bindings with different labels share no cache slot", "[scoped]") {
  // Regression: scope::get_or_create previously keyed on typeid(Impl) only,
  // so two scoped bindings with the same Impl but different labels collided
  // in the per-scope cache. Each binding must own a distinct slot.
  struct Primary {};
  struct Replica {};

  Session::constructed = 0;
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ISession, Primary>().to<Session>().as_scoped(),
                              ctorwire::bind<ISession, Replica>().to<Session>().as_scoped());

  ctorwire::scope s;
  auto guard = injector.enter_scope(s);

  auto primary = injector.resolve<ctorwire::named<Primary, std::shared_ptr<ISession>>>();
  auto replica = injector.resolve<ctorwire::named<Replica, std::shared_ptr<ISession>>>();

  REQUIRE(primary);
  REQUIRE(replica);
  REQUIRE(primary.get() != replica.get());
  REQUIRE(Session::constructed == 2);
}

TEST_CASE("scoped binding without active scope reports a clear error via try_resolve", "[scoped]") {
  Session::constructed = 0;
  auto injector = ctorwire::make_injector(ctorwire::bind<ISession>().to<Session>().as_scoped());

  auto result = injector.try_resolve<std::shared_ptr<ISession>>();
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().message.contains("active scope"));
}
