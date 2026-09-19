#include "flight_analysis.h"
#include "../Parser/SyntaxData.h"
#include "../Parser/core_parser.h"
#include <cmath>
#include <set>
#include <iostream>
#include <string>
#include <vector>

enum class NoseConeTypes : uint8_t {
  kConical, // C_p of this always at 2/3 length from top
  kOgive,   // When criticality (diameter > 2l), C_p is 1/3 length from the top,
          // else c_p starts at 7/15 of length and progresses down in an almost
          // exponential way w diameter
          // At diameter 0 and length 6, we have a cp of 2.8cm
          // diam 1 2.79
          // diam 2 2.78
          // diam 3 2.74
          // diam 4 2.7
          // diam 5 2.65
          // Almost something equal to 2.8 - d(d+1)/2 for 6 cm
          // For 12cm this is almost the same
          // except 2.79 is at 2*
          // 2.78 is at 4 etc.
  kElliptical, // C_p is always at l/3 length from top
  kParabolic,  // C_p is always at 7l/15
  kHaack,      // C_p is always at l/2
};

enum class FinTypes : uint8_t {
  kTrapezoid,
  kRectangle,
  kParallelogram,
  // kPolygon - Todo add support for this later
};

// Now a function to return the fin properties based on the polygon.
FinProperties GetFinProperties(FinTypes type) {
  const std::string shape_base = "Rocket/Fins/Shape";
  float area;
  Point2D cg;

  VariableDeclaration var =
      Parser::FindVariableWithName(shape_base + "/Type").value();

  if (var.value == "\"Trapezoid\"") {
    float root_chord = std::stof(
        Parser::FindVariableWithName(shape_base + "/RootChord").value().value);
    float tip_chord = std::stof(
        Parser::FindVariableWithName(shape_base + "/TipChord").value().value);
    float height = std::stof(
        Parser::FindVariableWithName(shape_base + "/Height").value().value);
    float side2 = std::stof(
        Parser::FindVariableWithName(shape_base + "/Side2").value().value);

    area = (root_chord + tip_chord) * height / 2.0f;
    float offset = std::sqrt(side2 * side2 - height * height);
    float y_cg = height * (root_chord + 2.0f * tip_chord) /
                 (3.0 * (root_chord + tip_chord));
    float x_cg = (root_chord * height * (root_chord / 2.0f) +
                  tip_chord * height * (offset + tip_chord / 2.0f)) /
                 (2.0f * area);
    cg = {x_cg, y_cg};
  } else if (var.value == "\"Rectangle\"") {
    float length = std::stof(
        Parser::FindVariableWithName(shape_base + "/Length").value().value);
    float width = std::stof(
        Parser::FindVariableWithName(shape_base + "/Width").value().value);

    area = length * width;
    cg = {length / 2.0f, width / 2.0f};
  } else if (var.value == "\"Parallelogram\"") {
    float length = std::stof(
        Parser::FindVariableWithName(shape_base + "/Length").value().value);
    float side2 = std::stof(
        Parser::FindVariableWithName(shape_base + "/Side2").value().value);
    float height = std::stof(
        Parser::FindVariableWithName(shape_base + "/Height").value().value);

    area = length * height;
    float offset = std::sqrt(side2 * side2 - height * height);
    cg = {length / 2.0f + offset / 2.0f, height / 2.0f};
  }

  float thickness = std::stof(
      Parser::FindVariableWithName("Rocket/Fins/Thickness").value().value);
  float density = std::stof(
      Parser::FindVariableWithName("Rocket/Fins/Material").value().value);
  float count = std::stof(
      Parser::FindVariableWithName("Rocket/Fins/Count").value().value);

  return {area, area * thickness * count, cg,
          area * thickness * density * count};
}

SolidProperties GetBodyProperties() {
  float length = std::stof(
      Parser::FindVariableWithName("Rocket/BodyTube/Length").value().value);
  float diameter = std::stof(
      Parser::FindVariableWithName("Rocket/BodyTube/Diameter").value().value);
  float thickness = std::stof(
      Parser::FindVariableWithName("Rocket/BodyTube/Thickness").value().value);
  float density = std::stof(
      Parser::FindVariableWithName("Rocket/BodyTube/Material").value().value);

  float volume = M_PI * (diameter / 2.0f) * (diameter / 2.0f) * length -
                 M_PI * ((diameter - 2.0f * thickness) / 2.0f) *
                     ((diameter - 2.0f * thickness) / 2.0f) * length;

  return {volume, volume * density, length / 2.0f};
}

