/*
#pragma once

#include <functional>
#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <unordered_map>
#include <unordered_set>

#include "Speed.h"

namespace Brutus
{
	std::uint32_t stationId(std::string_view callsign);
	int cqWidth(std::uint64_t payload);
	std::pair<int,int> cqCenterLimits(int width);
	std::pair<int,int> cqBounds(int center,int width);
	int callSpacing(Speed speed);
	using CallFrequency = std::function<int(int avoid, int low, int high, Speed speed)>;
}
*/

