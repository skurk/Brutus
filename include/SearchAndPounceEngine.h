#pragma once

namespace Brutus
{
	using CallFrequency = std::function<int(int avoid, int low, int high, Speed speed)>;

	class SearchAndPounceEngine {
    	public:
    		SearchAndPounceEngine(std::string call, std::string dx, std::uint16_t dxId, int hz, EngineOutput output, unsigned seed);
    		~SearchAndPounceEngine();
    		SearchAndPounceEngine(const SearchAndPounceEngine&) = delete;
    		SearchAndPounceEngine &operator = (const SearchAndPounceEngine &) = delete;
            void options(int retries, CallFrequency chooseHz = {}, std::function<double()> amplitude = {}, bool simulateMissedReport = false);
            void setLocator(std::optional<int> locator);
            void prime(int hz, Speed speed, int batch);
    		void hear(const Frame &frame);
    		void step(double now);
    		[[nodiscard]] bool finished() const;
    		[[nodiscard]] int carrierHz() const;
    		[[nodiscard]] std::uint16_t targetId() const;
    	private:
    		struct State;
	    	std::unique_ptr<State> state_;
	};
}

