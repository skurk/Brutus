#pragma once

#include "Speed.h"
#include "EngineOutput.h"
#include "WorkPreference.h"

namespace Brutus
{
	class CarrierSense;

	class CQEngine
	{
		public:
			CQEngine(std::string call, Speed speed, int hz, EngineOutput output, unsigned seed);
			~CQEngine();
			CQEngine(const CQEngine&) = delete;
			CQEngine &operator=(const CQEngine&) = delete;
			void options(int capacity,
						 int retries,
						 WorkPreference preference,
						 std::function<int(int)> chooseHz = {},
    					 std::function<double()> amplitude = {},
						 double startAt = 0,
						 double idleGap = 0,
						 bool simultaneous = false,
						 bool workDupes = false);
			void setPreference(WorkPreference preference);
			void setLocator(std::optional<int> locator);
			void setSense(CarrierSense *sense);
			void setDynamicSpeed(bool dynamic);
			void hear(const Frame &frame);
			void step(double now);
    	private:
			struct State;
				std::unique_ptr<State> state_;
	};
}

