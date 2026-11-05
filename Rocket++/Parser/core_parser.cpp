#include "core_parser.h"

#include <chrono>
#include <cstddef>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <string>

std::string Parser::program_ =
    Utils::ReadFileToString("/Users/aryankrishnan/NovADE/Rocket++/test.rpp");
std::vector<VariableDeclaration> Parser::variables_ = {};
std::vector<Point> Parser::profile_;

namespace {
std::vector<Token> tokens;

std::string CommasToNewlines(const std::string &source) {
  std::string result = source;
  bool in_string = false;
  for (char &c : result) {
    if (c == '"') {
      in_string = !in_string;
    } else if (c == ',' && !in_string) {
      c = '\n';
    }
  }
  return result;
}

void FlushBuffer(std::string &buf, std::vector<Token> &tokens, int line) {
  if (buf.empty())
    return;

  // Trim whitespace at the edges (spaces you didn't skip get caught here)
  size_t start = buf.find_first_not_of(" \t");
  size_t end = buf.find_last_not_of(" \t");
  if (start == std::string::npos) {
    buf.clear();
    return;
  }
  std::string trimmed = buf.substr(start, end - start + 1);

  if (isdigit(trimmed[0]) || trimmed[0] == 'c') {
    // split into number + optional unit
    size_t i = 0;
    while (i < trimmed.size() &&
           (isdigit(trimmed[i]) || trimmed[i] == '.' || trimmed[i] == '-'))
      i++;
    std::string number = trimmed.substr(0, i);
    std::string unit = trimmed.substr(i);
    tokens.push_back({TokenKind::kNumber, number, line});
    if (!unit.empty()) {
      tokens.push_back(ClassifyUnit(unit, line));
    }
  } else {
    tokens.push_back({TokenKind::kIdentifier, trimmed, line});
  }
  buf.clear();
}
} // namespace

int Parser::Tokenize() {
  program_ = CommasToNewlines(program_);
  bool in_string = false;
  bool in_comment = false;
  std::string last_string;
  std::string chars_since_last_newline;
  int line = 1;

  for (char c : program_) {
    if (in_string) {
      last_string += c;
      if (c == '"') {
        in_string = false;
        tokens.push_back({TokenKind::kString, last_string, line});
        last_string.clear();
      }
      continue;
    }
    if ((c == '\t' || c == ' ') && !in_comment) {
      continue;
    } else if (c == '#') {
      in_comment = true;
    } else if (c == '\n') {
      FlushBuffer(chars_since_last_newline, tokens, line);
      if (tokens.size() > 1 &&
          tokens[tokens.size() - 1].kind == TokenKind::kNewline) {
        continue; // prevent duplicate newlines
      }
      tokens.push_back({TokenKind::kNewline, "\\n", line});
      line++;
      in_comment = false;
      continue;
    } else if (c == '{') {
      FlushBuffer(chars_since_last_newline, tokens, line);
      tokens.push_back({TokenKind::kLBrace, "{", line});
      continue;
    } else if (c == '}') {
      FlushBuffer(chars_since_last_newline, tokens, line);
      tokens.push_back({TokenKind::kRBrace, "}", line});
      continue;
    } else if (c == '[') {
      FlushBuffer(chars_since_last_newline, tokens, line);
      tokens.push_back({TokenKind::kLBracket, "[", line});
      continue;
    } else if (c == ']') {
      FlushBuffer(chars_since_last_newline, tokens, line);
      tokens.push_back({TokenKind::kRBracket, "]", line});
      continue;
    } else if (c == '"') {
      in_string = true;
      last_string = "\"";
      continue;
    } else if (c == ':') {
      FlushBuffer(chars_since_last_newline, tokens, line);
      tokens.push_back({TokenKind::kColon, ":", line});
      continue;
    }
    chars_since_last_newline += c;
  }
  FlushBuffer(chars_since_last_newline, tokens, line);
  return 0;
}

