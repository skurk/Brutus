#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

#include "ModemSettings.h"
#include "DataBitsLookup.h"
#include "Channel.h"

namespace Brutus
{
	struct Receiver::State
	{
		std::array<Channel, 4> channels{
			Channel(Speed::fast),
			Channel(Speed::normal),
			Channel(Speed::dx),
			Channel(Speed::deep)
		};
	};

	Receiver::Receiver() : state_(std::make_unique<State>())
	{
	}

	Receiver::~Receiver() = default;

	void Receiver::feed(std::span<const std::int16_t> input, const Callback &emitFrame)
	{
		for (auto &channel : state_->channels)
		{
			channel.feed(input, emitFrame);
		}
	}
}
