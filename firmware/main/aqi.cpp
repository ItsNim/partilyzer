#include "aqi.hpp"

#include <cmath>

namespace Aqi {

static int linear(float C, float Clow, float Chigh, int Ilow, int Ihigh)
{
    if (C < Clow)  C = Clow;
    if (C > Chigh) C = Chigh;
    float I = (static_cast<float>(Ihigh - Ilow) / (Chigh - Clow)) * (C - Clow) + Ilow;
    int Ir = static_cast<int>(lroundf(I));
    if (Ir < 0)   Ir = 0;
    if (Ir > 500) Ir = 500;
    return Ir;
}

int from_pm25(float c)
{
    if (c <=  12.0f) return linear(c,   0.0f,  12.0f,   0,  50);
    if (c <=  35.4f) return linear(c,  12.1f,  35.4f,  51, 100);
    if (c <=  55.4f) return linear(c,  35.5f,  55.4f, 101, 150);
    if (c <= 150.4f) return linear(c,  55.5f, 150.4f, 151, 200);
    if (c <= 250.4f) return linear(c, 150.5f, 250.4f, 201, 300);
    if (c <= 350.4f) return linear(c, 250.5f, 350.4f, 301, 400);
    if (c <= 500.4f) return linear(c, 350.5f, 500.4f, 401, 500);
    return 500;
}

int from_pm10(float c)
{
    if (c <=  54.0f) return linear(c,   0.0f,  54.0f,   0,  50);
    if (c <= 154.0f) return linear(c,  55.0f, 154.0f,  51, 100);
    if (c <= 254.0f) return linear(c, 155.0f, 254.0f, 101, 150);
    if (c <= 354.0f) return linear(c, 255.0f, 354.0f, 151, 200);
    if (c <= 424.0f) return linear(c, 355.0f, 424.0f, 201, 300);
    if (c <= 504.0f) return linear(c, 425.0f, 504.0f, 301, 400);
    if (c <= 604.0f) return linear(c, 505.0f, 604.0f, 401, 500);
    return 500;
}

const char *category(int aqi)
{
    if (aqi <=  50) return "Good";
    if (aqi <= 100) return "Moderate";
    if (aqi <= 150) return "Unhealthy for SG";
    if (aqi <= 200) return "Unhealthy";
    if (aqi <= 300) return "Very Unhealthy";
    return "Hazardous";
}

} // namespace Aqi
