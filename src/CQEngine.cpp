#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <unordered_map>
#include <unordered_set>

#include "Exchange.h"
#include "CarrierSense.h"
#include "CQEngine.h"
#include "SearchAndPounceEngine.h"
#include "Misc.h"

namespace Brutus
{
	struct CQEngine::State
	{
		struct Caller
		{
			std::uint32_t id;
			std::string name;
			int hz;
			int snr;
			int remoteSnr;
			std::optional<int> locator;
		};

		struct Attempt
		{
			int sends;
			int batch;
			Speed speed;
		};

		struct Candidate
		{
			Caller caller;
			int sends;
			std::optional<Speed> previous;
		};

		// Grace second after each CQ, the 0.25 s CALL margin and the 1 s margin after a 7-character CALL.
		static constexpr int maxCallsign = 19;
		static constexpr double graceSeconds = 1;
		static constexpr double activityGapSeconds = .5;
		static constexpr double shortWindowMarginSeconds = 1;

		std::string call;
		Speed speed;
		int hz;
		Speed cqSpeed;
		Speed roundSpeed;
		EngineOutput out;
		std::mt19937 rng;
		bool simultaneous = false;
		bool workDupes = false;
		bool listening = false;
		int capacity = 8;
		int retries = 3;
		int batch = 0;
		int batchSequence = 0;
		double next = 0;
		double windowStart = 0;
		double windowEnd = 0;
		double fullWindowEnd = 0;
		int announcedWidth = 0;
		double callStart = 0;
		double idle = 0;
		bool senseArmed = false;
		bool graceDone = false;
		bool extensionChecked = false;
		std::optional<int> locator;
		CarrierSense *sense = nullptr;
		WorkPreference preference = WorkPreference::random;
		std::function<int(int)> choose;
		std::function<double()> amp;
		std::vector<Caller> callers;
		std::unordered_map<std::uint32_t, Attempt> attempts;
		std::unordered_set<std::uint32_t> worked;
		std::unordered_map<std::uint32_t, Caller> awaiting73;
		std::vector<std::pair<double, Update>> later;

		State(std::string c,
			Speed s,
			int h,
			EngineOutput o,
			unsigned seed) :
		call(	std::move(c)),
			speed(s),
			hz(h),
			cqSpeed(s),
			roundSpeed(s),
			out(std::move(o)),
			rng(seed)
		{
		}

		std::uint16_t dxId() const
		{
			return static_cast<std::uint16_t>(Misc::stationId(call));
		}

		static std::string locatorText(std::optional<int> value)
		{
			return value ? Misc::decodeLocator(*value) : std::string{};
		}

		Speed reportSpeed(const Candidate &candidate,int loss = 0) const
		{
			const auto adaptive = Misc::replySpeed(candidate.caller.snr-loss, roundSpeed);
			return candidate.previous ? std::max(adaptive, static_cast<Speed>(std::min(int(Speed::deep), int(*candidate.previous)+1))) : adaptive;
		}

		void send(Packet packet, Speed at, int carrier, double start, double amplitude = 0.3)
		{
			out.send({packet, at, carrier, start, amplitude});
		}

		void invite(double start)
		{
			batch = (batch+1)&3;
			++batchSequence;
			roundSpeed = cqSpeed;
			const int demand = int(callers.size()) * Misc::callSpacing(roundSpeed) / Misc::callSpacing(Speed::fast);
			const int code = demand<2?0:demand<5?1:demand<9?2:3;
			const int width = Misc::widths[code];
			announcedWidth = width;
			const auto [low, high]=Misc::cqCenterLimits(width);
			hz = std::clamp(choose ? choose(width) : hz, low, high);
			double cqStart = start;
			for (const auto &fragment : Misc::fragmentPackets(call))
			{
				send(fragment, roundSpeed, hz, cqStart, amp ? amp() : .3);
				cqStart += frameSeconds(roundSpeed, fragment.zeroPayloadBits) + Misc::guard;
			}
			const bool withLocator = locator && Misc::canCarryLocator(call);
			auto cq = Misc::cqPacket(call, batch, code);
			if (withLocator)
			{
				cq = Misc::withLocator(cq, *locator);
			}
			send(cq, roundSpeed, hz, cqStart, amp ? amp() : .3);

			later.emplace_back(cqStart, Update
			{
				Activity::ownCq,
				call,
				hz,
				{},
				{},
				roundSpeed,
				width,
				withLocator ? locatorText(locator) : std::string{}
			});

			callers.clear();
			listening = true;
			callStart = cqStart + frameSeconds(roundSpeed, cq.zeroPayloadBits) + Misc::guard;
			senseArmed = false;
			graceDone = false;
			extensionChecked = sense == nullptr;
			windowStart = callStart - .3;
			fullWindowEnd = callStart + callSequenceDuration(maxCallsign, withLocator) + Misc::slack;
			windowEnd = sense ? callStart + callSequenceDuration(7, withLocator) + shortWindowMarginSeconds : fullWindowEnd;
		}

