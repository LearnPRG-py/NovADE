#include "core_parser.h"
#include "../Physics/flight_analysis.h"
#include <iostream>

int main() {
  // main just compiles for now sooo welp
  Parser::Compile();
  auto properties = FindMassProperties();
  std::cout << "Flight analysis completed successfully!" << std::endl;
  std::cout << "Total mass: " << properties.mass << std::endl;
  std::cout << "Center of gravity: " << properties.cg << std::endl;
  return 0; 
}