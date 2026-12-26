#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

#include "ModemSettings.h"
#include "DataBitsLookup.h"
#include "Channel.h"
#include "Misc.h"

namespace Brutus
{
	const auto weights = []
	{
		std::array<std::array<Complex, preambleLength>, 16 * subBins> result{};
		for (int b = 0; b < 16; ++b)
		{
			for (int o = 0; o < subBins; ++o)
			{
				for (int k = 0; k < preambleLength; ++k)
				{
					result[b * subBins + o][k] = double(preamble[k]) * std::polar(1.0, -2 * pi * (b + (double(o) / subBins - 0.5)) * (5.0 / 16) * k);
				}
			}
		}
	    return result;
	}();


    const auto rxPulse = detail::pulse(rxSps);

    std::optional<std::string> assembleCallsign(const Frame &main, const std::vector<Frame> &fragments)
    {
        std::uint32_t id = 0;
        int nameLength = 0;
        if (main.kind() == FrameType::cq)
        {
            const auto slot = main.packet.payload >> 7;
            const auto value = slot - 114415582592ULL;
            id = static_cast<std::uint32_t>(value >> 5);
            nameLength = int(value & 31);
        }
        else if (main.kind() == FrameType::call)
        {
            id = static_cast<std::uint32_t>((main.packet.payload >> 13) & 0xfffffff);
            nameLength = int((main.packet.payload >> 8) & 31);
        }
        if (nameLength < 8 || nameLength > 19) return std::nullopt;
        const int parts = (nameLength + 6) / 7;
        const int tag = int(id & 31);
        const std::array<int,3> subtypes{6,7,0};
        const double mainStart = main.endSeconds - frameSeconds(main.speed, main.packet.zeroPayloadBits);
        std::vector<Frame> ordered = fragments;
        std::sort(ordered.begin(), ordered.end(), [](const Frame &a, const Frame &b) { return a.endSeconds < b.endSeconds; });
        for (std::size_t first = 0; first < ordered.size(); ++first)
        {
            std::string name;
            const Frame *previous = nullptr;
            bool good = true;
            for (int part = 0; part < parts; ++part)
            {
                const auto it = std::find_if(ordered.begin() + static_cast<std::ptrdiff_t>(first), ordered.end(), [&](const Frame &f)
                {
                    const auto p = f.packet.payload;
                    if (f.kind() != FrameType::fragment || f.speed != main.speed || int((p >> 3) & 31) != tag || int(p & 7) != subtypes[part] || std::abs(f.carrierHz - main.carrierHz) > 75 || f.endSeconds >= mainStart) return false;
                    if (previous)
                    {
                        const double start = f.endSeconds - frameSeconds(f.speed, f.packet.zeroPayloadBits);
                        return start >= previous->endSeconds - .05 && start <= previous->endSeconds + 2.0;
                    }
                    return true;
                });
                if (it == ordered.end()) { good = false; break; }
                const int chars = (45 - it->packet.zeroPayloadBits - 8 == 6) ? 1 :
                                  (45 - it->packet.zeroPayloadBits - 8 == 11) ? 2 :
                                  (45 - it->packet.zeroPayloadBits - 8 == 16) ? 3 :
                                  (45 - it->packet.zeroPayloadBits - 8 == 21) ? 4 :
                                  (45 - it->packet.zeroPayloadBits - 8 == 27) ? 5 :
                                  (45 - it->packet.zeroPayloadBits - 8 == 32) ? 6 :
                                  (45 - it->packet.zeroPayloadBits - 8 == 37) ? 7 : 0;
                auto segment = decodeCallsign(it->packet.payload >> 8, chars);
                if (chars == 0 || name.size() + segment.size() > 19) { good = false; break; }
                name += segment;
                previous = &*it;
            }
            if (good && int(name.size()) == nameLength && Misc::stationId(name) == id) return name;
        }
        return std::nullopt;
    }

    Complex matched(std::span<const Complex> mixed, int center, int start)
    {
        const auto half = static_cast<int>(rxPulse.size()) / 2;
        Complex sum{};
        for (int i = std::max(start, center - half); i < std::min(int(mixed.size()), center + half + 1); ++i)
        {
            sum += mixed[i] * rxPulse[i - center + half];
        }
        return sum;
    }


