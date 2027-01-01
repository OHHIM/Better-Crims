// How far the picture's clock is ahead of the game's, in milliseconds, one frame further on. On: it makes up for what the slow motion
// takes away. Off: it goes a quarter slower than the game until it is back, without a jump that shows in water and grass.
#pragma once
#include <algorithm>
inline double clock_ahead(double ahead, double step, double scale, bool on) // step: seconds of the game, already slowed; scale: 1 is normal
{
    step = std::clamp(step, 0.0, 0.1) * 1000;
    return on ? ahead + step * (1 / std::clamp(scale, 0.05, 1.0) - 1) : std::max(0.0, ahead - step * 0.25);
}
