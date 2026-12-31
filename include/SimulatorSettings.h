#pragma once

#include <optional>
#include <string>

#include "Speed.h"
#include "WorkPreference.h"

namespace Brutus
{
	struct SimulationSettings
	{
		std::string callsign{"N0DX"};
		Speed speed{Speed::normal};
		int callers{40};
		int qrm{3};
		int qrn{5};
		int qsb{8};
		int bandwidth{2400};
		int capacity{20};
		int retries{3};
		bool searchAndPounce{};
		bool simultaneous{};
		bool workDupes{};
		WorkPreference preference{WorkPreference::random};
		int invitationSeconds{30};
		bool useLocators{};
		std::string locator;
		bool simulatedNoise{true};
		bool dynamicSpeed{true};
	};

	// Speed the receiver should listen on: nullopt decodes all speeds (dynamic speed), otherwise only the selected one.
	inline std::optional<Speed> listenSpeed(const SimulationSettings &settings)
	{
		return settings.dynamicSpeed ? std::nullopt : std::optional<Speed>{settings.speed};
	}
}