int Parser::Parse() {
  // We have the buffer of tokens, now we can parse them into a structured
  // representation.
  tokens.push_back({TokenKind::kEof, "EOF", 4096});
  // Syntax tree:
  for (const auto &t : tokens) {
    if (t.kind == TokenKind::kInvalid) {
      std::cerr << "Error: Invalid token '" << t.value << "' at line " << t.line
                << "\n";
      return 1;
    }
  }
  std::vector<std::string> class_depth;
  TokenKind prev_token_kind = TokenKind::kNewline;
  std::string last_symbol;
  int brace_depth = 0;
  int list_init_brace_depth = 0;
  bool in_list = false;
  int list_idx = -1;
  std::string list_root;
  for (const auto &t : tokens) {
    if (t.kind == TokenKind::kNewline) {
      if (in_list && brace_depth - list_init_brace_depth == 0) {
        // if i get a newline here i need to incriment by 1.
        list_idx++;
        last_symbol = list_root + "/" + std::to_string(list_idx);
      }
      if (prev_token_kind == TokenKind::kNumber) {
        // Also go back in path
        size_t pos = last_symbol.find_last_of('/');
        if (pos != std::string::npos) {
          last_symbol = last_symbol.substr(0, pos);
        } else {
          last_symbol.clear();
        }
      }
    }
    if (t.kind == TokenKind::kIdentifier) {
      if (t.value[0] == '#')
        continue;

      if (t.value.find('/') != std::string::npos) {
        std::cerr << "Error: Invalid identifier '" << t.value << "' at line "
                  << t.line << " Identifier contains invalid character '/'"
                  << "\n";
        return 1;
      }

      if (prev_token_kind == TokenKind::kColon) {
        bool found = false;

        for (const auto &macro : variables_) {
          if (macro.name == t.value) {
            for (auto &var : variables_) {
              if (var.name == last_symbol) {
                var.value = macro.value;
                var.type = macro.type;
                found = true;
                break;
              }
            }
            break;
          }
        }
        if (!found && std::find(kBuiltinStructs.begin(), kBuiltinStructs.end(),
                                t.value) != kBuiltinStructs.end()) {
          if (!last_symbol.empty())
            last_symbol += "/" + t.value;
          else
            last_symbol = t.value;
          found = true;
        }

        if (!found) {
          std::cerr << "Error: Undefined variable '" << t.value << "' at line "
                    << t.line << "\n";
          return 1;
        }
        // Finished assigning this field, pop back to the parent.
        size_t pos = last_symbol.find_last_of('/');
        if (pos != std::string::npos)
          last_symbol = last_symbol.substr(0, pos);
        else
          last_symbol.clear();
      } else {
        // Identifier is a field/class name.

        if (!last_symbol.empty())
          last_symbol += "/" + t.value;
        else
          last_symbol = t.value;
      }
    }
    if (t.kind == TokenKind::kColon) {
      if (prev_token_kind != TokenKind::kIdentifier) {
        std::cerr << "Error: Colon ':' must follow an identifier at line "
                  << t.line << "\n";
        return 1;
      }
      variables_.push_back(
          {last_symbol, "", TypeName::kUnknown}); // Add variable declaration
    }
    if (t.kind == TokenKind::kNumber) {
      if (prev_token_kind != TokenKind::kColon) {
        std::cerr << "Error: Number must follow a colon ':' at line " << t.line
                  << "\n";
        return 1;
      }
      // Parse over variables_ list and assign the value to the variable with
      // the last_symbol name
      for (auto &var : variables_) {
        if (var.name == last_symbol) {
          var.value = t.value;
          var.type = TypeName::kNumber; // Will change later if a unit follows.
          break;
        }
      }
    }
    if (t.kind == TokenKind::kLengthUnit || t.kind == TokenKind::kMassUnit ||
        t.kind == TokenKind::kForceUnit || t.kind == TokenKind::kTimeUnit ||
        t.kind == TokenKind::kDensityUnit ||
        t.kind == TokenKind::kImpulseUnit) {
      if (prev_token_kind != TokenKind::kNumber) {
        std::cerr << "Error: Unit can't be standalone! " << t.line << "\n";
        return 1;
      }
      for (auto &var : variables_) {
        if (var.name == last_symbol) {
          switch (t.kind) {
          case TokenKind::kLengthUnit:
            var.type = TypeName::kLength;
            break;
          case TokenKind::kMassUnit:
            var.type = TypeName::kMass;
            break;
          case TokenKind::kForceUnit:
            var.type = TypeName::kForce;
            break;
          case TokenKind::kTimeUnit:
            var.type = TypeName::kTime;
            break;
          case TokenKind::kDensityUnit:
            var.type = TypeName::kDensity;
            break;
          case TokenKind::kImpulseUnit:
            var.type = TypeName::kImpulse;
            break;
          default:
            var.type = TypeName::kUnknown;
            break;
          }
          // Now, add metric conversion logic here if needed, for example,
          // converting "5cm" to "0.05m" based on the unit type.
          switch (var.type) {
          case TypeName::kLength:
            if (LengthUnits.find(t.value) != LengthUnits.end()) {
              float conversion_factor = LengthUnits.at(t.value);
              float number_value = std::stof(var.value);
              var.value = std::to_string(number_value * conversion_factor);
            }
            break;
          case TypeName::kMass:
            if (MassUnits.find(t.value) != MassUnits.end()) {
              float conversion_factor = MassUnits.at(t.value);
              float number_value = std::stof(var.value);
              var.value = std::to_string(number_value * conversion_factor);
            }
            break;
          case TypeName::kForce:
            if (ForceUnits.find(t.value) != ForceUnits.end()) {
              float conversion_factor = ForceUnits.at(t.value);
              float number_value = std::stof(var.value);
              var.value = std::to_string(number_value * conversion_factor);
            }
            break;
          case TypeName::kTime:
            if (TimeUnits.find(t.value) != TimeUnits.end()) {
              float conversion_factor = TimeUnits.at(t.value);
              float number_value = std::stof(var.value);
              var.value = std::to_string(number_value * conversion_factor);
            }
            break;
          case TypeName::kDensity:
            if (DensityUnits.find(t.value) != DensityUnits.end()) {
              float conversion_factor = DensityUnits.at(t.value);
              float number_value = std::stof(var.value);
              var.value = std::to_string(number_value * conversion_factor);
            }
            break;
          case TypeName::kImpulse:
            if (ImpulseUnits.find(t.value) != ImpulseUnits.end()) {
              float conversion_factor = ImpulseUnits.at(t.value);
              float number_value = std::stof(var.value);
              var.value = std::to_string(number_value * conversion_factor);
            }
            break;
          default:
            break;
          }
        }
      }

      size_t pos = last_symbol.find_last_of('/');
      if (pos != std::string::npos) {
        last_symbol = last_symbol.substr(0, pos);
      } else {
        last_symbol.clear();
      }
    }
    if (t.kind == TokenKind::kString) {
      if (prev_token_kind != TokenKind::kColon) {
        std::cerr << "Error: String must follow a colon ':' at line " << t.line
                  << "\n";
        return 1;
      }
      for (auto &var : variables_) {
        if (var.name == last_symbol) {
          var.value = t.value;
          var.type = TypeName::kString;
          break;
        }
      }
      size_t pos = last_symbol.find_last_of('/');
      if (pos != std::string::npos)
        last_symbol = last_symbol.substr(0, pos);
      else
        last_symbol.clear();
    }
    if (t.kind == TokenKind::kLBrace) {
      class_depth.push_back(last_symbol);
      ++brace_depth;
    }
    if (t.kind == TokenKind::kRBrace) {
      if (brace_depth == 0) {
        std::cerr << "Error: Unmatched closing brace '}' at line " << t.line
                  << "\n";
        return 1;
      }

      --brace_depth;

      last_symbol = class_depth.back();
      class_depth.pop_back();

      // If the block we just closed was a builtin struct tag
      // (e.g. "Shape : Cylinder { ... }"), the path has an extra
      // segment for the tag itself that a plain nested block
      // wouldn't have. Strip that first before the normal pop.
      size_t tag_pos = last_symbol.find_last_of('/');
      std::string last_segment = (tag_pos != std::string::npos)
                                     ? last_symbol.substr(tag_pos + 1)
                                     : last_symbol;

      if (std::find(kBuiltinStructs.begin(), kBuiltinStructs.end(),
                    last_segment) != kBuiltinStructs.end()) {
        if (tag_pos != std::string::npos)
          last_symbol = last_symbol.substr(0, tag_pos);
        else
          last_symbol.clear();
      }

      size_t pos = last_symbol.find_last_of('/');
      if (pos != std::string::npos)
        last_symbol = last_symbol.substr(0, pos);
      else
        last_symbol.clear();
    }
    if (t.kind == TokenKind::kLBracket) {
      // Starts a list. Set a bool (in_list) to true and have \n do something
      // different.
      in_list = true;
      list_root = last_symbol;
      last_symbol += "/0";
      list_init_brace_depth = brace_depth;
      list_idx = -1;
      // Representation of index 0, each \n while list is open removes 2 chars
      // from the string and then adds /1, /2 etc.
    }
    if (t.kind == TokenKind::kRBracket) {
      in_list = false;
      last_symbol = list_root;
    }
    prev_token_kind = t.kind;
  }
  return 0;
}