SolidProperties GetNoseConeProperties() {
  std::string type =
      Parser::FindVariableWithName("Rocket/NoseCone/Type").value().value;

  float volume = 0;
  float moment = 0;
  float transition =
      std::stof(Parser::FindVariableWithName("Rocket/NoseCone/Length")
                    .value()
                    .value) /
          kLayerThickness +
      (Parser::FindVariableWithName("Rocket/NoseCone/Shoulder/Length")
               .has_value()
           ? 2
           : 0);

  for (size_t i = 0; i + 1 < Parser::profile_.size(); ++i) {
    float sign = i < transition ? 1.0 : -1.0;
    float r1 = Parser::profile_[i].y;
    float r2 = Parser::profile_[i + 1].y;
    float dx = std::abs(Parser::profile_[i + 1].x - Parser::profile_[i].x);
    float segment_volume = M_PI * (r1 * r1 + r2 * r2) / 2.0f * dx;
    float segment_cg =
        (Parser::profile_[i].x + Parser::profile_[i + 1].x) / 2.0f;

    volume += sign * segment_volume;
    moment += sign * segment_volume * segment_cg;
  }

  float cg = moment / volume;

  return {volume,
          volume *
              std::stof(Parser::FindVariableWithName("Rocket/NoseCone/Material")
                            .value()
                            .value),
          cg};
}

ShapeProperties GetShapeProperties(const std::string &path) {
  std::string type = Parser::FindVariableWithName(path + "/Type").value().value;

  float volume;
  float cg;
  float height;

  if (type == "\"Cylinder\"") {
    float diameter = std::stof(
        Parser::FindVariableWithName(path + "/Diameter").value().value);
    height =
        std::stof(Parser::FindVariableWithName(path + "/Length").value().value);

    float radius = diameter / 2.0f;
    volume = M_PI * radius * radius * height;
    cg = height / 2.0f;
  } else if (type == "\"Cone\"") {
    float diameter = std::stof(
        Parser::FindVariableWithName(path + "/Diameter").value().value);
    height =
        std::stof(Parser::FindVariableWithName(path + "/Length").value().value);

    float radius = diameter / 2.0f;
    volume = M_PI * radius * radius * height / 3.0;
    cg = height / 4.0;
  } else if (type == "\"Sphere\"") {
    float radius =
        std::stof(Parser::FindVariableWithName(path + "/Radius").value().value);

    volume = 4.0 / 3.0 * M_PI * radius * radius * radius;
    height = 2.0f * radius;
    cg = radius;
  } else if (type == "\"Cuboid\"") {
    float length =
        std::stof(Parser::FindVariableWithName(path + "/Length").value().value);
    float width =
        std::stof(Parser::FindVariableWithName(path + "/Width").value().value);
    height =
        std::stof(Parser::FindVariableWithName(path + "/Height").value().value);

    volume = length * width * height;
    cg = height / 2.0;
  } else if (type == "\"Compound\"") {
    ShapeProperties a = GetShapeProperties(path + "/Shape1");
    ShapeProperties b = GetShapeProperties(path + "/Shape2");

    volume = a.volume + b.volume;
    cg = (a.volume * a.cg + b.volume * (a.height + b.cg)) / volume;
    height = a.height + b.height;

    return {volume, a.mass + b.mass, cg, height};
  }

  std::string material_path = path;
  material_path.replace(material_path.find("/Shape"), 6, "/Material");

  auto material = Parser::FindVariableWithName(material_path);
  float mass =
      material.has_value() ? volume * std::stof(material.value().value) : 0.0f;

  return {volume, mass, cg, height};
}

SolidProperties GetMotorProperties() {
  float mass = std::stof(
      Parser::FindVariableWithName("Rocket/Motor/MassWithFuel").value().value);

  auto shape = GetShapeProperties("Rocket/Motor/Shape");
  return {shape.volume, mass, shape.cg};
}

std::vector<SolidProperties> GetCustomGroupProperties() {
  std::set<std::string> custom_groups = Parser::find_custom_groups();
  std::vector<SolidProperties> group_properties;

  // Process each custom group and calculate its properties.
  for (const auto &group : custom_groups) {
    auto shape_props = GetShapeProperties("Rocket/" + group + "/Shape");

    group_properties.push_back(
        {shape_props.volume, shape_props.mass, shape_props.cg});
  }

  return group_properties;
}

