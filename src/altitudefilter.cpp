#include "altitudefilter.h"
double AltitudeFilter::update(double measurement) {
    estimate_ = alpha_ * measurement + (1.0 - alpha_) * estimate_;
    return estimate_;
}
