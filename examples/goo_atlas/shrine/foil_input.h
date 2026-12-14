// Generated from goo_app/placement.
#pragma once
#include <math.h>
namespace foil_input
{
    struct Shelf
    {
        double x, y, height, advance;
    };
    inline double inside(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return ((x1 < x3) ? 0.0 : ((x1 < (x3 + x5)) ? ((x0 < x2) ? 0.0 : ((x0 < (x2 + x4)) ? 1.0 : 0.0)) : 0.0));
    }
    inline double arc(double x0, double x1, double x2, double x3, double x4, double x5, double x6)
    {
        return (
            (x4 < x5)
                ? 0.0
                : ((x4 < x6)
                       ? ((((x0 * x0) + (x1 * x1)) < (fmax(0.0, (x2 - x3)) * fmax(0.0, (x2 - x3)))) ? 0.0 : (((x2 * x2) < ((x0 * x0) + (x1 * x1))) ? 0.0 : 1.0))
                       : 0.0));
    }
    inline double before(double x0, double x1, double x2)
    {
        return ((x0 < ((x1 + x2) / 2.0)) ? 1.0 : 0.0);
    }
    inline double distance(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return ((10000.0 * fmax(((x3 + floor((x5 / 2.0))) - x1), (x1 - (x3 + floor((x5 / 2.0)))))) + fmax(0.0, fmax((x2 - x0), (x0 - (x2 + x4)))));
    }
    inline double thumbInset(double x0, double x1, double x2)
    {
        return ((x2 < 1.0) ? fmin(7.0, fmin(((x0 / 2.0) / 2.0), ((x1 * 7.0) / 20.0))) : 0.0);
    }
    inline double track(double x0, double x1, double x2, double x3, double x4)
    {
        return floor((((fmax(0.0, fmin(((x3 < 1.0) ? (x0 - x1) : (x2 - x0)), (x2 - x1))) * x4) + ((x2 - x1) / 2.0)) / ((0.0 < (x2 - x1)) ? (x2 - x1) : 1.0)));
    }
    inline double thumb(double x0, double x1, double x2, double x3, double x4)
    {
        return (x1 + (((x2 - x1) * ((x3 < 1.0) ? fmax(0.0, fmin(x0, x4)) : (x4 - fmax(0.0, fmin(x0, x4))))) / x4));
    }
    inline double adjust(double x0, double x1, double x2, double x3)
    {
        return fmax(0.0, fmin(((x0 < 4.0) ? ((x0 < 2.0) ? ((x0 < 1.0) ? ((x2 < 1.0) ? (x1 - 1.0) : (x1 + 1.0)) : ((x2 < 1.0) ? (x1 + 1.0) : (x1 - 1.0)))
                                                        : ((x0 < 3.0) ? (x1 + 1.0) : (x1 - 1.0)))
                                          : ((x0 < 6.0) ? ((x0 < 5.0) ? (x1 + fmax(1.0, floor((x3 / 10.0)))) : (x1 - fmax(1.0, floor((x3 / 10.0)))))
                                                        : ((x0 < 7.0) ? 0.0 : x3))),
                              x3));
    }
    inline double mask(double x0)
    {
        return ((96.0 < x0) ? fmin(448.0, (64.0 * floor(((ceil(x0) + 63.0) / 64.0)))) : x0);
    }
    inline Shelf shelf(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return {((x5 < (((x5 < (x0 + x3)) ? (x1 + x2) : x1) + x4)) ? 0.0 : ((x5 < (x0 + x3)) ? 0.0 : x0)),
                ((x5 < (((x5 < (x0 + x3)) ? (x1 + x2) : x1) + x4)) ? 0.0 : ((x5 < (x0 + x3)) ? (x1 + x2) : x1)),
                ((x5 < (((x5 < (x0 + x3)) ? (x1 + x2) : x1) + x4)) ? x4 : ((x5 < (x0 + x3)) ? x4 : fmax(x2, x4))),
                ((x5 < (((x5 < (x0 + x3)) ? (x1 + x2) : x1) + x4)) ? 1.0 : 0.0)};
    }
}