// Now time for the function that calculates the actual rocket mass and CG based
// on the properties of the individual components.
MassProperties FindMassProperties() {
  SolidProperties nose_cone = GetNoseConeProperties();
  SolidProperties body_tube = GetBodyProperties();
  SolidProperties motor = GetMotorProperties();
  FinProperties fins = GetFinProperties(FinTypes::kTrapezoid);
  std::vector<SolidProperties> custom_groups = GetCustomGroupProperties();
  std::set<std::string> group_names = Parser::find_custom_groups();

  float nose_length = std::stof(
      Parser::FindVariableWithName("Rocket/NoseCone/Length").value().value);
  float body_length = std::stof(
      Parser::FindVariableWithName("Rocket/BodyTube/Length").value().value);

  // Convert local CGs to rocket-top coordinates.
  body_tube.cg += nose_length;
  fins.cg.y = nose_length + body_length - fins.cg.y;
  motor.cg = nose_length + body_length - motor.cg;
  float total_mass = nose_cone.mass + body_tube.mass + motor.mass + fins.mass;
  float total_moment = nose_cone.mass * nose_cone.cg +
                       body_tube.mass * body_tube.cg + motor.mass * motor.cg +
                       fins.mass * fins.cg.y;

  size_t i = 0;
  for (const auto &group : custom_groups) {
    const std::string &group_name = *std::next(group_names.begin(), i++);
    std::string base = "Rocket/" + group_name;
    auto top = Parser::FindVariableWithName(base + "/Position_From_Top");
    float group_cg;
    if (top.has_value()) {
      group_cg = std::stof(top.value().value) + group.cg;
    } else {
      float bottom =
          std::stof(Parser::FindVariableWithName(base + "/Position_From_Bottom")
                        .value()
                        .value);
      group_cg = nose_length + body_length - bottom - group.cg;
    }
    total_mass += group.mass;
    total_moment += group.mass * group_cg;
  }
  float cg = total_moment / total_mass;
  return {total_mass, cg};
}

float GetNoseConeCP() {
  std::string type =
      Parser::FindVariableWithName("Rocket/NoseCone/Type").value().value;
  float length = std::stof(
      Parser::FindVariableWithName("Rocket/NoseCone/Length").value().value);
  float diameter = std::stof(
      Parser::FindVariableWithName("Rocket/NoseCone/Diameter").value().value);

  if (type == "\"Conic\"") {
    return (2.0f / 3.0f) * length;
  } else if (type == "\"Ogive\"") {
    return diameter > 2.0f * length ? length / 3.0f : (7.0f / 15.0f) * length;
  } else if (type == "\"Elliptical\"") {
    return length / 3.0f;
  } else if (type == "\"Parabolic\"") {
    return (7.0f / 15.0f) * length;
  } else if (type == "\"Haack\"") {
    return length / 2.0f;
  }
  return length / 2.0f;
}

struct FinAeroProperties {
  float cn;
  float cp_x;
};

float GetFinArea() {
  const std::string shape_base = "Rocket/Fins/Shape";
  VariableDeclaration var =
      Parser::FindVariableWithName(shape_base + "/Type").value();

  float area;

  if (var.value == "\"Trapezoid\"") {
    float root_chord = std::stof(
        Parser::FindVariableWithName(shape_base + "/RootChord").value().value);
    float tip_chord = std::stof(
        Parser::FindVariableWithName(shape_base + "/TipChord").value().value);
    float height = std::stof(
        Parser::FindVariableWithName(shape_base + "/Height").value().value);

    area = (root_chord + tip_chord) * height / 2.0f;
  } else if (var.value == "\"Rectangle\"") {
    float length = std::stof(
        Parser::FindVariableWithName(shape_base + "/Length").value().value);
    float width = std::stof(
        Parser::FindVariableWithName(shape_base + "/Width").value().value);

    area = length * width;
  } else if (var.value == "\"Parallelogram\"") {
    float length = std::stof(
        Parser::FindVariableWithName(shape_base + "/Length").value().value);
    float height = std::stof(
        Parser::FindVariableWithName(shape_base + "/Height").value().value);

    area = length * height;
  }

  float count = std::stof(
      Parser::FindVariableWithName("Rocket/Fins/Count").value().value);

  return area * count;
}

