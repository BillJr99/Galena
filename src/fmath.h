// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the few double-precision functions the orbit code needs (no C library on the radio)
#pragma once
#define M_PI_D 3.14159265358979323846
double m_sin(double x);
double m_cos(double x);
double m_sqrt(double x);
double m_atan2(double y, double x);
double m_asin(double x);
double m_fmod(double x, double y);
double m_cbrt(double x);
double m_fabs(double x);
