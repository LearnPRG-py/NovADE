#ifndef FLIGHT_ANALYSIS_H_
#define FLIGHT_ANALYSIS_H_

struct Point2D {
  float x;
  float y;
};

struct MassProperties {
  float mass;
  float cg;
};

struct FlightAnalysis {
  float mass;
  float cg;
  float cp;
  float stability;
};

struct SolidProperties {
  float volume;
  float mass;
  float cg;
};

struct ShapeProperties {
  float volume;
  float mass;
  float cg;
  float height;
};

struct FinProperties {
  float area;
  float volume;
  Point2D cg;
  float mass;
};

float GetFinArea();
MassProperties FindMassProperties();
float FindCenterOfPressure();
FlightAnalysis GetRocketStatistics();

#endif // FLIGHT_ANALYSIS_H_
