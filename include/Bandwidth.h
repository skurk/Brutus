#pragma once

#include <span>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <tuple>

#include "Exchange.h"
#include "ModemSettings.h"

namespace Brutus
{
	class BandEnergy
	{
		private:
			static constexpr int low = 300, step = 50;
			std::array<double,57> bins_{};

		public:
			void observe(std::span<const std::int16_t> samples)
			{
				const auto count=std::min<std::size_t>(2400,samples.size());
				if (count<600)
				{
					return;
				}
				for (std::size_t bin=0;bin<bins_.size();++bin)
				{
					double s1=0,s2=0;
					const double w=2*std::cos(2*std::numbers::pi*(low+step*bin)/sampleRate);
					for (const auto sample:samples.last(count))
					{
						const double s0=sample/32768.+w*s1-s2; s2=s1; s1=s0;
					}
					bins_[bin]=std::max(bins_[bin]*.97,(s1*s1+s2*s2-w*s1*s2)/(count*double(count)));
				}
			}

			double peak(int hz,int half) const
			{
				double power=0;
				for (int x=hz-half;x<=hz+half;x+=step)
				{
					power=std::max(power,bins_[std::clamp((x-low)/step,0,int(bins_.size()-1))]);
				}
				return power;
			}
	};
}
