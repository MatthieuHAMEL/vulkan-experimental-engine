import ham_vk_engine;
import fmt;
import std;
using namespace std;

auto main() -> int
{
  fmt::print("RUN: {}\n", 42);
  println("Hello, world!");

  Ham::Vk::Engine engine;
  engine.init();
  engine.run();
  return 0;
}
