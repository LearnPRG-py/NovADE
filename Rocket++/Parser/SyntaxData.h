#ifndef SYNTAXDATA_H_
#define SYNTAXDATA_H_
#include <map>
#include <string>
#include <vector>
constexpr float kLayerThickness =
    1e-4; // Resolution detail for nose cone, 0.1mm.

// Supported units and their conversion factors to SI units
const std::map<std::string, float> LengthUnits{
    {"mm", 1e-3}, {"cm", 1e-2}, {"m", 1}, {"km", 1e3}};
const std::map<std::string, float> MassUnits{
    {"g", 1e-3}, {"kg", 1}, {"t", 1e3}};
const std::map<std::string, float> ForceUnits{{"N", 1}, {"kN", 1e3}};
const std::map<std::string, float> TimeUnits{
    {"s", 1}, {"min", 60}, {"h", 3600}};
const std::map<std::string, float> DensityUnits{
    {"kg/m^3", 1}, {"g/cm^3", 1000}, {"g/cc", 1000}};
const std::map<std::string, float> ImpulseUnits{{"Ns", 1}, {"kNs", 1e3}};

// Kinds of different program tokens.
enum class TokenKind {
  kIdentifier,
  kNumber,
  kLengthUnit,  // mm, cm, m, km
  kMassUnit,    // g, kg, t
  kForceUnit,   // N, kN
  kTimeUnit,    // s, min, h
  kDensityUnit, // kg/m^3, g/cm^3
  kImpulseUnit, // Ns, kNs
  kString,
  kColon,
  kComma,
  kNewline,
  kLBrace,
  kRBrace,
  kLBracket,
  kRBracket,
  kEof,
  kInvalid,
};

struct Token {
  TokenKind kind;
  std::string value;
  int line;
};

inline Token ClassifyUnit(const std::string &unit, int line) {
  if (LengthUnits.find(unit) != LengthUnits.end()) {
    return Token{TokenKind::kLengthUnit, unit, line};
  } else if (MassUnits.find(unit) != MassUnits.end()) {
    return Token{TokenKind::kMassUnit, unit, line};
  } else if (ForceUnits.find(unit) != ForceUnits.end()) {
    return Token{TokenKind::kForceUnit, unit, line};
  } else if (TimeUnits.find(unit) != TimeUnits.end()) {
    return Token{TokenKind::kTimeUnit, unit, line};
  } else if (DensityUnits.find(unit) != DensityUnits.end()) {
    return Token{TokenKind::kDensityUnit, unit, line};
  } else if (ImpulseUnits.find(unit) != ImpulseUnits.end()) {
    return Token{TokenKind::kImpulseUnit, unit, line};
  } else {
    return Token{TokenKind::kInvalid, unit, line};
  }
}

inline std::string TokenKindName(TokenKind kind) {
  switch (kind) {
  case TokenKind::kIdentifier:
    return "Identifier";
  case TokenKind::kNumber:
    return "Number";
  case TokenKind::kLengthUnit:
    return "LengthUnit";
  case TokenKind::kMassUnit:
    return "MassUnit";
  case TokenKind::kForceUnit:
    return "ForceUnit";
  case TokenKind::kTimeUnit:
    return "TimeUnit";
  case TokenKind::kDensityUnit:
    return "DensityUnit";
  case TokenKind::kImpulseUnit:
    return "ImpulseUnit";
  case TokenKind::kString:
    return "String";
  case TokenKind::kColon:
    return "Colon";
  case TokenKind::kComma:
    return "Comma";
  case TokenKind::kNewline:
    return "Newline";
  case TokenKind::kLBrace:
    return "LBrace";
  case TokenKind::kRBrace:
    return "RBrace";
  case TokenKind::kLBracket:
    return "LBracket";
  case TokenKind::kRBracket:
    return "RBracket";
  case TokenKind::kEof:
    return "Eof";
  case TokenKind::kInvalid:
    return "Invalid";
  }
  return "Unknown"; // Should never reach here
}

const std::vector<std::string> kBuiltinStructs = {
    "Cylinder", "Circle", "Rectangle", "Square",
    "Sphere",   "Cone",   "Trapezoid", "Compound"};

enum class TypeName {
  kUnknown,
  kNumber,
  kLength,
  kMass,
  kForce,
  kTime,
  kDensity,
  kImpulse,
  kString,
};

struct VariableDeclaration {
  std::string name;
  std::string value;
  TypeName type;
};

inline std::string var_type_to_string(TypeName type) {
  switch (type) {
  case TypeName::kString:
    return "String";
  case TypeName::kNumber:
    return "Number";
  case TypeName::kLength:
    return "Length";
  case TypeName::kMass:
    return "Mass";
  case TypeName::kForce:
    return "Force";
  case TypeName::kTime:
    return "Time";
  case TypeName::kDensity:
    return "Density";
  case TypeName::kImpulse:
    return "Impulse";
  case TypeName::kUnknown:
    return "Unknown";
  }
  return "Unknown";
}

const std::vector<std::pair<std::string, TypeName>> symbols_needed = {
    {"Rocket/NoseCone/Type", TypeName::kString},
    {"Rocket/NoseCone/Diameter", TypeName::kLength},
    {"Rocket/NoseCone/Length", TypeName::kLength},
    {"Rocket/NoseCone/Material", TypeName::kDensity},
    {"Rocket/NoseCone/Thickness", TypeName::kLength},

    {"Rocket/BodyTube/Diameter", TypeName::kLength},
    {"Rocket/BodyTube/Length", TypeName::kLength},
    {"Rocket/BodyTube/Material", TypeName::kDensity},
    {"Rocket/BodyTube/Thickness", TypeName::kLength},

    {"Rocket/Fins/Count", TypeName::kNumber},
    {"Rocket/Fins/Material", TypeName::kDensity},
    {"Rocket/Fins/Thickness", TypeName::kLength},
    {"Rocket/Fins/Position_From_Bottom", TypeName::kLength},

    {"Rocket/Motor/Name", TypeName::kString},
    {"Rocket/Motor/TotalImpulse", TypeName::kImpulse},
    {"Rocket/Motor/BurnTime", TypeName::kTime},
    {"Rocket/Motor/MassWithFuel", TypeName::kMass},
    {"Rocket/Motor/DryMass", TypeName::kMass},
    {"Rocket/Motor/Position_From_Bottom", TypeName::kLength}};

#endif // SYNTAXDATA_H_