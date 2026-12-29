#pragma once

#include "ModemSettings.h"
#include "Activity.h"

namespace Brutus
{
	struct Update
	{
		Activity activity;
		std::string station;
		int hz{};
		std::optional<int> sent = 0;
		std::optional<int> received = 0;
		std::optional<Speed> speed = Speed::fast;
		int bandwidth{};
		std::string locator{};
	};
}