	void Channel::store(Peak peak)
	{
		const auto same = std::find_if(pending_.begin(), pending_.end(), [&](Peak p)
		{
			return std::abs(p.start - peak.start) <= sps_ && std::abs(p.hz - peak.hz) <= binHz_;
		});

		if (same != pending_.end())
		{
			if (peak.score > same->score)
			{
				const int nextZeroPayloadBits = same->nextZeroPayloadBits;
				*same = peak;
				same->nextZeroPayloadBits = nextZeroPayloadBits;
			}
		}
		else if (pending_.size() < 96)
		{
			pending_.push_back(peak);
		}
		else
		{
			const auto weakest = std::min_element(pending_.begin(), pending_.end(), [](Peak a, Peak b)
			{
				return a.score < b.score;
			});
			if (weakest->score < peak.score)
			{
				*weakest = peak;
			}
		}
	}

	void Channel::search()
	{
		if (samples_ < sps_)
		{
			return;
		}

		std::fill(fft_.begin(), fft_.end(), Complex{});

		for (int i = 0; i < sps_; ++i)
		{
			fft_[reverse_[i]] = sample(samples_ - sps_ + i);
		}

		for (int length = 2; length <= fftSize_; length <<= 1)
		{
			const int half = length / 2, stride = fftSize_ / length;
			for (int start = 0; start < fftSize_; start += length)
			{
				for (int k = 0; k < half; ++k)
				{
					const int a = start + k, b = a + half;
					const auto first = fft_[a], second = fft_[b] * twiddles_[k * stride];
					fft_[a] = first + second; fft_[b] = first - second;
				}
			}
		}

		const int row = int(row_ % history);
		const int current = int(row_ % 3);
		const int prev = (current + 2) % 3;
		const int older = (current + 1) % 3;

		for (int b=0; b < bins_; ++b)
		{
			rows_[b * history + row] = fft_[binLo_ + b];
		}

		++row_;

		const Clock start = samples_ - preambleLength * sps_;

		if (start < 0)
		{
			return;
		}
		std::array<int, preambleLength> sequence{};

		for (int k=0; k < preambleLength; ++k)
		{
			sequence[k] = (row + history - (preambleLength - 1 - k) * oversample) % history;
		}

		for (int b=0; b < bins_; ++b)
		{
			std::array<Complex, preambleLength> train{};
			double energy = 0;
			double best = 0;
			int bestOffset = 0;

			for (int k=0; k < preambleLength; ++k)
			{
				train[k] = rows_[b * history + sequence[k]];
				energy += std::norm(train[k]);
			}

			if (energy > 0)
			{
				for (int o=0; o < subBins; ++o)
				{
					Complex dot{};
					const auto &w = weights[((b + binLo_) & 15) * subBins + o];

					for (int k=0; k < preambleLength; ++k)
					{
						dot += train[k] * w[k];
					}

					const double score = std::norm(dot) / energy;
					if (score > best)
					{
						best = score;
						bestOffset = o;
					}
				}
			}

			scores_[current][b] = best;
			offsets_[current][b] = bestOffset;
		}

		if (start < hop_)
		{
			return;
		}

		for (int b=0; b < bins_; ++b)
		{
			const double score = scores_[prev][b];
			if (score < threshold ||
				score <= scores_[current][b] ||
				score < scores_[older][b] ||
				(b > 0 && score < scores_[prev][b-1]) ||
				(b + 1 < bins_ && score <= scores_[prev][b+1]))
			{
				continue;
			}

			const double hz = (binLo_ + b + (double(offsets_[prev][b])/subBins-0.5)) * binHz_;
			if (hz >= 300 && hz <= 3100)
			{
				store({start - hop_, hz, score});
			}
		}
	}