		double callSequenceDuration(int length, bool withLocator) const
		{
			const int extra = withLocator ? locatorBits : 0;
			if (length <= 7) return frameSeconds(roundSpeed, Misc::callZeroBits(length) - extra);
			double duration = 0;
			for (int offset = 0; offset < length; offset += 7)
			{
				duration += frameSeconds(roundSpeed, Misc::callZeroBits(std::min(7, length - offset))) + Misc::guard;
			}
			return duration - Misc::guard + frameSeconds(roundSpeed, extendedCallZeroBits - extra);
		}

		void hear(const Frame &f)
		{
			if(!listening || f.endSeconds<windowStart || f.endSeconds>fullWindowEnd)
			{
				return;
			}

			if(std::abs(f.carrierHz-hz) > announcedWidth/2 + Misc::replyTolerance)
			{
				return;
			}

			const auto p = f.packet.payload;

			if(f.kind() == FrameType::rogerReport &&
				Misc::ackSignoff(p) &&
				f.speed == roundSpeed &&
				Misc::hash12(dxId()) == Misc::ackDx(p) &&
				Misc::ackBatch(p) == ((batch+3)&3))
			{
				const auto callerId = Misc::ackCaller(p);
				auto it = awaiting73.find(callerId);
				if(it != awaiting73.end() && std::abs(f.carrierHz-it->second.hz) <= Misc::replyTolerance)
				{
					const auto caller = it->second;
					awaiting73.erase(it);
					attempts.erase(callerId);
					Misc::notify(out,
					{
						Activity::resendConfirmed,
						caller.name,
						caller.hz
					});
				}
				return;
			}
			if(f.kind() != FrameType::call ||
				f.speed != roundSpeed ||
				int(p&3) != batch ||
				int((p>>2)&3) != Misc::dxHash(dxId()))
			{
				return;
			}

			if(locator && !f.locator)
			{
				return;
			}

			const auto name = f.callsign();
			const auto id = Misc::stationId(name);
			const auto attempt = attempts.find(id);
			const bool retry = attempt != attempts.end() && attempt->second.batch == batchSequence-1;

			if(!workDupes && worked.contains(id) && !retry)
			{
				return;
			}

			if(std::any_of(callers.begin(), callers.end(), [=](const Caller &c){return c.id == id;}))
			{
				return;
			}

			Caller c
			{
				id,
				name,
				f.carrierHz,
				f.snr,
				Misc::snr3(int((p>>4)&7)),
				f.locator
			};

			callers.push_back(c);
			Misc::notify(out,
			{
				Activity::queued,
				c.name,
				c.hz,
				{},
				{},
				roundSpeed,
				0,
				locatorText(c.locator)
			});
		}

		void finish(const Caller &c, int sends, double end, Speed at)
		{
			attempts[c.id] =
			{
				sends,
				batchSequence,
				at
			};

			Misc::notify(out,
			{
				Activity::report,
				c.name,
				c.hz,
				Misc::snr5(Misc::report5(c.snr)),
				c.remoteSnr,at,
				0,
				locatorText(c.locator)
			});

			if(sends == 1)
			{
				worked.insert(c.id);
			}

			later.emplace_back(end,Update
			{
				sends == 1 ? Activity::complete : Activity::reportResent,
				c.name,
				c.hz,
				Misc::snr5(Misc::report5(c.snr)),
				c.remoteSnr,at,
				0,
				locatorText(c.locator)
			});

			if(sends>1)
			{
				awaiting73[c.id] = c;
			}
		}

