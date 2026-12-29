#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <tuple>

#include "Bandwidth.h"
#include "Exchange.h"
#include "FindNextFrequency.h"
#include "Misc.h"
#include "Speed.h"

namespace Brutus
{
	int FindNextFrequency::CQ(const BandEnergy &band,
				std::mt19937 &rng,
				int &previous,
				int width,
				Speed speed)
	{
		const auto [lo,hi] = Misc::cqCenterLimits(width);
		const int half = 50*(1+int(((1+rollOff)*sampleRate/symbolSamples(speed))/100));
		std::vector<std::pair<double,int>> candidates;
	
		for(int hz=(lo+49)/50*50; hz<=hi; hz+=50)
		{
			if(std::abs(hz-previous) >= 200)
			{
				candidates.emplace_back(band.peak(hz, half), hz);
			}
		}
	
		if(candidates.empty())
		{
			return previous = std::clamp(1500, lo, hi);
		}
	
		std::stable_sort(candidates.begin(), candidates.end());
		return previous = candidates[rng()%std::min(candidates.size(), std::size_t(5))].second;
	}
	
	int FindNextFrequency::SP(const BandEnergy &band,
				std::mt19937 &rng,
				int low,
				int high,
				Speed speed,
				std::span<const int> busy)
	{
		const int half = (int(std::ceil((1+rollOff)*sampleRate/symbolSamples(speed)))+1)/2;
		const int spacing = Misc::callSpacing(speed);
		std::vector<std::tuple<int,double,int>> candidates;
	
		for(int hz=(low+49)/50*50; hz<=high; hz+=50)
		{
			int crowding = 0;
			for(int active:busy)
			{
				crowding = std::max(crowding, spacing-std::abs(active-hz));
			}
			candidates.emplace_back(crowding, band.peak(hz, half), hz);
		}
	
		if(candidates.empty())
		{
			return (low+high)/2;
		}
		std::stable_sort(candidates.begin(), candidates.end());
		std::size_t choices = 1;
	
		while(choices<std::min(candidates.size(), std::size_t(4)) &&
			  std::get<0>(candidates[choices]) == std::get<0>(candidates.front()))
		{
			++choices;
		}
	
		return std::get<2>(candidates[rng()%choices]);
	}
}
