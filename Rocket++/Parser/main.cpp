#include "core_parser.h"
#include "../Physics/flight_analysis.h"
#include <iostream>

int main() {
  // main just compiles for now sooo welp
  Parser::Compile();
  auto stats = GetRocketStatistics();
  std::cout << "Total mass: " << stats.mass << std::endl;
  std::cout << "Center of gravity: " << stats.cg << std::endl;
  std::cout << "Center of pressure: " << stats.cp << std::endl;
  std::cout << "Stability: " << stats.stability << std::endl;
  return 0; 
}