		void sendReports(double start)
		{
			if(preference == WorkPreference::random)
			{
				std::shuffle(callers.begin(), callers.end(), rng);
			}
			else
			{
				std::stable_sort(callers.begin(), callers.end(), [&](const Caller &a, const Caller &b)
				{
					return preference == WorkPreference::weak ? a.snr < b.snr : a.snr > b.snr;
				});
			}

			std::vector<Candidate> chosen;
			for(const auto &c:callers)
			{
				const auto it = attempts.find(c.id);
				const bool retry = it != attempts.end() && it->second.batch == batchSequence-1;
				if(retry && it->second.sends>retries)
				{
					continue;
				}
				chosen.push_back(
				{
					c,
					retry ? it->second.sends+1 : 1,
					retry ? std::optional { it->second.speed }:std::nullopt
				});

				if(int(chosen.size()) >= std::min(capacity,Misc::maxCallers))
				{
					break;
				}
			}

			for(const auto &entry:chosen)
			{
				if(entry.sends>1)
				{
					awaiting73.erase(entry.caller.id);
				}
			}
			closeConfirmations();

			double offset = 0;
			std::unordered_set<std::uint32_t> used;

			for(std::size_t first=0; first<chosen.size(); ++first)
			{
				if(used.contains(chosen[first].caller.id))
				{
					continue;
				}
				std::vector<std::size_t> group{first};
				used.insert(chosen[first].caller.id);
				double longest = 0;
				const auto &a = chosen[first].caller;

				if(!simultaneous && chosen[first].sends == 1 && a.snr >= -8 && a.remoteSnr >= -8)
				{
					const Candidate *partner = nullptr;
					int gap = 121;

					for(const auto &entry:chosen)
					{
						const auto &b = entry.caller;
						const int distance = std::abs(a.hz-b.hz);
						if(entry.sends==1 && !used.contains(b.id) && b.snr>=-8 && b.remoteSnr>=-8 && distance<gap)
						{
							partner = &entry;
							gap = distance;
						}
					}

					if(partner)
					{
						const auto &b = partner->caller;
						used.insert(b.id);

						const auto at = Misc::replySpeed(std::min(a.snr, b.snr), roundSpeed);
						const auto p = Misc::field(Misc::hash12(a.id), 33) |
										Misc::field(Misc::report5(a.snr), 28) |
										Misc::field(Misc::hash12(b.id), 16) |
										Misc::field(Misc::report5(b.snr), 11) |
										Misc::field(Misc::hash4(dxId()), 7) |
										Misc::field(batch, 5);
						send(
						{
							MessageType::rogerReport,p,pairZeroBits},
							at,
							(a.hz+b.hz)/2,
							start+offset,
							amp ? amp() : .3
						);

						offset += frameSeconds(at, pairZeroBits);

						finish(a, 1, start+offset, at);
						finish(b, 1, start+offset, at);
						continue;
					}
				}

				if(simultaneous)
				{
					std::vector<std::size_t> neighbours(chosen.size());
					for(std::size_t i=0; i<chosen.size(); ++i)
					{
						neighbours[i] = i;
					}

					std::stable_sort(neighbours.begin(), neighbours.end(), [&](auto x, auto y)
					{
						return std::abs(chosen[x].caller.hz-a.hz) < std::abs(chosen[y].caller.hz-a.hz);
					});

					for(auto i:neighbours)
					{
						if(used.contains(chosen[i].caller.id))
						{
							continue;
						}
						std::vector<std::size_t> prospective = group;
						prospective.push_back(i);

						int loHz = chosen[i].caller.hz;
						int hiHz = loHz;

						for(auto g:prospective)
						{
							loHz = std::min(loHz,chosen[g].caller.hz);
							hiHz = std::max(hiHz,chosen[g].caller.hz);
						}

						if(hiHz-loHz>Misc::simultaneousSpan)
						{
							continue;
						}

						const int loss = int(std::ceil(20*std::log10(prospective.size())));
						int spacing = Misc::replyTolerance + 10;

						for(auto g:prospective)
						{
							spacing = std::max(spacing, std::max(Misc::replyTolerance, Misc::nominalWidth(reportSpeed(chosen[g], loss)))+10);
						}

						if(std::any_of(prospective.begin(), prospective.end(),[&](auto a)
						{
							return std::any_of(prospective.begin(),prospective.end(),[&](auto b)
							{
								return a!=b&&std::abs(chosen[a].caller.hz-chosen[b].caller.hz)<spacing;
							});
						}))
						{
							continue;
						}

						group.push_back(i);
						used.insert(chosen[i].caller.id);
					}
				}

				const int loss = int(std::ceil(20*std::log10(group.size())));
				const double level = (amp ? amp() : .3)/group.size();

				for(auto index:group)
				{
					const auto &entry = chosen[index];
					const auto &c = entry.caller;
					const bool retry = entry.sends > 1;
					const auto at = reportSpeed(entry, loss);
					const auto report = Misc::reportPacket(c.id, dxId(), c.snr, batch, retry);
					send(report, at, c.hz, start+offset, level);
					const double duration = frameSeconds(at, report.zeroPayloadBits);
					longest = std::max(longest, duration);
					finish(c, entry.sends, start+offset+duration, at);
				}
				offset += longest;
			}
			later.emplace_back(start+offset, Update{Activity::batch, call});
			invite(start+offset);
		}

