#ifndef CORE_PARSER_H_
#define CORE_PARSER_H_
#include <optional>
#include <set>
#include <vector>

#include "SyntaxData.h"
#include "Utils.h"

struct Point {
  double x;
  double y;
};

struct Parser {
  static std::optional<VariableDeclaration>
  FindVariableWithName(std::string symbol_to_find);
  static int Compile();
  static std::vector<VariableDeclaration>
      variables_; // Stores variable declarations
  static std::string program_;
  static std::vector<Point> profile_;
  static std::set<std::string> find_custom_groups();

private:
  static int Tokenize();
  static int Parse();
  static bool check_shape_fields(
      const std::string &base_path,
      const std::vector<std::pair<std::string, TypeName>> &fields);
  static int transpiler();
  static bool check_3d_shape(const std::string &shape_path);
  static bool check_custom_group(const std::string &group_name);
  static int semantic_analysis();
  static bool check_optional_group(
      const std::string &base_path,
      const std::vector<std::pair<std::string, TypeName>> &fields);
};
#endif // CORE_PARSER_H_
