#pragma once
class KalmanFilter1D {
public:
    KalmanFilter1D(double processVar = .05, double measVar = .34)
        : processVar_(processVar), measVar_(measVar) {}
    double update(double measurement, double dt);
private:
    double estimate_ = 0, covariance_ = 1, velocity_ = 0;
    double processVar_, measVar_;
};