std::optional<VariableDeclaration>
Parser::FindVariableWithName(std::string symbol_to_find) {
  for (const auto &var : variables_) {
    if (var.name == symbol_to_find) {
      return var;
    }
  }
  return std::nullopt;
}

bool Parser::check_shape_fields(
    const std::string &base_path,
    const std::vector<std::pair<std::string, TypeName>> &fields) {
  bool all_ok = true;
  for (const auto &[field, expected_type] : fields) {
    std::string full_path = base_path + "/" + field;
    auto var = Parser::FindVariableWithName(full_path);
    if (!var.has_value()) {
      std::cerr << full_path << " is a required parameter and must exist!"
                << "\n";
      all_ok = false;
    } else if (var.value().type != expected_type) {
      std::cerr << full_path << " is of type '"
                << var_type_to_string(var.value().type)
                << "' which doesn't match the required type '"
                << var_type_to_string(expected_type) << "'!" << "\n";
      all_ok = false;
    }
  }
  return all_ok;
}

bool Parser::check_3d_shape(const std::string &shape_path) {
  auto type = Parser::FindVariableWithName(shape_path + "/Type");
  if (!type.has_value()) {
    std::cerr << shape_path << "/Type is a required parameter and must exist!"
              << "\n";
    return false;
  }
  if (type.value().type != TypeName::kString) {
    std::cerr << shape_path << "/Type is of type '"
              << var_type_to_string(type.value().type)
              << "' which doesn't match the required type 'String'!"
              << "\n";
    return false;
  }

  std::string tag = type.value().value;
  if (tag == "\"Cylinder\"") {
    return check_shape_fields(shape_path, {{"Diameter", TypeName::kLength},
                                           {"Length", TypeName::kLength}});
  } else if (tag == "\"Cone\"") {
    return check_shape_fields(shape_path, {{"Diameter", TypeName::kLength},
                                           {"Length", TypeName::kLength}});
  } else if (tag == "\"Sphere\"") {
    return check_shape_fields(shape_path, {{"Radius", TypeName::kLength}});
  } else if (tag == "\"Cuboid\"") {
    return check_shape_fields(shape_path, {{"Length", TypeName::kLength},
                                           {"Width", TypeName::kLength},
                                           {"Height", TypeName::kLength}});
  } else if (tag == "\"Compound\"") {
    bool ok1 = check_3d_shape(shape_path + "/Shape1");
    bool ok2 = check_3d_shape(shape_path + "/Shape2");
    return ok1 && ok2;
  } else {
    std::cerr << tag << " is not a valid 3D shape at " << shape_path << "\n";
    return false;
  }
}

