#include "Utils.h"
#include <fstream>
#include <sstream>
#include <string>

std::string Utils::ReadFileToString(const std::string &filePath) {
  std::ifstream fileStream(filePath);
  if (!fileStream.is_open()) {
    throw std::runtime_error("Could not open file: " + filePath);
  }

  std::stringstream stringBuffer;
  stringBuffer << fileStream.rdbuf();
  return stringBuffer.str();
}
