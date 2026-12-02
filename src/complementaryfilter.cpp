#include "complementaryfilter.h"
double ComplementaryFilter::update(double gyroRate, double accelAngle, double dt) {
    const double gyroAngle = angle_ + gyroRate * dt;
    angle_ = alpha_ * gyroAngle + (1.0 - alpha_) * accelAngle;
    return angle_;
}
