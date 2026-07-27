#ifndef UTILS_H_
#define UTILS_H_
#include <string>
struct Utils {
  static std::string ReadFileToString(const std::string &filePath);
};
#endif // UTILS_H_