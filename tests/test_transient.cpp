#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>

namespace {

struct IWidget {
  IWidget() = default;
  IWidget(const IWidget&) = default;
  IWidget(IWidget&&) = default;
  IWidget& operator=(const IWidget&) = default;
  IWidget& operator=(IWidget&&) = default;
  virtual ~IWidget() = default;
  [[nodiscard]] virtual int instance_id() const = 0;
};

struct Widget final : IWidget {
  Widget() = default;
  [[nodiscard]] int instance_id() const override {
    return id_;
  }

  static inline int constructed = 0; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

private:
  int id_{++constructed};
};

} // namespace

TEST_CASE("transient binding returns a new instance each resolve", "[transient]") {
  Widget::constructed = 0;
  auto injector = ctorwire::make_injector(ctorwire::bind<IWidget>().to<Widget>().as_transient());

  const auto first = injector.resolve<std::shared_ptr<IWidget>>();
  const auto second = injector.resolve<std::shared_ptr<IWidget>>();
  const auto third = injector.resolve<std::shared_ptr<IWidget>>();

  REQUIRE(first.get() != second.get());
  REQUIRE(second.get() != third.get());
  REQUIRE(Widget::constructed == 3);
  REQUIRE(first->instance_id() == 1);
  REQUIRE(second->instance_id() == 2);
  REQUIRE(third->instance_id() == 3);
}
