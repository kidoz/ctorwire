#include <ctorwire/ctorwire.hpp>

#include <print>
#include <string>
#include <utility>

namespace {

struct Config {
  std::string url;
  int retries = 0;
};

struct Client {
  explicit Client(Config config) : config_{std::move(config)} {}
  void call() const {
    std::println("calling {} with {} retries", config_.url, config_.retries);
  }

private:
  Config config_;
};

} // namespace

template <> struct ctorwire::dependencies<Client> {
  using type = ctorwire::types<Config>;
};

int main() try {
  auto injector = ctorwire::make_injector(
      ctorwire::factory<Config>([] { return Config{.url = "https://example", .retries = 2}; }));
  const auto client = injector.create<Client>();
  client.call();
  return 0;
} catch (...) {
  return 1;
}
