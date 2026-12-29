#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Brutus
{
	class CarrierSense
	{
		public:
			void feed(std::span<const std::int16_t> pcm);
			void arm();
			[[nodiscard]] std::optional<bool> judge(double seconds) const;
			[[nodiscard]] bool quietFor(double seconds) const;

		private:
			struct Busy
			{
				std::int64_t start;
				std::int64_t end;
			};

			std::vector<double> block_;
			std::vector<Busy> busy_;
			std::int64_t samples_ = 0;
			std::int64_t armedAt_ = -1;
	};
}
