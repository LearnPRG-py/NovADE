#ifndef PHYSICS_HELPERS_PID_H_
#define PHYSICS_HELPERS_PID_H_

#include <algorithm>

struct PIDController {
  float kp;
  float ki;
  float kd;
  float max_output;
  float min_output;

  float integral = 0.0f;
  float previous_error = 0.0f;

  PIDController(float p = 0.0f, float i = 0.0f, float d = 0.0f,
                float max_out = 0.0f, float min_out = 0.0f)
      : kp(p), ki(i), kd(d), max_output(max_out), min_output(min_out),
        integral(0.0f), previous_error(0.0f) {}

  float update(float setpoint, float measured_value, float dt) {
    float error = setpoint - measured_value;
    integral += error * dt;
    float derivative = (error - previous_error) / dt;
    previous_error = error;

    float output = kp * error + ki * integral + kd * derivative;
    output = std::max(min_output, std::min(max_output, output));
    return output;
  }

  void setgains(float p, float i, float d) {
    kp = p;
    ki = i;
    kd = d;
  }
};

#endif // PHYSICS_HELPERS_PID_H_
