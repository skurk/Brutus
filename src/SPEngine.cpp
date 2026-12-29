#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <unordered_map>
#include <unordered_set>

#include "Exchange.h"
#include "CQEngine.h"
#include "SearchAndPounceEngine.h"
#include "Misc.h"

namespace Brutus
{
	struct SearchAndPounceEngine::State
	{
		enum class Phase
		{
			waiting,
			called,
			awaitingCq,
			sending73,
			finished
		}
		phase = Phase::waiting;
		std::string call;
		std::string dx;
		std::uint16_t dxId;
		int hz;
		int previous = 0;
		int dxHz = 0;
		int dxBatch = 0;
		int sent = 0;
		int attempts = 0;
		int retries = 3;
		int received = 0;
		Speed speed = Speed::normal;
		Speed reportAt = Speed::normal;
		double deadline = 0;
		bool simulateMiss = false;
		EngineOutput out;
		std::mt19937 rng;
		CallFrequency choose;
		std::function<double()> amp;
		std::optional<int> locator;
		std::optional<int> dxLocator;

		State(std::string c,
				std::string d,
				std::uint16_t id,
				int h,
				EngineOutput o,
				unsigned seed)
			:	call(std::move(c)),
				dx(std::move(d)),
				dxId(id),
				hz(h),
				out(std::move(o)),
				rng(seed)
		{
		}

		double replyAt(double end)
		{
			return end+Misc::guard+std::uniform_real_distribution<>(0, .2)(rng);
		}

		static std::string locatorText(std::optional<int> value)
		{
			return value ? Misc::decodeLocator(*value) : std::string{};
		}

		void callNow(double end, int width)
		{
			if(attempts > retries)
			{
				phase = Phase::finished;
				Misc::notify(out,
				{
					Activity::ended,
					dx,
					dxHz
				});
				return;
			}
			++attempts;
			previous = attempts > 1 ? hz : 0;

			const auto [low, high] = Misc::cqBounds(dxHz, width);
			const int margin = (Misc::nominalWidth(speed)+1)/2;
			hz = std::clamp(choose ? choose(previous, low+margin, high-margin, speed) :
							hz, low+margin, high-margin);
			const int r = Misc::report3(received);
			sent = Misc::snr3(r);
			auto packet = Misc::callPacket(call, received, Misc::dxHash(dxId), dxBatch);
			if(locator && dxLocator && Misc::canCarryLocator(call))
			{
				packet = Misc::withLocator(packet, *locator);
			}
			double callStart = replyAt(end);
			for (const auto &fragment : Misc::fragmentPackets(call))
			{
				out.send({fragment, speed, hz, callStart, amp ? amp() : .3});
				callStart += frameSeconds(speed, fragment.zeroPayloadBits) + Misc::guard;
			}
			const double start = callStart;
			out.send(
			{
				packet,
				speed,
				hz,
				start,
				amp ? amp() : .3
			});

			phase = Phase::called;
			deadline = start + 3 * frameSeconds(speed, packet.zeroPayloadBits)
					+ Misc::maxCallers * frameSeconds(Speed::deep) + 5;

			Misc::notify(out,
			{
				Activity::armed,	
				dx,
				dxHz,
				{},
				{},
				speed
			});

			Misc::notify(out,
			{
				Activity::calling,
				dx,
				hz,
				{},
				{},
				speed,
				0,
				locatorText(dxLocator)
			});
		}

		bool ours(const Frame &f) const
		{
			return std::abs(f.carrierHz-hz) <= Misc::replyTolerance ||
				(previous>0&&std::abs(f.carrierHz-previous) <= Misc::replyTolerance);
		}

		void complete(bool acknowledged)
		{
			phase = Phase::finished;
			Misc::notify(out,
			{
				Activity::complete,
				dx,
				hz,
				sent,
				received,
				reportAt
			});

			if(acknowledged)
			{
				Misc::notify(out,
				{
					Activity::resendConfirmed,
					dx,
					hz,
					{},
					{},
					reportAt
				});
			}
		}

		void receive(int report, bool retry, Speed at)
		{
			if(simulateMiss && attempts <= retries)
			{
				simulateMiss = false;
				return;
			}
			received = report;
			reportAt = at;
			Misc::notify(out,
			{
				Activity::report,
				dx,
				hz,
				{},
				report,
				at
			});

			if(retry)
			{
				phase = Phase::awaitingCq;
				return;
			}

			complete(false);
		}

