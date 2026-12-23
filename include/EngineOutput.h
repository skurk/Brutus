#pragma once

#include "Update.h"
#include "Transmission.h"

namespace Brutus
{
	struct EngineOutput
	{
		std::function<void(Transmission)> send;
		std::function<void(Update)> update;
	};
}

