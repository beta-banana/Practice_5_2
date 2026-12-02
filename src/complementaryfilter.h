#pragma once
class ComplementaryFilter {
public:
    explicit ComplementaryFilter(double alpha = .98) : alpha_(alpha) {}
    double update(double gyroRate, double accelAngle, double dt);
private:
    double alpha_, angle_ = 0;
};
