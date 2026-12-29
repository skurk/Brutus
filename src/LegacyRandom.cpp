#include "LegacyRandom.h"

namespace Brutus
{
	LegacyRandom::LegacyRandom(int seed)
	{
		const int subtraction = seed == std::numeric_limits<int>::min() ? std::numeric_limits<int>::max() : std::abs(seed);
		int mj = seedConstant - subtraction;
		seeds_[55] = mj;
		int mk = 1;
		int ii = 0;
		for (int i = 1; i < 55; ++i)
		{
			if ((ii += 21) >= 55)
			{
				ii -= 55;
			}
			seeds_[ii] = mk;
			mk = mj - mk;
			if (mk < 0)
			{
				mk += modulus;
			}
			mj = seeds_[ii];
		}
		for (int k = 1; k < 5; ++k)
		{
			for (int i = 1; i < 56; ++i)
			{
				seeds_[i] -= seeds_[1 + (i + 30) % 55];
				if (seeds_[i] < 0)
				{
					seeds_[i] += modulus;
				}
			}
		}
	}

	int LegacyRandom::next()
	{
		if (++inext_ >= 56)
		{
			inext_ = 1;
		}

		if (++inextp_ >= 56)
		{
			inextp_ = 1;
		}

		int value = seeds_[inext_] - seeds_[inextp_];

		if (value == modulus)
		{
			--value;
		}

		if (value < 0)
		{
			value += modulus;
		}

		seeds_[inext_] = value;
		return value;
	}
}

