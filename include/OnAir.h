#pragma once

#include "SimulatorSettings.h"
#include "CQEngine.h"

namespace Brutus
{
	struct OnAirStep
	{
		SimulationStatus display;
		std::vector<Transmission> transmissions;
	};
	
	class OnAirSession
	{
		public:
			explicit OnAirSession(SimulationSettings settings, unsigned seed);
			~OnAirSession();
			OnAirSession(const OnAirSession&) = delete;
			OnAirSession &operator=(const OnAirSession &) = delete;
			void setPreference(WorkPreference preference);
			void observe(std::span<const std::int16_t> pcm);
			OnAirStep advance(double now, std::span<const Frame> frames, std::span<const std::uint16_t> queued = {});
		private:
			struct State;
			std::unique_ptr<State> state_;
	};
}

