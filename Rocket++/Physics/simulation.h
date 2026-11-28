#ifndef PHYSICS_SIMULATION_H_
#define PHYSICS_SIMULATION_H_

#include <vector>

#include "helpers/quaternion.h"

struct Vector3D {
  float x;
  float y;
  float z;
};

struct Vector2DCO {
  float x;
  float y;
  float roll;
};

struct Vector2D {
  float x;
  float z;
};

struct SimPoint {
  Vector3D position;
  Vector3D velocity;
  Vector3D acceleration;
  Vector2DCO controller_output;
  Quaternion orientation;
  Vector3D angular_velocity;
};

enum class ControlMechanism {
  kNone,
  kTVC,
  kFinActuation,
};

enum class TriggerMode {
  kAtApogee,
  kAtTime,
  kAtAltitudeUp,
  kAtAltitudeDown,
  kAtBurnout,
  kAtBurnStart
};

enum class ActionType {
  kNone,
  kDeployParachute,
  kSetFinOrientation,
  kSetTVCOrientation,
  kKillTvc,
  kAvionicsFailure
};

struct TriggerActions {
  TriggerMode mode;
  float trigger_value;
  ActionType action_type;
  float action_value;
};

struct PIDSettings {
  float kp = 0.5f;
  float ki = 0.05f;
  float kd = 0.1f;
  float max_output = 0.13f;
  float min_output = -0.13f;
};

struct SimSettings {
  float time_step = 0.01f;
  float total_time = 30.0f;
  Vector2D wind_speed = {0.0f, 0.0f};
  ControlMechanism control_mechanism = ControlMechanism::kNone;
  std::vector<TriggerActions> trigger_actions;
  PIDSettings pid_settings_x;
  PIDSettings pid_settings_z;
  PIDSettings pid_settings_roll;
};

typedef std::vector<SimPoint> SimData;
SimData run_full_sim(
    SimSettings &settings,
    const SimPoint &initial_conditions = {
        {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {1, 0, 0, 0}, {0, 0, 0}});

#endif // PHYSICS_SIMULATION_H_