bool Parser::check_optional_group(
    const std::string &base_path,
    const std::vector<std::pair<std::string, TypeName>> &fields) {
  int present_count = 0;
  for (const auto &[field, expected_type] : fields) {
    if (Parser::FindVariableWithName(base_path + "/" + field).has_value()) {
      present_count++;
    }
  }
  if (present_count == 0) {
    return true;
  }
  if (present_count == static_cast<int>(fields.size())) {
    return check_shape_fields(base_path, fields);
  }

  std::cerr << base_path
            << " is partially defined — either all of its fields "
               "must be present, or none of them!"
            << "\n";
  return false;
}

std::set<std::string> Parser::find_custom_groups() {
  static const std::set<std::string> kKnownComponents = {
      "Name", "NoseCone", "BodyTube", "Fins", "Motor"};
  std::set<std::string> found;
  for (const auto &var : variables_) {
    size_t first_slash = var.name.find('/');
    if (first_slash == std::string::npos)
      continue;
    size_t second_slash = var.name.find('/', first_slash + 1);
    std::string component =
        (second_slash != std::string::npos)
            ? var.name.substr(first_slash + 1, second_slash - first_slash - 1)
            : var.name.substr(first_slash + 1);
    if (!kKnownComponents.count(component)) {
      found.insert(component);
    }
  }
  return found;
}

bool Parser::check_custom_group(const std::string &group_name) {
  std::string base = "Rocket/" + group_name;

  if (!check_3d_shape(base + "/Shape"))
    return false;

  if (!check_shape_fields(base, {{"Material", TypeName::kDensity}}))
    return false;

  bool has_top =
      Parser::FindVariableWithName(base + "/Position_From_Top").has_value();
  bool has_bottom =
      Parser::FindVariableWithName(base + "/Position_From_Bottom").has_value();

  if (has_top && has_bottom) {
    std::cerr << base
              << " can't have both Position_From_Top and Position_From_Bottom!"
              << "\n";
    return false;
  }
  if (!has_top && !has_bottom) {
    std::cerr << base
              << " must have either Position_From_Top or Position_From_Bottom!"
              << "\n";
    return false;
  }
  // Whichever one is present, check its type.
  std::string which = has_top ? "Position_From_Top" : "Position_From_Bottom";
  return check_shape_fields(base, {{which, TypeName::kLength}});
}

