#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <cstddef>
#include <memory>
#include <memory_resource>

namespace {

class CountingResource final : public std::pmr::memory_resource {
public:
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
  std::size_t allocations = 0;
  std::size_t deallocations = 0;
  std::size_t bytes = 0;
  // NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

private:
  std::pmr::memory_resource* upstream_ = std::pmr::get_default_resource();

  void* do_allocate(std::size_t size, std::size_t alignment) override {
    ++allocations;
    bytes += size;
    return upstream_->allocate(size, alignment);
  }
  void do_deallocate(void* ptr, std::size_t size, std::size_t alignment) override {
    ++deallocations;
    upstream_->deallocate(ptr, size, alignment);
  }
  [[nodiscard]] bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
};

struct Service {
  int value = 0;
};

} // namespace

TEST_CASE("set_memory_resource routes shared_ptr allocations through PMR", "[allocator]") {
  CountingResource resource;
  auto injector = ctorwire::make_injector(ctorwire::bind<Service>().to<Service>().as_singleton());
  injector.set_memory_resource(&resource);

  auto first = injector.resolve<std::shared_ptr<Service>>();
  REQUIRE(first != nullptr);
  REQUIRE(resource.allocations >= 1);

  // Singleton: subsequent resolves should not allocate again.
  const auto allocs_after_first = resource.allocations;
  const auto second = injector.resolve<std::shared_ptr<Service>>();
  REQUIRE(first.get() == second.get());
  REQUIRE(resource.allocations == allocs_after_first);
}

TEST_CASE("clear_memory_resource reverts to default allocator", "[allocator]") {
  CountingResource resource;
  auto injector = ctorwire::make_injector(ctorwire::bind<Service>().to<Service>().as_transient());
  injector.set_memory_resource(&resource);
  injector.resolve<std::shared_ptr<Service>>();
  REQUIRE(resource.allocations >= 1);

  injector.clear_memory_resource();
  const auto before = resource.allocations;
  injector.resolve<std::shared_ptr<Service>>();
  REQUIRE(resource.allocations == before); // no further PMR traffic
}

TEST_CASE("child injector inherits parent memory resource when its own is unset", "[allocator]") {
  CountingResource resource;
  auto parent = ctorwire::make_injector(ctorwire::bind<Service>().to<Service>().as_singleton());
  parent.set_memory_resource(&resource);

  auto child = ctorwire::make_child_injector(parent);
  child.resolve<std::shared_ptr<Service>>();
  REQUIRE(resource.allocations >= 1);
}

TEST_CASE("PMR control block survives until the final weak reference is released", "[allocator]") {
  CountingResource resource;
  std::weak_ptr<Service> weak;
  {
    auto injector = ctorwire::make_injector(ctorwire::bind<Service>().to<Service>().as_singleton());
    injector.set_memory_resource(&resource);
    weak = injector.resolve<std::weak_ptr<Service>>();
  }
  REQUIRE(weak.expired());
  REQUIRE(resource.deallocations < resource.allocations);
  weak.reset();
  REQUIRE(resource.deallocations == resource.allocations);
}

TEST_CASE("try_resolve reports allocation failure and singleton initialization retries",
          "[allocator]") {
  auto injector = ctorwire::make_injector(ctorwire::bind<Service>().to<Service>().as_singleton());
  injector.set_memory_resource(std::pmr::null_memory_resource());
  REQUIRE_FALSE(injector.try_resolve<std::shared_ptr<Service>>().has_value());
  injector.clear_memory_resource();
  REQUIRE(injector.resolve<std::shared_ptr<Service>>() != nullptr);
}

TEST_CASE("child-owned binding inherits parent PMR and can override or clear it", "[allocator]") {
  struct ChildOwned {
    int value = 7;
  };
  CountingResource parent_resource;
  CountingResource child_resource;
  auto parent = ctorwire::make_injector();
  parent.set_memory_resource(&parent_resource);
  auto child = ctorwire::make_child_injector(
      parent, ctorwire::bind<ChildOwned>().to<ChildOwned>().as_transient());

  REQUIRE(child.memory_resource() == &parent_resource);
  auto via_inherited = child.resolve<std::shared_ptr<ChildOwned>>();
  REQUIRE(via_inherited != nullptr);
  REQUIRE(parent_resource.allocations >= 1);

  child.set_memory_resource(&child_resource);
  REQUIRE(child.memory_resource() == &child_resource);
  const auto parent_allocs = parent_resource.allocations;
  const auto child_allocs = child_resource.allocations;
  auto via_own = child.resolve<std::shared_ptr<ChildOwned>>();
  REQUIRE(via_own != nullptr);
  REQUIRE(child_resource.allocations > child_allocs);
  REQUIRE(parent_resource.allocations == parent_allocs);

  child.clear_memory_resource();
  REQUIRE(child.memory_resource() == &parent_resource);
}