	std::optional<Frame> Channel::decode(Peak peak, int zeroPayloadBits)
	{
		const int n = transmittedBits(zeroPayloadBits);
		const int frameSymbolCount = dataSymbols(zeroPayloadBits);
		const int decimation = sps_ / rxSps;
		const Clock origin = std::max<Clock>(0, peak.start - 2 * hop_);
		const int blocks = int((peak.start + frameSamples(speed_, zeroPayloadBits) + 2 * hop_ - origin) / decimation);
		std::vector<Complex> mixed(blocks);
		int mixedCount = 0;
		Complex osc{1};
		const Complex step = std::polar(1.0, -2 * pi * peak.hz / sampleRate);

		const auto mixThrough = [&](int limit)
		{
			for (; mixedCount < limit; ++mixedCount)
			{
				const Clock begin = origin + Clock(mixedCount) * decimation;
				for (int j=0; j < decimation; ++j)
				{
					mixed[mixedCount] += osc * double(sample(begin + j));
					osc *= step;
				}
			}
			return std::span<const Complex>(mixed.data(), mixedCount);
		};

		const int approx = int((peak.start - origin) / decimation);
		const auto beginning = mixThrough(std::min(blocks, approx + (preambleLength + 5) * rxSps));
		double best = 0;
		double phaseStep = 0;
		int start = approx;

		for (int at=std::max(0, approx - rxSps / 2); at <= approx + rxSps / 2; at += 2)
		{
			Complex first{}, last{};
			std::array<Complex, preambleLength> train{};
			for (int k=0; k < preambleLength; ++k)
			{
				train[k] = matched(beginning, at + k * rxSps + rxSps / 2, at) * double(preamble[k]);
				(k < preambleLength / 2 ? first : last) += train[k];
			}
			const double phase = std::arg(last * std::conj(first)) / (preambleLength / 2);
			const auto rotate = std::polar(1.0, -phase);
			Complex sum{}, rotation{1};
			double energy = 0;

			for (auto x : train)
			{
				sum += x * rotation;
				energy += std::norm(x);
				rotation *= rotate;
			}

			const double score = std::norm(sum) / std::max(energy, 1.0);
			if (score > best)
			{
				best = score;
				start = at;
				phaseStep = phase;
			}
		}

		if (best < threshold)
		{
			return std::nullopt;
		}

		const int end = start + frameSymbolCount * rxSps;
		const auto data = mixThrough(std::min(blocks, end));
		const auto phaseCorrection = std::polar(1.0, -phaseStep);
		Complex correction{1}, reference{};
		std::array<Complex, symbols> signal{};

		for (int k=0; k < frameSymbolCount; ++k)
		{
			signal[k] = matched(data, start + k * rxSps + rxSps / 2, start) * correction;
			correction *= phaseCorrection;
			if (k < preambleLength)
			{
				reference += signal[k] * double(preamble[k]);
			}
		}

		reference /= preambleLength;
		double noise = 0;

		for (int k=0; k < preambleLength; ++k)
		{
			noise += std::norm(signal[k] * double(preamble[k]) - reference);
		}

		noise = std::max(1.0, noise / (preambleLength - 2));
		std::array<Complex, pilotCount> channel{}, smoothed{};
		for (int p=0; p < pilotCount; ++p)
		{
			channel[p] = signal[preambleLength + (p + 1) * n / pilotCount + p] * double(pilots[p]);
		}
		for (int p=0; p < pilotCount; ++p)
		{
			auto sum = 2.0 * channel[p];
			int count = 2;
			if (p > 0) { sum += channel[p-1]; ++count; }
			if (p + 1 < pilotCount) { sum += channel[p+1]; ++count; }
			smoothed[p] = sum / double(count);
		}
		auto packet = decodeSymbols(signal, smoothed, reference, noise, zeroPayloadBits);
		if (!packet) packet = decodeSymbols(signal, channel, reference, noise, zeroPayloadBits);
		if (!packet) return std::nullopt;

		const int decodedEnd = start + frameSymbolCount * rxSps;
		const double baud = double(sampleRate) / sps_;
		const double ratio = std::max(0.001, std::norm(reference) / noise - 1.0 / preambleLength);
		const Frame frame
		{
			*packet,
			speed_,
			int(std::nearbyint(peak.hz + phaseStep * baud / (2 * pi))),
			int(std::clamp(std::nearbyint(10 * std::log10(ratio * baud / 2500)), -63.0, 63.0)),
			double(origin + Clock(decodedEnd) * decimation) / sampleRate, zeroPayloadBits
		};
		const auto kind = frame.kind();

		if (kind == FrameType::unknown || ((kind == FrameType::call && frame.zeroPayloadBits != 4) && !validCallsign(frame.callsign())) || (kind == FrameType::id && !validCallsign(frame.callsign())))
		{
			return std::nullopt;
		}

		return frame;
	}

