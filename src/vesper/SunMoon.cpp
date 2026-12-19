// Sunrise, sunset and the moon: see SunMoon.h.
#include "SunMoon.h"

#include <math.h>
#include <stddef.h>

namespace vesper {

SunTimes sunTimesFor(long local_day, double lat, double lon) {
  SunTimes st;
  if (lat == 0 && lon == 0) return st;  // no location set
  const double D2R = 3.14159265358979 / 180;
  double n = (double)local_day + 2440588.0 - 2451545.0 + 0.0008;  // days since J2000 (noon)
  double jstar = n - lon / 360.0;
  double M = fmod(357.5291 + 0.98560028 * jstar, 360.0);
  double C = 1.9148 * sin(M * D2R) + 0.02 * sin(2 * M * D2R) + 0.0003 * sin(3 * M * D2R);
  double lam = fmod(M + C + 180 + 102.9372, 360.0);
  double jtransit = 2451545.0 + jstar + 0.0053 * sin(M * D2R) - 0.0069 * sin(2 * lam * D2R);
  double sind = sin(lam * D2R) * sin(23.4397 * D2R), cosd = cos(asin(sind));
  double cosw = (sin(-0.833 * D2R) - sin(lat * D2R) * sind) / (cos(lat * D2R) * cosd);
  if (cosw < -1) { st.kind = SunTimes::ALL_DAY; return st; }
  if (cosw > 1) { st.kind = SunTimes::ALL_NIGHT; return st; }
  double w = acos(cosw) / D2R;
  st.rise = (uint32_t)((jtransit - w / 360.0 - 2440587.5) * 86400.0);
  st.set = (uint32_t)((jtransit + w / 360.0 - 2440587.5) * 86400.0);
  st.kind = SunTimes::NORMAL;
  return st;
}

SunTimes SunToday::get(long day, double lat, double lon) {
  if (day != _day || lat != _lat || lon != _lon) {
    _day = day;
    _lat = lat;
    _lon = lon;
    _st = sunTimesFor(day, lat, lon);
  }
  return _st;
}

double moonAltDeg(double unix_s, double lat, double lon, double* elong) {
  const double D2R = 3.14159265358979 / 180;
  double d = unix_s / 86400.0 - 10957.5;  // days since J2000 (12:00 UTC, 2000-01-01)
  double L = fmod(218.316 + 13.176396 * d, 360.0), M = fmod(134.963 + 13.064993 * d, 360.0), F = fmod(93.272 + 13.229350 * d, 360.0);
  double Dm = fmod(297.850 + 12.190749 * d, 360.0), Ms = fmod(357.529 + 0.98560028 * d, 360.0);  // its elongation, the sun's anomaly
  // its main wobbles (equation of centre, evection, variation, annual): good to a few minutes at rise and set
  double lam = (L + 6.289 * sin(M * D2R) + 1.274 * sin((2 * Dm - M) * D2R) + 0.658 * sin(2 * Dm * D2R) + 0.214 * sin(2 * M * D2R)
                - 0.186 * sin(Ms * D2R) - 0.114 * sin(2 * F * D2R)) * D2R;
  double beta = (5.128 * sin(F * D2R) + 0.281 * sin((M + F) * D2R) + 0.278 * sin((M - F) * D2R) + 0.173 * sin((2 * Dm - F) * D2R)) * D2R;
  double eps = 23.4397 * D2R;
  double ra = atan2(sin(lam) * cos(eps) - tan(beta) * sin(eps), cos(lam));
  double dec = asin(sin(beta) * cos(eps) + cos(beta) * sin(eps) * sin(lam));
  double gmst = fmod(280.46061837 + 360.98564736629 * d, 360.0);
  double ha = (gmst + lon) * D2R - ra;
  if (elong) {  // the sun's longitude, for the phase
    double g = fmod(357.528 + 0.9856003 * d, 360.0) * D2R;
    double ls = fmod(280.460 + 0.9856474 * d, 360.0) + 1.915 * sin(g) + 0.020 * sin(2 * g);
    *elong = fmod(lam / D2R - ls + 720.0, 360.0);
  }
  return asin(sin(lat * D2R) * sin(dec) + cos(lat * D2R) * cos(dec) * cos(ha)) / D2R;
}

MoonNow MoonTracker::at(uint32_t now, double lat, double lon) {
  if (lat == 0 && lon == 0) return MoonNow();
  const double H0 = 0.13;  // its rise and set: the centre this high (parallax and refraction)
  if (!_at || now - _at > 600 || lat != _lat || lon != _lon) {  // every 10 min: where it rises and sets
    _at = now; _lat = lat; _lon = lon;
    double el;
    double alt = moonAltDeg(now, lat, lon, &el);
    _cached = MoonNow();
    _cached.known = true;
    _cached.lit = (1 - cos(el * 3.14159265358979 / 180)) / 2;
    _cached.waxing = el < 180;
    _cached.up = alt > H0;
    _rise = _set = 0;
    if (_cached.up) {  // when it rose (back up to 26 h) and when it sets (ahead), 10 min steps
      double prev = alt;
      for (int k = 1; k <= 156 && !_rise; k++) {
        double a = moonAltDeg(now - k * 600.0, lat, lon, NULL);
        if (a <= H0) _rise = now - k * 600 + (uint32_t)(600 * (H0 - a) / (prev - a));
        prev = a;
      }
      prev = alt;
      for (int k = 1; k <= 156 && !_set; k++) {
        double a = moonAltDeg(now + k * 600.0, lat, lon, NULL);
        if (a <= H0) _set = now + (k - 1) * 600 + (uint32_t)(600 * (prev - H0) / (prev - a));
        prev = a;
      }
    }
  }
  if (_cached.up) {
    if (_rise && _set && _set > _rise) _cached.f = (float)((double)(now - _rise) / (_set - _rise));
    else _cached.f = 0.5f;  // up all day (far north/south): the top of the arc
    if (_cached.f < 0) _cached.f = 0;
    if (_cached.f > 1) _cached.f = 1;
  }
  return _cached;
}

}  // namespace vesper
