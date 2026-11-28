#include "../Physics/flight_analysis.h"
#include "../Physics/simulation.h"
#include "core_parser.h"
#include <fstream>
#include <iostream>
#include <sstream>

int main(int argc, char *argv[]) {
  if (Parser::Compile() != 0) {
    return 1;
  }
  auto stats = GetRocketStatistics();
  std::cout << "Total mass: " << stats.mass << "Kg " << std::endl;
  std::cout << "Center of gravity: " << stats.cg << "m (from top)" << std::endl;
  std::cout << "Center of pressure: " << stats.cp << "m (from top)"
            << std::endl;
  std::cout << "Stability: " << stats.stability << "cal" << std::endl;

  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "--no-sim") {
      return 0;
    }
  }
  SimSettings settings;
  // We expect the user to pass in arguments for each setting they plan to
  // change. If they don't, we use the defaults in SimSettings. Callers send
  // space separated values in this manner:
  // --total-time 30.0 --time-step 0.01 --wind-speed 0.0 5.0
  // --pid-x 0.5 0.05 0.1 0.13 -0.13 --pid-z 0.5 0.05 0.1 0.13 -0.13
  // --pid-roll 0.5 0.05 0.1 0.13 -0.13 --fin-control (or --tvc-control)
  for (int i = 1; i < argc; ++i) {
    // Args would follow the pattern of --arg-name arg-value, so we can check
    // for the arg-name and then read the next value as the arg-value.
    std::string arg = argv[i];
    if (arg == "--total-time" && i + 1 < argc) {
      float total_time = std::stof(argv[i + 1]);
      settings.total_time = total_time;
      i++;
    } else if (arg == "--time-step" && i + 1 < argc) {
      float time_step = std::stof(argv[i + 1]);
      settings.time_step = time_step;
      i++;
    } else if (arg == "--wind-speed" && i + 2 < argc) {
      settings.wind_speed = {std::stof(argv[i + 1]), std::stof(argv[i + 2])};
      i += 2;
    } else if (arg == "--pid-x" && i + 5 < argc) {
      settings.pid_settings_x = {std::stof(argv[i + 1]), std::stof(argv[i + 2]),
                                 std::stof(argv[i + 3]), std::stof(argv[i + 4]),
                                 std::stof(argv[i + 5])};
      i += 5;
    } else if (arg == "--pid-z" && i + 5 < argc) {
      settings.pid_settings_z = {std::stof(argv[i + 1]), std::stof(argv[i + 2]),
                                 std::stof(argv[i + 3]), std::stof(argv[i + 4]),
                                 std::stof(argv[i + 5])};
      i += 5;
    } else if (arg == "--pid-roll" && i + 5 < argc) {
      settings.pid_settings_roll = {
          std::stof(argv[i + 1]), std::stof(argv[i + 2]),
          std::stof(argv[i + 3]), std::stof(argv[i + 4]),
          std::stof(argv[i + 5])};
      i += 5;
    } else if (arg == "--fin-control") {
      settings.control_mechanism = ControlMechanism::kFinActuation;
    } else if (arg == "--tvc-control") {
      settings.control_mechanism = ControlMechanism::kTVC;
    }
  }
  // A non-positive time step would never reach total_time.
  if (!(settings.time_step > 0.0f) || !(settings.total_time > 0.0f)) {
    std::cerr << "--time-step and --total-time must be greater than 0"
              << std::endl;
    return 1;
  }
  SimData sim_data = run_full_sim(settings);

  std::ofstream csv_file("./sim_output.csv");
  if (!csv_file.is_open()) {
    std::cerr << "Failed to open sim_output.csv for writing" << std::endl;
    return 1;
  }

  csv_file << "time,"
           << "pos_x,pos_y,pos_z,"
           << "vel_x,vel_y,vel_z,"
           << "acc_x,acc_y,acc_z,"
           << "ctrl_x,ctrl_y,ctrl_roll,"
           << "orient_w,orient_x,orient_y,orient_z,"
           << "ang_vel_x,ang_vel_y,ang_vel_z\n";

  for (size_t i = 0; i < sim_data.size(); ++i) {
    const SimPoint &point = sim_data[i];
    csv_file << i * settings.time_step << ","
             << point.position.x << "," << point.position.y << ","
             << point.position.z << "," << point.velocity.x << ","
             << point.velocity.y << "," << point.velocity.z << ","
             << point.acceleration.x << "," << point.acceleration.y << ","
             << point.acceleration.z << "," << point.controller_output.x << ","
             << point.controller_output.y << "," << point.controller_output.roll
             << "," << point.orientation.w << "," << point.orientation.x << ","
             << point.orientation.y << "," << point.orientation.z << ","
             << point.angular_velocity.x << "," << point.angular_velocity.y
             << "," << point.angular_velocity.z << "\n";
  }

  csv_file.close();
  std::cout << "Wrote " << sim_data.size()
            << " sim points to sim_output.csv successfully!" << std::endl;

  return 0;
}
