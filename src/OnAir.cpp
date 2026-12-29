#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

#include "SimulationStatus.h"
#include "OnAir.h"
#include "CarrierSense.h"
#include "Exchange.h"
#include "SearchAndPounceEngine.h"
#include "Frame.h"
#include "FindNextFrequency.h"
#include "Invitation.h"
#include "Misc.h"

namespace Brutus
{
	struct OnAirSession::State
	{
		struct Occupied
		{
			int hz;
			double at;
		};

		struct Own
		{
			Transmission tx;
		};

		SimulationSettings settings;
		std::mt19937 rng;
		CarrierSense sense;
		std::unique_ptr<CQEngine> cq;
		std::vector<std::unique_ptr<SearchAndPounceEngine>> ours;
		std::vector<Invitation> invitations;
		std::vector<Occupied> occupied;
		std::vector<Own> own;
		BandEnergy band;
		OnAirStep result;
		double now{};
		bool started{};
		int lastDx{1500};
		std::uint16_t selfId;

		unsigned seed()
		{
			return static_cast<unsigned>(rng());
		}

		State(SimulationSettings s, unsigned initial) : settings(std::move(s)), rng(initial)
		{
			if (!validCallsign(settings.callsign))
			{
				throw std::invalid_argument("Invalid live callsign");
			}

			selfId = std::uint16_t(Misc::stationId(settings.callsign));

			if (!settings.searchAndPounce)
			{
				cq = std::make_unique<CQEngine>(settings.callsign, settings.speed, 1500, output(), seed());
				cq->options(settings.capacity, settings.retries, settings.preference, [this](int width)
				{
					return FindNextFrequency::CQ(band, rng, lastDx, width, settings.speed);
				}, {}, 0, 0, settings.simultaneous, settings.workDupes);
				cq->setLocator(ownLocator());
				cq->setSense(&sense);
			}
		}

		std::optional<int> ownLocator() const
		{
			return settings.useLocators ? Misc::encodeLocator(settings.locator) : std::nullopt;
		}

		EngineOutput output()
		{
			return
			{
				[this](Transmission tx)
				{
					tx.start = std::max(now, tx.start);
					own.push_back({tx});
					result.transmissions.push_back(tx);
					++result.display.sent;
				},
				[this](Update u)
				{
					auto &d = result.display;
					if (u.activity == Activity::complete)
					{
						++d.confirmed;
					}
					if (u.activity == Activity::missed)
					{
						++d.missed;
					}
					if (u.activity == Activity::ended)
					{
						++d.unconfirmed;
					}
					if (u.activity == Activity::batch)
					{
						++d.batches;
					}
					d.updates.push_back(std::move(u));
				}
			};
		}

		int choose(int avoid, int low, int high, Speed speed)
		{
			std::vector<int> busy{avoid};

			for(const auto &o:occupied)
			{
				busy.push_back(o.hz);
			}

			for(const auto &i:invitations)
			{
				busy.push_back(i.hz);
			}

			for(const auto &c:ours)
			{
				if(!c->finished())
				{
					busy.push_back(c->carrierHz());
				}
			}
			return FindNextFrequency::SP(band, rng, low, high, speed, busy);
		}

		bool ownEcho(const Frame &f) const
		{
			const double end = f.endSeconds;
			const double start = end - frameSeconds(f.speed, f.airZeroPayloadBits());
			const double tolerance = .05;
	
			return std::any_of(own.begin(), own.end(), [&](const Own &o)
			{
				return start < o.tx.end() - tolerance && end > o.tx.start + tolerance;
			});
		}
	
		void invite(const Frame &f)
		{
			const auto p = f.packet.payload;
			const auto kind = f.kind();
	
			if (kind == FrameType::cq)
			{
				const auto name = f.callsign();
				const auto id = std::uint16_t(Misc::stationId(name));
	
				if (id == selfId)
				{
					return;
				}
	
				const auto it = std::find_if(invitations.begin(), invitations.end(), [=](const Invitation &i)
				{
					return i.id == id;
				});
	
				std::string resolved = it != invitations.end() ? it->name : name;
	
				Invitation item{std::move(resolved), id, f.carrierHz, f.snr, int((p >> 5) & 3), f.speed, now, Misc::cqWidth(p), f.locator ? Misc::decodeLocator(*f.locator) : std::string{}};
				if (it == invitations.end())
				{
					invitations.push_back(std::move(item));
				}
				else
				{
					*it = std::move(item);
				}
			}
		}
	