int Parser::semantic_analysis() {
  for (const auto &[path, expected_type] : symbols_needed) {
    if (!Parser::FindVariableWithName(path).has_value()) {
      std::cerr << path << " is a required parameter and must exist!"
                << "\n";
      return 1;
    } else {
      // Variable exists, so check type.
      if (!(Parser::FindVariableWithName(path).value().type == expected_type)) {
        std::cerr << path << " is of type '"
                  << var_type_to_string(
                         Parser::FindVariableWithName(path).value().type)
                  << "' which doesn't match the required type '"
                  << var_type_to_string(expected_type) << "'!" << "\n";
        return 1;
      }
    }
  }
  // Check shapes.
  // 1. Rocket/Fin/Shape/Type
  auto type = Parser::FindVariableWithName("Rocket/Fins/Shape/Type");
  if (!type.has_value()) {
    std::cerr
        << "Rocket/Fins/Shape/Type is a required parameter and must exist!"
        << "\n";
    return 1;
  } else if (type.value().type != TypeName::kString) {
    std::cerr << "Rocket/Fins/Shape/Type is of type '"
              << var_type_to_string(type.value().type)
              << "' which doesn't match the required type 'String'!"
              << "\n";
    return 1;
  } else {
    VariableDeclaration var = type.value();
    const std::string shape_base = "Rocket/Fins/Shape";

    if (var.value == "\"Trapezoid\"") {
      if (!check_shape_fields(shape_base, {{"RootChord", TypeName::kLength},
                                           {"TipChord", TypeName::kLength},
                                           {"Height", TypeName::kLength},
                                           {"Side2", TypeName::kLength}})) {
        return 1;
      }
    } else if (var.value == "\"Rectangle\"") {
      if (!check_shape_fields(shape_base, {{"Length", TypeName::kLength},
                                           {"Width", TypeName::kLength}})) {
        return 1;
      }
    } else if (var.value == "\"Parallelogram\"") {
      if (!check_shape_fields(shape_base, {{"Length", TypeName::kLength},
                                           {"Side2", TypeName::kLength},
                                           {"Height", TypeName::kLength}})) {
        return 1;
      }
    } else if (var.value == "\"Polygon\"") {
      // Max parsed points = 32
      for (int i = 0; i < 32; ++i) {
        auto x = Parser::FindVariableWithName("Rocket/Fins/Shape/Points/" +
                                              std::to_string(i) + "/x");
        auto y = Parser::FindVariableWithName("Rocket/Fins/Shape/Points/" +
                                              std::to_string(i) + "/y");
        if (!x.has_value() || !y.has_value()) {
          // This means we've reached the end of the list of points, with the
          // number of points = i. Example, this path is reached on i = 4, that
          // means i = 0, 1, 2, 3 all had valid values, hence 4 points.
          if (i < 3) {
            std::cerr << "A polygon can't have less than 3 vertices!"
                      << "\n";
            return 1;
          }
        } else {
          if (x.value().type != TypeName::kLength ||
              y.value().type != TypeName::kLength) {
            std::cerr << "All polygon coordinates (x and y) need to be in a "
                         "length unit, like cm."
                      << "\n";
            return 1;
          }
        }
      }
    } else {
      std::cerr << shape_base << "/Type '" << var.value
                << "' is not a valid 2D shape for Fins!" << "\n";
    }
  }
  // 2: 3D things.
  // Other things that are mandatorily 3d shapes include:
  // Rocket/Motor/Shape and custom 3d components, nothing else should ideally
  // have a 3D shape.
  if (!check_3d_shape("Rocket/Motor/Shape")) {
    return 1;
  }
  if (!check_optional_group(
          "Rocket/NoseCone/Shoulder",
          {{"Diameter", TypeName::kLength}, {"Length", TypeName::kLength}})) {
    return 1;
  }

  if (!check_optional_group("Rocket/NoseCone/Parachute",
                            {{"Diameter", TypeName::kLength},
                             {"Thickness", TypeName::kLength},
                             {"Material", TypeName::kDensity}})) {
    return 1;
  }
  bool has_curve =
      Parser::FindVariableWithName("Rocket/Motor/Curve/0/time").has_value();
  if (has_curve) {
    for (int i = 0; i < 32; ++i) {
      auto time = Parser::FindVariableWithName("Rocket/Motor/Curve/" +
                                               std::to_string(i) + "/time");
      auto force = Parser::FindVariableWithName("Rocket/Motor/Curve/" +
                                                std::to_string(i) + "/force");
      if (!time.has_value() || !force.has_value()) {
        if (i == 0) {
          return 1;
        }
      } else {
        if (time.value().type != TypeName::kTime ||
            force.value().type != TypeName::kForce) {
          std::cerr
              << "All time entries in the trust curve need to be in Time "
                 "units, while all force entries need to be in force units."
              << "\n";
          return 1;
        }
      }
    }
  }
  auto groups = find_custom_groups();
  for (const auto &group : groups) {
    Parser::check_custom_group(group);
  }
  return 0;
}

// TODO: Have another symantic analysis called flight_analysis which calls out
// stuff like "shoulder of nose cone bigger than body tube", "mass component
// being larger than body tube size" and other failure paths which could happen
// on the REAL flight. This is also where it would make sense to call physics
// middleware which stores CP/CG/Mass and other sim-critical physics params in
// some middleware interface layer (it shouldn't be in the parser). This value
// is used for checking for stability based on CP and CG and thrust/weight ratio
// based on mass.

