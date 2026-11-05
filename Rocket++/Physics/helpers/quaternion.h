#ifndef PHYSICS_HELPERS_QUATERNION_H_
#define PHYSICS_HELPERS_QUATERNION_H_

#include <cmath>
#include <string>

struct EulerAngles {
  float roll;
  float pitch;
  float yaw;
};

struct Quaternion {
  float w;
  float x;
  float y;
  float z;

  operator std::string() const {
    return "Quaternion(" + std::to_string(w) + ", " + std::to_string(x) + ", " +
           std::to_string(y) + ", " + std::to_string(z) + ")";
  }

  // Trivial math operators
  Quaternion operator+(const Quaternion &other) const {
    return Quaternion{w + other.w, x + other.x, y + other.y, z + other.z};
  }
  Quaternion operator-(const Quaternion &other) const {
    return Quaternion{w - other.w, x - other.x, y - other.y, z - other.z};
  }
  Quaternion operator*(float scalar) const {
    return Quaternion{w * scalar, x * scalar, y * scalar, z * scalar};
  }
  Quaternion operator*(const Quaternion &other) const {
    return Quaternion{w * other.w - x * other.x - y * other.y - z * other.z,
                      w * other.x + x * other.w + y * other.z - z * other.y,
                      w * other.y - x * other.z + y * other.w + z * other.x,
                      w * other.z + x * other.y - y * other.x + z * other.w};
  }
  Quaternion operator/(float scalar) const {
    return Quaternion{w / scalar, x / scalar, y / scalar, z / scalar};
  }
  Quaternion operator/(const Quaternion &other) const {
    float norm_sq = other.w * other.w + other.x * other.x + other.y * other.y +
                    other.z * other.z;
    return (*this) * Quaternion{other.w / norm_sq, -other.x / norm_sq,
                                -other.y / norm_sq, -other.z / norm_sq};
  }

  // Math + Assignment operators
  Quaternion &operator+=(const Quaternion &other) {
    *this = (*this) + other;
    return *this;
  }
  Quaternion &operator-=(const Quaternion &other) {
    *this = (*this) - other;
    return *this;
  }
  Quaternion &operator*=(float scalar) {
    *this = (*this) * scalar;
    return *this;
  }
  Quaternion &operator*=(const Quaternion &other) {
    *this = (*this) * other;
    return *this;
  }
  Quaternion &operator/=(float scalar) {
    *this = (*this) / scalar;
    return *this;
  }
  Quaternion &operator/=(const Quaternion &other) {
    *this = (*this) / other;
    return *this;
  }

  // Euler angle conversions
  Quaternion FromAxisAngle(float half_angle, char axis) {
    Quaternion q{std::cos(half_angle), 0, 0, 0};
    float s = std::sin(half_angle);
    if (axis == 'x')
      q.x = s;
    if (axis == 'y')
      q.y = s;
    if (axis == 'z')
      q.z = s;
    return q;
  }

  Quaternion EulerToQuaternion(float roll, float pitch, float yaw) {
    Quaternion qz = FromAxisAngle(yaw / 2.0f, 'z');
    Quaternion qy = FromAxisAngle(pitch / 2.0f, 'y');
    Quaternion qx = FromAxisAngle(roll / 2.0f, 'x');
    return qz * qy * qx;
  }

  EulerAngles QuaternionToEuler(const Quaternion &q) {
    float roll = std::atan2(2.0f * (q.w * q.x + q.y * q.z),
                            1.0f - 2.0f * (q.x * q.x + q.y * q.y));

    float sin_pitch = 2.0f * (q.w * q.y - q.x * q.z);
    float pitch = std::abs(sin_pitch) >= 1.0f
                      ? std::copysign(M_PI / 2.0f, sin_pitch)
                      : std::asin(sin_pitch);

    float yaw = std::atan2(2.0f * (q.w * q.z + q.x * q.y),
                           1.0f - 2.0f * (q.y * q.y + q.z * q.z));

    return {roll, pitch, yaw};
  }
};

#endif // PHYSICS_HELPERS_QUATERNION_H_
