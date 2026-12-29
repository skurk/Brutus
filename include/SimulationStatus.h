#pragma once

#include "Frame.h"
#include "Update.h"
#include "Invitation.h"

namespace Brutus
{
	struct SimulationStatus
	{
		std::vector<std::int16_t> pcm;
		std::vector<Frame> frames;
		std::vector<Update> updates;
		std::vector<Invitation> invitations;
		double elapsed{};
		int ownHz{};
		int ownWidth{};
		int sent{};
		int confirmed{};
		int calls{};
		int decoded{};
		int missed{};
		int unconfirmed{};
		int batches{};
	};
}

