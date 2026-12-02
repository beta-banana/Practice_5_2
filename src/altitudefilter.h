#pragma once
class AltitudeFilter {
public:
    explicit AltitudeFilter(double alpha = 0.2) : alpha_(alpha) {}
    double update(double measurement);
    void setAlpha(double alpha) { alpha_ = alpha; }
private:
    double alpha_;
    double estimate_ = 0;
};