FinAeroProperties GetFinAeroProperties() {
  const std::string shape_base = "Rocket/Fins/Shape";
  VariableDeclaration var =
      Parser::FindVariableWithName(shape_base + "/Type").value();

  float root_chord, tip_chord, height, l;

  if (var.value == "\"Trapezoid\"") {
    root_chord = std::stof(
        Parser::FindVariableWithName(shape_base + "/RootChord").value().value);
    tip_chord = std::stof(
        Parser::FindVariableWithName(shape_base + "/TipChord").value().value);
    height = std::stof(
        Parser::FindVariableWithName(shape_base + "/Height").value().value);
    float side2 = std::stof(
        Parser::FindVariableWithName(shape_base + "/Side2").value().value);
    l = std::sqrt(side2 * side2 - height * height);
  } else if (var.value == "\"Rectangle\"") {
    root_chord = tip_chord = std::stof(
        Parser::FindVariableWithName(shape_base + "/Length").value().value);
    height = std::stof(
        Parser::FindVariableWithName(shape_base + "/Width").value().value);
    l = 0.0f;
  } else if (var.value == "\"Parallelogram\"") {
    root_chord = tip_chord = std::stof(
        Parser::FindVariableWithName(shape_base + "/Length").value().value);
    height = std::stof(
        Parser::FindVariableWithName(shape_base + "/Height").value().value);
    float side2 = std::stof(
        Parser::FindVariableWithName(shape_base + "/Side2").value().value);
    l = std::sqrt(side2 * side2 - height * height);
  }

  float count = std::stof(
      Parser::FindVariableWithName("Rocket/Fins/Count").value().value);
  float body_diameter = std::stof(
      Parser::FindVariableWithName("Rocket/BodyTube/Diameter").value().value);
  float body_radius = body_diameter / 2.0f;

  float k_fb = 1.0f + body_radius / (height + body_radius);
  float cn =
      k_fb *
      (4.0f * count * (height / body_diameter) * (height / body_diameter)) /
      (1.0f + std::sqrt(1.0f + (2.0f * l / (root_chord + tip_chord)) *
                                   (2.0f * l / (root_chord + tip_chord))));

  float cp_x =
      l * (root_chord + 2.0f * tip_chord) / (3.0f * (root_chord + tip_chord)) +
      (1.0f / 6.0f) * (root_chord + tip_chord -
                       (root_chord * tip_chord) / (root_chord + tip_chord));

  return {cn, cp_x};
}

float FindCenterOfPressure() {
  const float kCnNose = 2.0f;

  float nose_length = std::stof(
      Parser::FindVariableWithName("Rocket/NoseCone/Length").value().value);
  float body_length = std::stof(
      Parser::FindVariableWithName("Rocket/BodyTube/Length").value().value);
  float fin_position_from_bottom =
      std::stof(Parser::FindVariableWithName("Rocket/Fins/Position_From_Bottom")
                    .value()
                    .value);
  float root_chord_lookup = std::stof(
      Parser::FindVariableWithName("Rocket/Fins/Shape/RootChord").has_value()
          ? Parser::FindVariableWithName("Rocket/Fins/Shape/RootChord")
                .value()
                .value
          : Parser::FindVariableWithName("Rocket/Fins/Shape/Length")
                .value()
                .value);

  float nose_cp = GetNoseConeCP();
  FinAeroProperties fins = GetFinAeroProperties();

  // Fin root leading edge, in rocket-top coordinates.
  float fin_leading_edge =
      nose_length + body_length - fin_position_from_bottom - root_chord_lookup;
  float fin_cp = fin_leading_edge + fins.cp_x;

  float total_cn = kCnNose + fins.cn;
  float total_moment = kCnNose * nose_cp + fins.cn * fin_cp;

  return total_moment / total_cn;
}

FlightAnalysis GetRocketStatistics() {
    MassProperties mass_props = FindMassProperties();
    float cp = FindCenterOfPressure();
      float body_diam = std::stof(Parser::FindVariableWithName("Rocket/BodyTube/Diameter")
                .value()
                .value);
    std::cout << "Flight analysis completed successfully!" << std::endl;
    return {mass_props.mass, mass_props.cg, cp, (cp - mass_props.cg)/body_diam};
}
