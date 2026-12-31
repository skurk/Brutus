#pragma once

#include <optional>

#include "Frame.h"

namespace Brutus
{
	class Receiver
	{
		public:
			explicit Receiver(std::optional<Speed> onlySpeed = std::nullopt);
			~Receiver();
			Receiver(const Receiver &) = delete;
			Receiver &operator=(const Receiver&) = delete;
			void feed(std::span<const std::int16_t> input, const std::function<void(const Frame &)> &onFrame);
		private:
			struct State;
			std::unique_ptr<State> state_;
	};
}