		void miss()
		{
			Misc::notify(out,
			{
				Activity::missed,
				dx,
				dxHz
			});

			phase = attempts > retries ? Phase::finished : Phase::waiting;

			if(phase == Phase::finished)
			{
				Misc::notify(out,
				{
					Activity::ended,
					dx,
					dxHz
				});
			}
		}

		void hear(const Frame &f)
		{
			if(phase == Phase::finished)
			{
				return;
			}

			const auto p = f.packet.payload;

			if(f.kind() == FrameType::cq && f.callsign() == dx)
			{
				if(phase == Phase::awaitingCq)
				{
					if(int((p>>5)&3) != ((dxBatch+1)&3))
					{
						complete(false);
						return;
					}
					const double start = f.endSeconds+Misc::guard;
					out.send(
					{
						Misc::ackPacket(
							Misc::stationId(call),
							dxId,
							dxBatch,
							true),
						f.speed,
						hz,
						start,
						amp ? amp() : .3
					});
					phase = Phase::sending73;
					deadline = start + frameSeconds(f.speed, ackZeroBits);
					Misc::notify(out,
					{
						Activity::confirming,
						dx,
						hz
					});
					return;
				}
				dxHz = f.carrierHz;
				speed = f.speed;
				dxBatch = int((p>>5)&3);
				received = f.snr;
				dxLocator = f.locator;

				if(phase == Phase::called)
				{
					miss();
				}

				if(phase == Phase::waiting)
				{
					callNow(f.endSeconds, Misc::cqWidth(p));
				}
			}
			else if(f.kind() == FrameType::report &&
					phase == Phase::called &&
					(f.speed <= speed || (attempts>1&&(p&1))) &&
					Misc::reportCaller(p) == Misc::hash12(Misc::stationId(call)) &&
					Misc::reportDx(p) == Misc::hash4(dxId) &&
					Misc::reportBatch(p) == dxBatch &&
					ours(f))
			{
				receive(Misc::reportSnr(p), (p&1) != 0, f.speed);
			}
			else if(f.kind() == FrameType::rogerReport &&
					phase == Phase::called &&
					f.packet.zeroPayloadBits == pairZeroBits && !(p&1) &&
					f.speed <= speed &&
					int((p>>7)&15) == Misc::hash4(dxId) &&
					int((p>>5)&3) == dxBatch &&
					ours(f))
			{
				for(int i=0; i<2; ++i)
				{
					if(int((p>>(i?16:33))&0xfff) == Misc::hash12(Misc::stationId(call)))
					{
						receive(Misc::snr5(int((p>>(i?11:28))&31)), (p&(2ULL<<i)) !=0, f.speed);
						break;
					}
				}
			}
		}

		void step(double now)
		{
			if(phase == Phase::called && now > deadline)
			{
				miss();
			}
			else if((phase == Phase::sending73 || phase == Phase::awaitingCq) && now >= deadline)
			{
				complete(phase == Phase::sending73);
			}
		}

		void prime(int carrier, Speed at, int batch)
		{
			dxHz = carrier;
			speed = at;
			dxBatch = batch&3;
		}
	};

	SearchAndPounceEngine::SearchAndPounceEngine(
				std::string call,
				std::string dx,
				std::uint16_t id,
				int hz,
				EngineOutput out,
				unsigned seed)
		: state_(
				std::make_unique<State>(std::move(call),
				std::move(dx),
				id,
				hz,
				std::move(out),seed)
			)
	{
	}

	SearchAndPounceEngine::~SearchAndPounceEngine( )= default;

	void SearchAndPounceEngine::options(
				int retryCount,
				CallFrequency chooseHz,
				std::function<double()> amplitude,
				bool simulateMissedReport)
	{
		state_->retries = std::clamp(retryCount, 0, 10);
		state_->choose = std::move(chooseHz);
		state_->amp = std::move(amplitude);
		state_->simulateMiss = simulateMissedReport;
	}

	void SearchAndPounceEngine::setLocator(std::optional<int> locator)
	{
		state_->locator = locator;
	}

	void SearchAndPounceEngine::prime(int hz, Speed speed, int batch)
	{
		state_->prime(hz, speed, batch);
	}

	void SearchAndPounceEngine::hear(const Frame &f)
	{
		state_->hear(f);
	}

	void SearchAndPounceEngine::step(double now)
	{
		state_->step(now);
	}

	bool SearchAndPounceEngine::finished() const
	{
		return state_->phase == State::Phase::finished;
	}

	int SearchAndPounceEngine::carrierHz() const
	{
		return state_->hz;
	}

	std::uint16_t SearchAndPounceEngine::targetId() const
	{
		return state_->dxId;
	}
}

