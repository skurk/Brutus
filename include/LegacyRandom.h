#pragma once

#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <set>

namespace Brutus
{
	class LegacyRandom
	{
		public:
			explicit LegacyRandom(int seed);
			int next();
		private:
			static constexpr int modulus = std::numeric_limits<int>::max();
			static constexpr int seedConstant = 161803398;
			std::array<int, 56> seeds_{};
			int inext_ = 0;
			int inextp_ = 21;
	};
}


