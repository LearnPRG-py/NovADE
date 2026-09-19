#include "core_parser.h"
#include "../Physics/flight_analysis.h"
#include <iostream>
#include <fstream>
#include "../Physics/simulation.h"

int main() {
  if (Parser::Compile() != 0) {
    return 1;
  }
  auto stats = GetRocketStatistics();
  std::cout << "Total mass: " << stats.mass << "Kg " << std::endl;
  std::cout << "Center of gravity: " << stats.cg << "m (from top)" << std::endl;
  std::cout << "Center of pressure: " << stats.cp << "m (from top)" << std::endl;
  std::cout << "Stability: " << stats.stability << "cal" << std::endl;

  // Continue on to simulate the rocket
  SimSettings settings;
  settings.time_step = 0.01f;
  settings.total_time = 30.0f;
  settings.wind_speed = {5.0f, 5.0f};
  settings.control_mechanism = ControlMechanism::kTVC;

  SimData sim_data = run_full_sim(settings);

  std::ofstream csv_file("sim_output.csv");
  if (!csv_file.is_open()) {
    std::cerr << "Failed to open sim_output.csv for writing" << std::endl;
    return 1;
  }

  csv_file << "pos_x,pos_y,pos_z,"
           << "vel_x,vel_y,vel_z,"
           << "acc_x,acc_y,acc_z,"
           << "ctrl_x,ctrl_y,ctrl_roll,"
           << "orient_w,orient_x,orient_y,orient_z,"
           << "ang_vel_w,ang_vel_x,ang_vel_y,ang_vel_z\n";

  for (const SimPoint &point : sim_data) {
    csv_file << point.position.x << "," << point.position.y << "," << point.position.z << ","
             << point.velocity.x << "," << point.velocity.y << "," << point.velocity.z << ","
             << point.acceleration.x << "," << point.acceleration.y << "," << point.acceleration.z << ","
             << point.controller_output.x << "," << point.controller_output.y << "," << point.controller_output.roll << ","
             << point.orientation.w << "," << point.orientation.x << "," << point.orientation.y << "," << point.orientation.z << ","
             << point.angular_velocity.x << "," << point.angular_velocity.y << "," << point.angular_velocity.z << "," << point.angular_velocity.z
             << "\n";
  }

  csv_file.close();
  std::cout << "Wrote " << sim_data.size() << " sim points to sim_output.csv" << std::endl;

  return 0;
}