	void Channel::decodeReady(const Callback &emitFrame)
	{
		std::sort(pending_.begin(), pending_.end(), [](const Peak &a,const Peak &b)
		{
			return a.score>b.score;
		});

		for (std::size_t i=0; i < pending_.size();)
		{
			const int z = pending_[i].nextZeroPayloadBits;
			if (samples_ < pending_[i].start + frameSamples(speed_, z) + 2 * hop_)
			{
				++i;
				continue;
			}
			const Peak peak = pending_[i];
			auto frame = decode(peak, z);
			if (!frame)
			{
				if (z == 0) pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(i));
				else { pending_[i].nextZeroPayloadBits = z - 1; ++i; }
				continue;
			}
			pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(i));
			if (frame->kind() == FrameType::fragment)
			{
				recentFragments_.push_back(*frame);
				std::erase_if(recentFragments_, [&](const Frame &f) { return std::abs(frame->endSeconds - f.endSeconds) > 60; });
				continue;
			}
			if ((frame->kind() == FrameType::cq && frame->packet.zeroPayloadBits == 1 && (frame->packet.payload >> 7) >= Misc::callsignPeriod) || (frame->kind() == FrameType::call && frame->packet.zeroPayloadBits == 4))
			{
				const auto name = assembleCallsign(*frame, recentFragments_);
				if (!name) continue;
				frame->reconstructedCallsign = *name;
			}
			if ((frame->kind() == FrameType::call || frame->kind() == FrameType::cq) && !validCallsign(frame->callsign())) continue;

			std::erase_if(recent_, [&](const Frame &f)
			{
				return std::abs(frame->endSeconds - f.endSeconds) > 0.3;
			});

			if (std::any_of(recent_.begin(), recent_.end(), [&](const Frame &f)
			{
				return f.packet == frame->packet && std::abs(f.endSeconds-frame->endSeconds)<=.1;
			}))
			{
				continue;
			}
			recent_.push_back(*frame);
			emitFrame(*frame);
		}
	}

	Channel::Channel(Speed speed) :
				speed_(speed),
				sps_(symbolSamples(speed)),
				hop_(sps_ / oversample),
				length_(frameSamples(speed)),
				fftSize_(512 << static_cast<int>(speed)),
				binHz_(double(sampleRate) / fftSize_),
				binLo_(int(std::floor(300 / binHz_))),
				bins_(int(std::ceil(3100 / binHz_)) - binLo_ + 1),
				ring_(length_ + 8 * sps_),
				fft_(fftSize_),
				twiddles_(fftSize_ / 2),
				rows_(bins_ * history),
				reverse_(fftSize_)
	{
		for (int i=0; i < fftSize_ / 2; ++i)
		{
			twiddles_[i] = std::polar(1.0, -2 * pi * i / fftSize_);
		}

		for (int i=1; i < fftSize_; ++i)
		{
			reverse_[i] = (reverse_[i >> 1] >> 1) | ((i & 1) * (fftSize_ / 2));
		}

		for (auto &row : scores_)
		{
			row.resize(bins_);
		}

		for (auto &row : offsets_)
		{
			row.resize(bins_);
		}
	}

	void Channel::feed(std::span<const std::int16_t> input, const Callback &emitFrame)
	{
		for (auto pcm : input)
		{
			ring_[write_] = pcm;

			if (++write_ == int(ring_.size()))
			{
				write_ = 0;
			}

			++samples_;

			if (++sinceHop_ < hop_)
			{
				continue;
			}

			sinceHop_ = 0;
			search();
			decodeReady(emitFrame);
		}
	}

	std::optional<Packet> Channel::decodeSymbols(const std::array<Complex, symbols> &signal, const std::array<Complex, pilotCount> &channel, Complex reference, double noise, int zeroPayloadBits)
	{
		const int n = transmittedBits(zeroPayloadBits);
		const auto pilotAt = [n](int p) { return preambleLength + (p + 1) * n / pilotCount + p; };
		std::vector<double> soft(n);
		int bit = 0, pilot = 0;
		for (int k = preambleLength; k < dataSymbols(zeroPayloadBits); ++k)
		{
			if (pilot < pilotCount && k == pilotAt(pilot)) { ++pilot; continue; }
			const int a = pilot == 0 ? preambleLength - 1 : pilotAt(pilot - 1);
			const Complex left = pilot == 0 ? reference : channel[pilot - 1];
			const Complex estimate = left + (channel[pilot] - left) * (double(k - a) / (pilotAt(pilot) - a));
			soft[bit++] = std::clamp(4 * (signal[k] * std::conj(estimate)).real() / noise, -30.0, 30.0);
		}
		if (zeroPayloadBits == 0)
		{
			std::array<double, codedBits> full{};
			std::copy(soft.begin(), soft.end(), full.begin());
			return decodeAnyCodeword(full);
		}
		return decodeVariableCodeword(soft, zeroPayloadBits);
	}

	std::int16_t Channel::sample(Clock index)
	{
		return ring_[index % static_cast<Clock>(ring_.size())];
	}
}


