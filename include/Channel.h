#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

#include "ModemSettings.h"
#include "DataBitsLookup.h"

namespace Brutus
{
	using Complex = std::complex<double>;
	using Clock = std::int64_t;
	using Callback = std::function<void(const Frame&)>;

	const int subBins = 8;
	const int rxSps = 20;
	const double pi = std::numbers::pi;

	class Channel
	{
		public:
			explicit Channel(Speed speed);
			void feed(std::span<const std::int16_t> input, const Callback &emitFrame);

		private:
			int oversample = 4;
			int history = preambleLength * oversample;
			double threshold = 8.5;

			struct Peak
			{
				Clock start;
				double hz;
				double score;
				int nextZeroPayloadBits{maxZeroPayloadBits};
			};
	
			const Speed speed_;
			const int sps_;
			const int hop_;
			const int length_;
			const int fftSize_;
			const double binHz_;
			const int binLo_;
			const int bins_;
	
			std::vector<std::int16_t> ring_;
			std::vector<Complex> fft_;
			std::vector<Complex> twiddles_;
			std::vector<Complex> rows_;
			std::vector<int> reverse_;
			std::vector<Peak> pending_;
			std::vector<Frame> recent_;
			std::vector<Frame> recentFragments_;
	
			std::array<std::vector<double>, 3> scores_;
			std::array<std::vector<int>, 3> offsets_;
	
			Clock samples_ = 0;
			Clock row_ = 0;
	
			int write_ = 0;
			int sinceHop_ = 0;
	
			void store(Peak peak);
			void search();
			std::optional<Frame> decode(Peak peak, int zeroPayloadBits);
			void decodeReady(const Callback &emitFrame);

			std::optional<Packet> decodeSymbols(const std::array<Complex, symbols> &signal, const std::array<Complex, pilotCount> &channel, Complex reference, double noise, int zeroPayloadBits);

			std::int16_t sample(Clock index);


	};
}



