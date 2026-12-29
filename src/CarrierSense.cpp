#include <algorithm>
#include <cmath>
#include <numbers>

#include "CarrierSense.h"
#include "ModemSettings.h"

namespace Brutus
{
	constexpr int blockSamples = sampleRate / 5;
	constexpr int lowHz = 400, highHz = 2900, stepHz = 50;
	constexpr double medianThreshold = 16;

	const std::vector<double> &coefficients()
	{
		static const auto result = []
		{
			std::vector<double> values;
			for (int hz = lowHz; hz <= highHz; hz += stepHz)
			{
				values.push_back(2 * std::cos(2 * std::numbers::pi * hz / sampleRate));
			}
			return values;
		}();
		return result;
	}

	bool occupied(const std::vector<double> &block)
	{
		const auto &w = coefficients();
		std::vector<double> power(w.size());
		for (std::size_t bin = 0; bin < w.size(); ++bin)
		{
			double s1 = 0, s2 = 0;
			for (const double x : block)
			{
				const double s0 = x + w[bin] * s1 - s2;
				s2 = s1;
				s1 = s0;
			}
			power[bin] = s1 * s1 + s2 * s2 - w[bin] * s1 * s2;
		}
		std::sort(power.begin(), power.end());
		return power.back() > medianThreshold * power[power.size() / 2];
	}

	void CarrierSense::feed(std::span<const std::int16_t> pcm)
	{
		if (block_.capacity() < blockSamples) block_.reserve(blockSamples);
		for (const auto sample : pcm)
		{
			block_.push_back(sample / 32768.0);
			++samples_;
			if (block_.size() < blockSamples) continue;
			if (armedAt_ >= 0 && occupied(block_)) busy_.push_back({samples_ - blockSamples, samples_});
			block_.clear();
		}
	}

	void CarrierSense::arm()
	{
		armedAt_ = samples_;
		busy_.clear();
	}

	std::optional<bool> CarrierSense::judge(double seconds) const
	{
		if (armedAt_ < 0) return std::nullopt;
		const auto until = armedAt_ + static_cast<std::int64_t>(seconds * sampleRate);
		if (samples_ < until) return std::nullopt;
		return std::any_of(busy_.begin(), busy_.end(), [&](const Busy &b) { return b.end > armedAt_ && b.start < until; });
	}

	bool CarrierSense::quietFor(double seconds) const
	{
		if (armedAt_ < 0) return false;
		const auto lastBusy = busy_.empty() ? armedAt_ : busy_.back().end;
		return samples_ - lastBusy >= static_cast<std::int64_t>(seconds * sampleRate);
	}
}

