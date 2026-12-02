#include "kalmanfilter1d.h"
double KalmanFilter1D::update(double measurement, double dt) {
    if (dt <= 0) return estimate_;
    estimate_ += velocity_ * dt;
    covariance_ += processVar_;
    const double k = covariance_ / (covariance_ + measVar_);
    estimate_ += k * (measurement - estimate_);
    covariance_ *= 1.0 - k;
    velocity_ = k * (measurement - estimate_) / dt;
    return estimate_;
}