int Parser::transpiler() {
  // The goal of this function is to convert the already analyzed AST into
  // transpiled three.js code If symantic_analysis passed, we can assume this
  // var always exists.
  std::string nosecone_type =
      Parser::FindVariableWithName("Rocket/NoseCone/Type").value().value;
  double radius = static_cast<double>(std::stof(
                      Parser::FindVariableWithName("Rocket/NoseCone/Diameter")
                          .value()
                          .value)) /
                  2;
  double length = static_cast<double>(std::stof(
      Parser::FindVariableWithName("Rocket/NoseCone/Length").value().value));
  double nose_cone_length = static_cast<double>(std::stof(
      Parser::FindVariableWithName("Rocket/NoseCone/Length").value().value));
  std::vector<Point> profile;
  // Placeholder for auto's type deduction
  std::function<double(double)> y = [&](double x) {
    return radius * x / length;
  };
  double thickess = static_cast<double>(std::stof(
      Parser::FindVariableWithName("Rocket/NoseCone/Thickness").value().value));

  if (nosecone_type == "\"Conic\"") {
    y = [&](double x) { return radius * x / length; };
  } else if (nosecone_type == "\"Parabolic\"") {
    double k = radius / std::sqrt(length);
    // Capture k by value
    y = [k](double x) { return k * std::sqrt(x); };
  } else if (nosecone_type == "\"Elliptical\"") {
    y = [&](double x) {
      double t = (length - x) / length;
      return radius * std::sqrt(1 - t * t);
    };
  } else if (nosecone_type == "\"Ogive\"") {
    double rho = (radius * radius + length * length) / (2 * radius);
    // Capture rho, radius, and length by value
    y = [radius, length, rho](double x) {
      return std::sqrt(rho * rho - (length - x) * (length - x)) + radius - rho;
    };
  } else if (nosecone_type == "\"Haack\"") {
    y = [&](double x) {
      double u = 1 - 2 * x / length;
      double theta = std::acos(u);
      return radius * std::sqrt(theta - u * std::sqrt(1 - u * u)) /
             std::sqrt(M_PI);
    };
  }
  bool large_mesh = false;
  if (length / kLayerThickness > 100000) {
    std::cout
        << "The nose cone has more than 100000 layers and computation may take "
           "significant time and resources.\n"
        << "Estimated number of layers is " << int(length / kLayerThickness)
        << "\n"
        << "A print will be added on the completion of every 10000 layers. \n";
    large_mesh = true;
  }
  for (double x = 0; x <= length; x += kLayerThickness) {
    if (large_mesh && (int(x / kLayerThickness) % 10000 == 0)) {
      std::cout << "[" << int(x / kLayerThickness) << "/"
                << int(length / kLayerThickness) << "]"
                << " - Layers complete. \r";
    }
    profile.push_back({x, y(x)});
  }
  // As per our syntactic checker, if one exists, both must.
  auto shoulder_length_container =
      Parser::FindVariableWithName("Rocket/NoseCone/Shoulder/Length");
  auto shoulder_diameter_container =
      Parser::FindVariableWithName("Rocket/NoseCone/Shoulder/Diameter");
  if (shoulder_length_container.has_value()) {
    double shoulder_length =
        static_cast<double>(std::stof(shoulder_length_container.value().value));
    double shoulder_diameter = static_cast<double>(
        std::stof(shoulder_diameter_container.value().value));
    profile.push_back({length, shoulder_diameter / 2});
    profile.push_back({length + shoulder_length, shoulder_diameter / 2});
    profile.push_back(
        {length + shoulder_length, shoulder_diameter / 2 - thickess});
    profile.push_back({length - thickess, shoulder_diameter / 2 - thickess});
  }
  for (double x = length - thickess; x >= 0; x -= 0.0001) {
    double inner_x = std::max(x - thickess, 0.0);
    double inner_y = y(inner_x) - thickess;
    if (inner_y < 0)
      inner_y = 0;
    profile.push_back({x, inner_y});
  }
  // Next step, body tube!
  // Create another list of lathe points, fortunately this only requires 2 lathe
  // points, (0, diameter/2) and (length, diameter/2)
  auto body_tube_length =
      Parser::FindVariableWithName("Rocket/BodyTube/Length");
  auto body_tube_diameter =
      Parser::FindVariableWithName("Rocket/BodyTube/Diameter");
  double body_tube_thickness = static_cast<double>(std::stof(
      Parser::FindVariableWithName("Rocket/BodyTube/Thickness").value().value));
  double body_length =
      static_cast<double>(std::stof(body_tube_length.value().value));
  double body_radius =
      static_cast<double>(std::stof(body_tube_diameter.value().value)) / 2.0;
  std::vector<Point> cylinder;
  cylinder.push_back({0, body_radius});
  cylinder.push_back({body_length, body_radius});
  cylinder.push_back({body_length, body_radius - body_tube_thickness});
  cylinder.push_back({0, body_radius - body_tube_thickness});
  cylinder.push_back({0, body_radius}); // Seal
  // Start writing the needed threejs code using lathe
  std::ofstream outFile(
      "/Users/aryankrishnan/NovADE/novade-frontend/public/out.js");
  if (!outFile.is_open()) {
    std::cerr << "Error opening file!" << std::endl;
    return 1;
  }
  // Finally fins. There are a couple types.
  std::vector<Point> fin_points;
  std::string fin_type =
      Parser::FindVariableWithName("Rocket/Fins/Shape/Type").value().value;
  double fin_thickness = std::stod(
      Parser::FindVariableWithName("Rocket/Fins/Thickness").value().value);
  int count = std::stoi(
      Parser::FindVariableWithName("Rocket/Fins/Count").value().value);
  double position_from_bottom =
      std::stod(Parser::FindVariableWithName("Rocket/Fins/Position_From_Bottom")
                    .value()
                    .value);
  if (fin_type == "\"Trapezoid\"") {
    // If we are using a trapezoid we need to get the root chord tip chord etc
    double root_chord =
        std::stod(Parser::FindVariableWithName("Rocket/Fins/Shape/RootChord")
                      .value()
                      .value);
    double tip_chord =
        std::stod(Parser::FindVariableWithName("Rocket/Fins/Shape/TipChord")
                      .value()
                      .value);
    double side_2 = std::stod(
        Parser::FindVariableWithName("Rocket/Fins/Shape/Side2").value().value);
    double height = std::stod(
        Parser::FindVariableWithName("Rocket/Fins/Shape/Height").value().value);
    if (side_2 < height) {
      std::cerr << "Side 2 of a valid trapezoid can't be less than the height."
                << "\n";
      return 1;
    }
    double offset = std::sqrt(side_2 * side_2 - height * height);
    fin_points.push_back({root_chord, 0});
    fin_points.push_back({tip_chord - offset, height});
    fin_points.push_back({-offset, height});
    fin_points.push_back({0, 0});
  } else if (fin_type == "\"Rectangle\"") {
    double length = std::stod(
        Parser::FindVariableWithName("Rocket/Fins/Shape/Length").value().value);
    double width = std::stod(
        Parser::FindVariableWithName("Rocket/Fins/Shape/Width").value().value);
    fin_points.push_back({length, 0});
    fin_points.push_back({length, width});
    fin_points.push_back({0, width});
    fin_points.push_back({0, 0});
  } else if (fin_type == "\"Parallelogram\"") {
    double length = std::stod(
        Parser::FindVariableWithName("Rocket/Fins/Shape/Length").value().value);
    double height = std::stod(
        Parser::FindVariableWithName("Rocket/Fins/Shape/Height").value().value);
    double side_2 = std::stod(
        Parser::FindVariableWithName("Rocket/Fins/Shape/Side2").value().value);
    if (side_2 < height) {
      std::cerr << "Side 2 of a valid trapezoid can't be less than the height."
                << "\n";
      return 1;
    }
    double offset = std::sqrt(side_2 * side_2 - height * height);
    fin_points.push_back({length, 0});
    fin_points.push_back({length - offset, height});
    fin_points.push_back({-offset, height});
    fin_points.push_back({0, 0});
  } else if (fin_type == "\"Polygon\"") {
    size_t i = 0;
    auto x = Parser::FindVariableWithName("Rocket/Fins/Shape/Points/" +
                                          std::to_string(i) + "/x");
    auto y = Parser::FindVariableWithName("Rocket/Fins/Shape/Points/" +
                                          std::to_string(i) + "/y");
    while (x.has_value() && y.has_value()) {
      fin_points.push_back(
          {std::stof(x.value().value), std::stof(y.value().value)});
      i++;
      x = Parser::FindVariableWithName("Rocket/Fins/Shape/Points/" +
                                       std::to_string(i) + "/x");
      y = Parser::FindVariableWithName("Rocket/Fins/Shape/Points/" +
                                       std::to_string(i) + "/y");
    }
  }
  // Write to html
  outFile << "export function buildRocket(THREE) {\n"
          << "    // --- Nosecone ---\n"
          << "    const noseconePoints = [];\n";
  for (size_t i = 0; i < profile.size(); ++i) {
    outFile << "    noseconePoints.push(new THREE.Vector2(" << profile[i].y
            << ", " << profile[i].x << "));\n";
  }
  outFile << "    const noseconeGeometry = new "
             "THREE.LatheGeometry(noseconePoints, 64);\n"
          << "    const noseconeMaterial = new THREE.MeshStandardMaterial({ "
             "color: 0xffffff, roughness: 0.5 });\n"
          << "    const noseconeMesh = new THREE.Mesh(noseconeGeometry, "
             "noseconeMaterial);\n\n"
          << "noseconeMesh.name = 'nosecone'\n"
          << "    // --- Body Tube ---\n"
          << "    const bodyTubePoints = [];\n";
  for (size_t j = 0; j < cylinder.size(); ++j) {
    outFile << "    bodyTubePoints.push(new THREE.Vector2(" << cylinder[j].y
            << ", " << cylinder[j].x << "));\n";
  }
  outFile << "    const bodyTubeGeometry = new "
             "THREE.LatheGeometry(bodyTubePoints, 64);\n"
          << "    const bodyTubeMaterial = new THREE.MeshStandardMaterial({ "
             "color: 0xb5651d, roughness: 0.8 });\n"
          << "    const bodyTubeMesh = new THREE.Mesh(bodyTubeGeometry, "
             "bodyTubeMaterial);\n\n"
          << "    bodyTubeMesh.name = 'bodytube';\n\n"
          << "    // --- Fins ---\n"
          << "    const finShape = new THREE.Shape();\n";
  for (size_t i = 0; i < fin_points.size(); ++i) {
    if (i == 0) {
      outFile << "    finShape.moveTo(" << fin_points[i].x << ", "
              << fin_points[i].y << ");\n";
    } else {
      outFile << "    finShape.lineTo(" << fin_points[i].x << ", "
              << fin_points[i].y << ");\n";
    }
  }
  outFile
      << "    const finGeometry = new THREE.ExtrudeGeometry(finShape, "
         "{ depth: "
      << fin_thickness << ", bevelEnabled: false });\n"
      << "    const finMaterial = new THREE.MeshStandardMaterial({ "
         "color: 0x888888, roughness: 0.6 });\n\n"
      << "    const rocket = new THREE.Group();\n"
      << "    bodyTubeMesh.position.set(0, " << nose_cone_length << ", 0);\n"
      << "    rocket.add(noseconeMesh);\n"
      << "    rocket.add(bodyTubeMesh);\n\n"
      << "    const nFins = " << count << ";\n"
      << "    const posFromBottom = -" << position_from_bottom << ";\n"
      << "    const bodyRadius = " << body_radius << ";\n"
      << "    for (let i = 0; i < nFins; i++) {\n"
      << "        const finMesh = new THREE.Mesh(finGeometry, finMaterial);\n"
      << "        finMesh.rotateZ(Math.PI / 2); // orientation correction\n"
      << "        finMesh.rotateZ(Math.PI); // orientation correction\n"
      << "        finMesh.position.x = bodyRadius;\n"
      << "        finMesh.name = 'fin_' + i;\n"
      << "        const finPivot = new THREE.Object3D();\n"
      << "        finPivot.rotation.y = i * (2 * Math.PI / nFins);\n"
      << "        finPivot.position.y = posFromBottom + " << nose_cone_length
      << " + " << body_length << "\n"
      << "        finPivot.add(finMesh);\n"
      << "        rocket.add(finPivot);\n"
      << "    }\n\n"
      << "    rocket.updateMatrixWorld(true);\n"
      << "    return rocket;\n"
      << "}\n";
  profile_ = std::move(profile);
  return 0;
}