		void hear(const Frame &f)
		{
			result.display.frames.push_back(f);
			++result.display.decoded;
	
			if (f.kind() == FrameType::call)
			{
				++result.display.calls;
			}
	
			occupied.push_back({f.carrierHz, now});
	
			if (settings.searchAndPounce)
			{
				invite(f);
			}
	
			if (cq)
			{
				cq->hear(f);
			}
	
			for (auto &c : ours)
			{
				c->hear(f);
			}
		}
	
		void enqueue(std::uint16_t id)
		{
			if (!settings.searchAndPounce)
			{
				return;
			}
	
			if (std::any_of(ours.begin(), ours.end(), [=](const auto &c) { return c->targetId() == id && !c->finished(); }))
			{
				return;
			}
	
			const auto it = std::find_if(invitations.begin(), invitations.end(), [=](const Invitation &i)
			{
				return i.id == id;
			});
	
			if (it == invitations.end())
			{
				return;
			}
	
			auto caller = std::make_unique<SearchAndPounceEngine>(settings.callsign, it->name, it->id, 0, output(), seed());
			caller->prime(it->hz, it->speed, it->batch);
			caller->setLocator(ownLocator());
			caller->options(settings.retries, [this](int avoid, int low, int high, Speed speed)
			{
				return choose(avoid, low, high, speed);
			});

			result.display.updates.push_back(
			{
				Activity::localQueued,
				it->name,
				it->hz,
				{},
				{},
				it->speed,
				0,
				it->locator
			});
			ours.push_back(std::move(caller));
		}
	
		OnAirStep advance(double time, std::span<const Frame> frames, std::span<const std::uint16_t> queued)
		{
			if (!std::isfinite(time) || (started && time < now))
			{
				throw std::invalid_argument("Live time must be finite and monotonic");
			}
	
			started = true;
			now = time;
			result.display.elapsed = now;
	
			for (const auto id : queued)
			{
				enqueue(id);
			}
	
			for (const auto &f : frames)
			{
				if (!ownEcho(f))
				{
					hear(f);
				}
			}
	
			if (cq)
			{
				cq->step(now);
			}
	
			for (auto &c : ours)
			{
				c->step(now);
			}
	
			std::erase_if(ours, [](const auto &c)
			{
				return c->finished();
			});
	
			std::erase_if(invitations, [&](const Invitation &i)
			{
				return now - i.heardAt > settings.invitationSeconds;
			});
	
			std::erase_if(occupied, [&](const Occupied &o)
			{
				return now - o.at > 20;
			});
	
			std::erase_if(own, [&](const Own &o)
			{
				return now - o.tx.end() > 30;
			});
	
			result.display.invitations = invitations;
	
			const auto live = std::find_if(own.begin(), own.end(), [&](const Own &o)
			{
				return o.tx.start <= now && o.tx.end() > now;
			});
	
			if (live != own.end())
			{
				result.display.ownHz = live->tx.hz;
				result.display.ownWidth = int(std::ceil((1 + rollOff) * sampleRate / symbolSamples(live->tx.speed)));
			}
	
			auto &d = result.display;
			OnAirStep step
			{
				d,
				std::move(result.transmissions)
			};
	
			d.frames.clear();
			d.updates.clear();
			d.ownHz = d.ownWidth = 0;
			result.transmissions.clear();
			return step;
		}
	};

	OnAirSession::OnAirSession(SimulationSettings settings, unsigned seed) : state_(std::make_unique<State>(std::move(settings), seed))
	{
	}

	OnAirSession::~OnAirSession() = default;

	void OnAirSession::setPreference(WorkPreference preference)
	{
		if(state_->cq)
		{
			state_->cq->setPreference(preference);
		}
	}

	void OnAirSession::observe(std::span<const std::int16_t> pcm)
	{
		state_->band.observe(pcm);
		state_->sense.feed(pcm);
	}

	OnAirStep OnAirSession::advance(double now, std::span<const Frame> frames, std::span<const std::uint16_t> queued)
	{
		return state_->advance(now, frames, queued);
	}
}