		void closeConfirmations()
		{
			for(const auto &[id,c]:awaiting73)
			{
				Misc::notify(
					out,
					{
						Activity::ended,
						c.name,
						c.hz
					}
				);
			}
			awaiting73.clear();
		}

		void step(double now)
		{
			if(!listening && now >= next)
			{
				invite(now);
			}

			for(auto it=later.begin(); it != later.end();)
			{
				if(it->first <= now)
				{
					Misc::notify(out, it->second);
					it = later.erase(it);
				}
				else
				{
					++it;
				}
			}

			if(!listening)
			{
				return;
			}

			if(sense && !graceDone && !senseArmed && now >= callStart)
			{
				sense->arm();
				senseArmed = true;
			}

			if(senseArmed && !graceDone)
			{
				if(const auto busy = sense->judge(graceSeconds))
				{
					graceDone = true;
					if(*busy || !callers.empty())
					{
						cqSpeed = speed;
					}
					else
					{
						cqSpeed = static_cast<Speed>(std::min(int(Speed::deep), int(roundSpeed)+1));
						closeConfirmations();
						callers.clear();
						listening = false;
						invite(now);
						return;
					}
				}
			}

			if(sense && !extensionChecked && now >= windowEnd)
			{
				extensionChecked = true;
				if(!sense->quietFor(activityGapSeconds))
				{
					windowEnd = fullWindowEnd;
				}
			}

			if(now < windowEnd + Misc::latency)
			{
				return;
			}

			if(callers.empty())
			{
				closeConfirmations();
				listening = false;
				next = now+idle;
				return;
			}

			sendReports(now);
		}
	};

	CQEngine::CQEngine(std::string call,
			Speed speed,
			int hz,
			EngineOutput out,
			unsigned seed) :
	state_(std::make_unique<State>(std::move(call),
			speed,
			hz,
			std::move(out),
			seed))
	{
	}

	CQEngine::~CQEngine() = default;

	void CQEngine::options(int capacity,
				int retryCount,
				WorkPreference preference,
				std::function<int(int)> chooseHz,
				std::function<double()> amplitude,
				double startAt,
				double idleGap,
				bool simultaneous,
				bool workDupes)
	{
		state_->capacity = std::clamp(capacity, 1, Misc::maxCallers);
		state_->retries = std::clamp(retryCount, 0, 10);
		state_->preference = preference;
		state_->choose = std::move(chooseHz);
		state_->amp = std::move(amplitude);
		state_->next = startAt;
		state_->idle = idleGap;
		state_->simultaneous = simultaneous;
		state_->workDupes = workDupes;
	}

	void CQEngine::setPreference(WorkPreference preference)
	{
		state_->preference = preference;
	}

	void CQEngine::setLocator(std::optional<int> locator)
	{
		state_->locator = locator;
	}

	void CQEngine::setSense(CarrierSense *sense)
	{
		state_->sense = sense;
	}

	void CQEngine::hear(const Frame &f)
	{
		state_->hear(f);
	}

	void CQEngine::step(double now)
	{
		state_->step(now);
	}
}