int Parser::Compile() {
  auto start = std::chrono::steady_clock::now();
  if (Tokenize() != 0) {
    auto end = std::chrono::steady_clock::now();
    auto duration =
        std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    std::cout << "Failure to Tokenize! Time taken: " << duration.count()
              << " microseconds. With\n";
    return 1;
  }
  if (Parse() != 0) {
    auto end = std::chrono::steady_clock::now();
    auto duration =
        std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    std::cout << "Failure to Parse! Time taken: " << duration.count()
              << " microseconds. With\n";
    return 1;
  }
  if (semantic_analysis() != 0) {
    auto end = std::chrono::steady_clock::now();
    auto duration =
        std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    std::cout << "Failure in Analysis! Time taken: " << duration.count()
              << " microseconds. With\n";
    return 1;
  }
  if (transpiler() != 0) {
    auto end = std::chrono::steady_clock::now();
    auto duration =
        std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    std::cout << "Failure to Transpile! Time taken: " << duration.count()
              << " microseconds. With\n";
    return 1;
  }
  auto end = std::chrono::steady_clock::now();
  auto duration =
      std::chrono::duration_cast<std::chrono::microseconds>(end - start);
  std::cout << "Success! Time taken: " << duration.count()
            << " microseconds.\n \n";
  return 0;
}
