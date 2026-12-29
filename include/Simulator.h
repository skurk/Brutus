#pragma once

#include "WorkPreference.h"
#include "SimulatorSettings.h"
#include "SimulationStatus.h"

namespace Brutus
{
	class Simulator
	{
		public:
			explicit Simulator(SimulationSettings settings, unsigned seed);
			~Simulator();
			Simulator(const Simulator&) = delete;
			Simulator &operator = (const Simulator &) = delete;
			void setPreference(WorkPreference preference);
			SimulationStatus advance(double seconds, std::span<const std::uint16_t> queue = {});
		private:
			struct State;
			std::unique_ptr<State> state_;
	};
}
