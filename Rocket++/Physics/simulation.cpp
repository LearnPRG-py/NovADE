#include "simulation.h"
#include "../Parser/core_parser.h"
#include "flight_analysis.h"
#include "helpers/pid.h"
#include "helpers/quaternion.h"

#include <algorithm>
#include <cmath>

SimData run_full_sim(SimSettings &settings,
                     const SimPoint &initial_conditions) {
  SimData sim_data;
  sim_data.push_back(initial_conditions);

  // Fetch simulation parameters from the parser.
  float burn_time = std::stof(
      Parser::FindVariableWithName("Rocket/Motor/BurnTime").value().value);
  std::vector<std::pair<float, float>> thrust_curve;
  auto curve_var = Parser::FindVariableWithName("Rocket/Motor/Curve/0/time");
  if (curve_var.has_value()) {
    for (int i = 0; i < 32; ++i) {
      auto time_var = Parser::FindVariableWithName("Rocket/Motor/Curve/" +
                                                   std::to_string(i) + "/time");
      auto force_var = Parser::FindVariableWithName(
          "Rocket/Motor/Curve/" + std::to_string(i) + "/force");
      if (time_var.has_value() && force_var.has_value()) {
        float time = std::stof(time_var.value().value);
        float force = std::stof(force_var.value().value);
        thrust_curve.push_back({time, force});
      } else {
        break; // No more valid entries
      }
    }
  }
  float length_total =
      std::stof(Parser::FindVariableWithName("Rocket/BodyTube/Length")
                    .value()
                    .value) +
      std::stof(
          Parser::FindVariableWithName("Rocket/NoseCone/Length").value().value);

  Quaternion quaternion_class;
  PIDController pid_x(settings.pid_settings_x.kp, settings.pid_settings_x.ki,
                      settings.pid_settings_x.kd,
                      settings.pid_settings_x.max_output,
                      settings.pid_settings_x.min_output);
  PIDController pid_z(settings.pid_settings_z.kp, settings.pid_settings_z.ki,
                      settings.pid_settings_z.kd,
                      settings.pid_settings_z.max_output,
                      settings.pid_settings_z.min_output);
  PIDController pid_roll(
      settings.pid_settings_roll.kp, settings.pid_settings_roll.ki,
      settings.pid_settings_roll.kd, settings.pid_settings_roll.max_output,
      settings.pid_settings_roll.min_output);

  float lateral_area =
      std::stof(Parser::FindVariableWithName("Rocket/BodyTube/Diameter")
                    .value()
                    .value) *
      std::stof(
          Parser::FindVariableWithName("Rocket/BodyTube/Length").value().value);
  lateral_area +=
      std::stof(Parser::FindVariableWithName("Rocket/NoseCone/Diameter")
                    .value()
                    .value) *
      std::stof(Parser::FindVariableWithName("Rocket/NoseCone/Length")
                    .value()
                    .value) /
      2.0f; // Approximation for nose cone

  FlightAnalysis flight_analysis = GetRocketStatistics();
  float mass_initial = flight_analysis.mass;
  float cg = flight_analysis.cg;
  float cp = flight_analysis.cp;
  float stability = flight_analysis.stability;
  float fin_area = GetFinArea();

  float body_radius =
      std::stof(Parser::FindVariableWithName("Rocket/BodyTube/Diameter")
                    .value()
                    .value) /
      2.0f;
  float inertia_tensor_pitch_yaw =
      (1.0f / 12.0f) * mass_initial * length_total * length_total +
      (1.0f / 4.0f) * mass_initial * body_radius * body_radius;

  float inertia_tensor_roll = 0.5f * mass_initial * body_radius * body_radius;

  // Find dry mass and mass w propellant
  float dry_mass = std::stof(
      Parser::FindVariableWithName("Rocket/Motor/DryMass").value().value);
  float mass_with_propellant = std::stof(
      Parser::FindVariableWithName("Rocket/Motor/MassWithFuel").value().value);
  float mass = mass_initial;
  for (float t = settings.time_step; t <= settings.total_time;
       t += settings.time_step) {
    SimPoint new_point;

    // Thrust Force Calculation
    float thrust_force = 0.0f;
    if (t <= burn_time) {
      if (thrust_curve.empty()) {
        thrust_force =
            std::stof(Parser::FindVariableWithName("Rocket/Motor/TotalImpulse")
                          .value()
                          .value) /
            burn_time;
      } else {
        for (size_t i = 0; i < thrust_curve.size() - 1; ++i) {
          if (t >= thrust_curve[i].first && t <= thrust_curve[i + 1].first) {
            float time_diff = thrust_curve[i + 1].first - thrust_curve[i].first;
            float force_diff =
                thrust_curve[i + 1].second - thrust_curve[i].second;
            float time_ratio = (t - thrust_curve[i].first) / time_diff;
            thrust_force = thrust_curve[i].second + time_ratio * force_diff;
            break;
          }
        }
      }
      mass = mass_initial - (mass_with_propellant - dry_mass) * (t / burn_time);
    }

    float air_density = 1.225f;
    float drag_coefficient = 0.5f;
    float frontal_area =
        3.14159f * std::pow(std::stof(Parser::FindVariableWithName(
                                          "Rocket/BodyTube/Diameter")
                                          .value()
                                          .value) /
                                2,
                            2);

    float frontal_drag_force = 0.0f;
    float velocity = sim_data.empty() ? 0.0f : sim_data.back().velocity.y;
    if (velocity != 0) {
      frontal_drag_force = 0.5f * air_density * drag_coefficient *
                           frontal_area * velocity * velocity * velocity /
                           std::abs(velocity);
    }

    float gravity_force = -mass * 9.81f;
    float x_drag_force = 0.0f;
    velocity = sim_data.empty() ? 0.0f : sim_data.back().velocity.x;
    float drag_coefficient_x = 1.0f;
    float rel_wind_vel_x = velocity - settings.wind_speed.x;
    if (rel_wind_vel_x != 0) {
      x_drag_force = 0.5f * air_density * drag_coefficient_x * lateral_area *
                     rel_wind_vel_x * rel_wind_vel_x * rel_wind_vel_x /
                     std::abs(rel_wind_vel_x);
    }

    float z_drag_force = 0.0f;
    velocity = sim_data.empty() ? 0.0f : sim_data.back().velocity.z;
    float drag_coefficient_z = 1.0f;
    float rel_wind_vel_z = velocity - settings.wind_speed.z;
    if (rel_wind_vel_z != 0) {
      z_drag_force = 0.5f * air_density * drag_coefficient_z * lateral_area *
                     rel_wind_vel_z * rel_wind_vel_z * rel_wind_vel_z /
                     std::abs(rel_wind_vel_z);
    }

    if (settings.control_mechanism == ControlMechanism::kNone) {
      settings.pid_settings_x.kp = 0.0f;
      settings.pid_settings_x.ki = 0.0f;
      settings.pid_settings_x.kd = 0.0f;
      settings.pid_settings_z.kp = 0.0f;
      settings.pid_settings_z.ki = 0.0f;
      settings.pid_settings_z.kd = 0.0f;
      settings.pid_settings_roll.kp = 0.0f;
      settings.pid_settings_roll.ki = 0.0f;
      settings.pid_settings_roll.kd = 0.0f;
      settings.pid_settings_x.max_output = 0.0f;
      settings.pid_settings_x.min_output = 0.0f;
      settings.pid_settings_z.max_output = 0.0f;
      settings.pid_settings_z.min_output = 0.0f;
      settings.pid_settings_roll.max_output = 0.0f;
      settings.pid_settings_roll.min_output = 0.0f;
      settings.control_mechanism =
          ControlMechanism::kTVC; // Use the TVC's codepath without a PID.
    }
    if (settings.control_mechanism == ControlMechanism::kTVC) {
      if (rel_wind_vel_x != 0) {
        x_drag_force += 0.25f * air_density * drag_coefficient_x * fin_area *
                        rel_wind_vel_x * rel_wind_vel_x * rel_wind_vel_x /
                        std::abs(rel_wind_vel_x);
      }
      if (rel_wind_vel_z != 0) {
        z_drag_force += 0.25f * air_density * drag_coefficient_z * fin_area *
                        rel_wind_vel_z * rel_wind_vel_z * rel_wind_vel_z /
                        std::abs(rel_wind_vel_z);
      }
    }

    // Controllers (operate on previous state)
    float controller_x_force = 0.0f;
    float controller_z_force = 0.0f;
    switch (settings.control_mechanism) {
    case ControlMechanism::kTVC: {
      new_point.controller_output.x = pid_x.update(
          0.0f,
          quaternion_class.QuaternionToEuler(sim_data.back().orientation).pitch,
          settings.time_step);
      new_point.controller_output.y = pid_z.update(
          0.0f,
          quaternion_class.QuaternionToEuler(sim_data.back().orientation).yaw,
          settings.time_step);
      new_point.controller_output.roll = 0.0f;
      controller_x_force = sin(new_point.controller_output.x) * thrust_force;
      controller_z_force = sin(new_point.controller_output.y) *
                           cos(new_point.controller_output.x) * thrust_force;

      const Quaternion gimbal = quaternion_class.EulerToQuaternion(
          0.0f, -new_point.controller_output.x,
          -new_point.controller_output.y);
      const EulerAngles thrust_angles = quaternion_class.QuaternionToEuler(
          sim_data.back().orientation * gimbal);
      const float thrust_x = -std::sin(thrust_angles.pitch);
      const float thrust_y =
          std::cos(thrust_angles.pitch) * std::cos(thrust_angles.yaw);
      const float thrust_z =
          -std::cos(thrust_angles.pitch) * std::sin(thrust_angles.yaw);

      float acceleration_x = (thrust_force * thrust_x - x_drag_force) / mass;
      float acceleration_z = (thrust_force * thrust_z - z_drag_force) / mass;
      float acceleration_y =
          (thrust_force * thrust_y + gravity_force - frontal_drag_force) / mass;
      new_point.acceleration = {acceleration_x, acceleration_y, acceleration_z};
      new_point.velocity.x =
          sim_data.back().velocity.x + acceleration_x * settings.time_step;
      new_point.velocity.y =
          sim_data.back().velocity.y + acceleration_y * settings.time_step;
      new_point.velocity.z =
          sim_data.back().velocity.z + acceleration_z * settings.time_step;
      new_point.position.x = sim_data.back().position.x +
                             new_point.velocity.x * settings.time_step;
      new_point.position.y = sim_data.back().position.y +
                             new_point.velocity.y * settings.time_step;
      new_point.position.z = sim_data.back().position.z +
                             new_point.velocity.z * settings.time_step;

      float aero_moment_arm = cg - cp;
      float tvc_moment_arm = length_total - cg;

      float torque_x = (x_drag_force * aero_moment_arm) +
                       (controller_x_force * tvc_moment_arm);
      float torque_z = (z_drag_force * aero_moment_arm) +
                       (controller_z_force * tvc_moment_arm);

      float angular_accel_x = torque_x / inertia_tensor_pitch_yaw;
      float angular_accel_z = torque_z / inertia_tensor_pitch_yaw;
      new_point.angular_velocity.x = sim_data.back().angular_velocity.x +
                                     angular_accel_x * settings.time_step;
      new_point.angular_velocity.y = sim_data.back().angular_velocity.y;
      new_point.angular_velocity.z = sim_data.back().angular_velocity.z +
                                     angular_accel_z * settings.time_step;

      Quaternion delta_rotation = quaternion_class.EulerToQuaternion(
          0.0f, new_point.angular_velocity.x * settings.time_step,
          new_point.angular_velocity.z * settings.time_step);
      new_point.orientation = sim_data.back().orientation * delta_rotation;

      float norm = std::sqrt(new_point.orientation.w * new_point.orientation.w +
                             new_point.orientation.x * new_point.orientation.x +
                             new_point.orientation.y * new_point.orientation.y +
                             new_point.orientation.z * new_point.orientation.z);
      new_point.orientation = new_point.orientation / norm;
      break;
    }
    case ControlMechanism::kFinActuation: {
      const EulerAngles euler =
          quaternion_class.QuaternionToEuler(sim_data.back().orientation);

      const float v = sim_data.back().velocity.y;
      if (std::abs(v) > 1.0f) {
        const float v_sq = std::max(0.01f, std::min(std::abs(v * v), 1000000.0f));
        pid_x.setgains(settings.pid_settings_x.kp / v_sq,
                       settings.pid_settings_x.ki / v_sq,
                       settings.pid_settings_x.kd / v_sq);
        pid_z.setgains(settings.pid_settings_z.kp / v_sq,
                       settings.pid_settings_z.ki / v_sq,
                       settings.pid_settings_z.kd / v_sq);
        pid_roll.setgains(settings.pid_settings_roll.kp / v_sq,
                          settings.pid_settings_roll.ki / v_sq,
                          settings.pid_settings_roll.kd / v_sq);
      }

      new_point.controller_output.x =
          pid_x.update(0.0f, euler.pitch, settings.time_step);
      new_point.controller_output.y =
          pid_z.update(0.0f, euler.yaw, settings.time_step);
      new_point.controller_output.roll =
          pid_roll.update(0.0f, euler.roll, settings.time_step);

      float fin_12 =
          new_point.controller_output.x + new_point.controller_output.roll;
      float fin_3 =
          new_point.controller_output.y + new_point.controller_output.roll;
      float fin_6 =
          -new_point.controller_output.x + new_point.controller_output.roll;
      float fin_9 =
          -new_point.controller_output.y + new_point.controller_output.roll;

      const float max_defl = settings.pid_settings_x.max_output;
      const float min_defl = settings.pid_settings_x.min_output;
      fin_12 = std::clamp(fin_12, min_defl, max_defl);
      fin_3 = std::clamp(fin_3, min_defl, max_defl);
      fin_6 = std::clamp(fin_6, min_defl, max_defl);
      fin_9 = std::clamp(fin_9, min_defl, max_defl);

      if (rel_wind_vel_x != 0) {
        x_drag_force += 0.25f * air_density * drag_coefficient_x * fin_area *
                        rel_wind_vel_x * rel_wind_vel_x * rel_wind_vel_x /
                        std::abs(rel_wind_vel_x);
      }
      if (rel_wind_vel_z != 0) {
        z_drag_force += 0.25f * air_density * drag_coefficient_z * fin_area *
                        rel_wind_vel_z * rel_wind_vel_z * rel_wind_vel_z /
                        std::abs(rel_wind_vel_z);
      }

      const float axial_speed = sim_data.back().velocity.y;
      const float dynamic_pressure =
          0.5f * air_density * axial_speed * axial_speed;
      const float fin_area_each = fin_area / 4.0f;
      constexpr float kFinLiftSlope =
          2.0f * 3.14159f; // TODO: Move from thin aerofoil theory to barrowman
                           // some time in future.
      const float fin_force_per_rad =
          dynamic_pressure * fin_area_each * kFinLiftSlope;

      controller_x_force = fin_force_per_rad * (fin_12 - fin_6);
      controller_z_force = fin_force_per_rad * (fin_3 - fin_9);

      float roll_torque =
          fin_force_per_rad * body_radius * (fin_12 + fin_3 + fin_6 + fin_9);

      const float nose_x = -std::sin(euler.pitch);
      const float nose_y = std::cos(euler.pitch) * std::cos(euler.yaw);
      const float nose_z = -std::cos(euler.pitch) * std::sin(euler.yaw);

      float acceleration_x =
          (controller_x_force + thrust_force * nose_x - x_drag_force) / mass;
      float acceleration_z =
          (controller_z_force + thrust_force * nose_z - z_drag_force) / mass;
      float acceleration_y =
          (thrust_force * nose_y + gravity_force - frontal_drag_force) / mass;
      new_point.acceleration = {acceleration_x, acceleration_y, acceleration_z};
      new_point.velocity.x =
          sim_data.back().velocity.x + acceleration_x * settings.time_step;
      new_point.velocity.y =
          sim_data.back().velocity.y + acceleration_y * settings.time_step;
      new_point.velocity.z =
          sim_data.back().velocity.z + acceleration_z * settings.time_step;
      new_point.position.x = sim_data.back().position.x +
                             new_point.velocity.x * settings.time_step;
      new_point.position.y = sim_data.back().position.y +
                             new_point.velocity.y * settings.time_step;
      new_point.position.z = sim_data.back().position.z +
                             new_point.velocity.z * settings.time_step;

      float aero_moment_arm = cg - cp;
      float fin_moment_arm = length_total - cg;

      float torque_x = (x_drag_force * aero_moment_arm) +
                       (controller_x_force * fin_moment_arm);
      float torque_z = (z_drag_force * aero_moment_arm) +
                       (controller_z_force * fin_moment_arm);

      float angular_accel_x = torque_x / inertia_tensor_pitch_yaw;
      float angular_accel_z = torque_z / inertia_tensor_pitch_yaw;
      float angular_accel_roll = roll_torque / inertia_tensor_roll;

      new_point.angular_velocity.x = sim_data.back().angular_velocity.x +
                                     angular_accel_x * settings.time_step;
      new_point.angular_velocity.y = sim_data.back().angular_velocity.y +
                                     angular_accel_roll * settings.time_step;
      new_point.angular_velocity.z = sim_data.back().angular_velocity.z +
                                     angular_accel_z * settings.time_step;

      Quaternion delta_rotation = quaternion_class.EulerToQuaternion(
          new_point.angular_velocity.y * settings.time_step,
          new_point.angular_velocity.x * settings.time_step,
          new_point.angular_velocity.z * settings.time_step);
      new_point.orientation = sim_data.back().orientation * delta_rotation;

      float norm = std::sqrt(new_point.orientation.w * new_point.orientation.w +
                             new_point.orientation.x * new_point.orientation.x +
                             new_point.orientation.y * new_point.orientation.y +
                             new_point.orientation.z * new_point.orientation.z);
      new_point.orientation = new_point.orientation / norm;
      break;
    }
    default:
      new_point.controller_output.x = 0.0f;
      new_point.controller_output.y = 0.0f;
      break;
    }
    sim_data.push_back(new_point);
  }
  return sim_data;
}
