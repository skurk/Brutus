#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>

#include "FindNextFrequency.h"
#include "CarrierSense.h"
#include "CQEngine.h"
#include "SearchAndPounceEngine.h"
#include "Simulator.h"
#include "SimulatorSettings.h"
#include "Misc.h"

namespace Brutus
{
	struct Simulator::State
	{
		struct Signal
		{
			Transmission tx;
			std::int64_t first;
			std::vector<float> wave;
			bool local;
		};

		struct Burst
		{
			std::int64_t start;
			int length;
			double level;
		};

		struct Agent
		{
			std::string name;
			int hz;
			double snr;
			double fade;
			double period;
			double phase;
			double resume;
			std::unique_ptr<SearchAndPounceEngine> caller;
			std::unique_ptr<CQEngine> beacon;
			double receiveOffset{};
			double pathSnr(double at) const
			{
				return snr-fade/2*(1-std::cos(2*std::numbers::pi*at/period+phase));
			}
		};

		SimulationSettings settings;
		Receiver receiver;
		std::mt19937 rng, noiseRng{7};
		std::normal_distribution<> noise{0,.08};
		std::vector<Agent> agents;
		std::unique_ptr<CQEngine> dx;
		std::vector<std::unique_ptr<SearchAndPounceEngine>> ours;
		std::vector<Signal> active;
		std::vector<Burst> bursts;
		std::vector<Invitation> invitations;
		SimulationStatus result;
		BandEnergy band;
		CarrierSense sense;
		std::int64_t rendered{};
		double now{};
		int lastDx{};

		unsigned seed()
		{
			return static_cast<unsigned>(rng());
		}

		std::optional<int> ownLocator() const
		{
			return settings.useLocators ? Misc::encodeLocator(settings.locator) : std::nullopt;
		}

		double unit()
		{
			return std::generate_canonical<double, 53>(rng);
		}

		double level(const Agent &a) const
		{
			const double snr = a.pathSnr(now);
			return std::sqrt(2*.08*.08*(2500./6000.)*std::pow(10, snr/10));
		}

		explicit State(SimulationSettings s, unsigned initial) :
				settings(std::move(s)), rng(initial)
		{
			if (!validCallsign(settings.callsign))
			{
				throw std::invalid_argument("Invalid simulator callsign");
			}

			if (!settings.searchAndPounce)
			{
				dx = std::make_unique<CQEngine>(settings.callsign, settings.speed, 1500, output(true), seed());
				dx->options(settings.capacity,
						settings.retries,
						settings.preference,
						[this](int width)
						{
							return FindNextFrequency::CQ(band, rng, lastDx, width, settings.speed);
						},
						{},
						0,
						0,
						settings.simultaneous,
						settings.workDupes);
				dx->setLocator(ownLocator());
				dx->setSense(&sense);

				constexpr std::array<std::string_view, 12> names
				{
					"K1ABC",
					"W2XYZ",
					"N3QRS",
					"VE3DEF",
					"G4LMN",
					"DL5OPQ",
					"JA6RST",
					"F7UVW",
					"PA8XYZ",
					"OH9AAA",
					"SM0BBB",
					"I1CCC"
				};

				const int n = std::clamp(settings.callers, 1, 100);
				const int span = std::clamp(settings.bandwidth, 500, 2600);

				for (int i=0; i<n; ++i)
				{
					std::string name = i < int(names.size()) ? std::string(names[i]) :
						std::string{'W', char('0'+i%10), char('A'+i%26), char('A'+i*7%26), char('A'+i*11%26)};

					int hz = 400+int((i+.5)*span/n);

					if (std::abs(hz-1500) < 60)
					{
						hz += 120;
					}
					agents.push_back(
					{
						std::move(name),
						hz,
						-16+unit()*20,
						settings.simulatedNoise ? settings.qsb*(.4+unit()*.6) : 0,
						20+unit()*40,
						unit()*6.28,
						1+unit()*40,
						{},
						{},
						unit()*12-6
					});
				}
			}
			else
			{
				struct Beacon
				{
					const char* name;
					int hz;
					Speed speed;
					double offset;
					double repeat;
				};

				constexpr Beacon list[]
				{
					{
						"N0DEM",
						620,
						Speed::fast,
						0,
						9.7
					},
					{
						"K0TST",
						1510,
						Speed::normal,
						.4,
						12.4
					},
					{
						"W0SIM",
						2550,
						Speed::fast,
						.8,
						11.1
					},
					{
						"N0LAB",
						950,
						Speed::normal,
						.1,
						10.7
					},
					{
						"K0LAB",
						1220,
						Speed::fast,
						.6,
						11.8
					},
					{
						"W0LAB",
						1850,
						Speed::normal,
						1.1,
						13.5
					},
					{
						"N0RF",
						2210,
						Speed::fast,
						.3,
						10.2
					}
				};

				agents.reserve(std::size(list));

				for (const auto &b : list)
				{
					auto &a = agents.emplace_back(
						Agent
						{
							b.name,
							b.hz,
							-3-unit()*9,
							settings.simulatedNoise ? 3+unit()*4 : 0,
							20+unit()*40,
							unit()*6.28,
							0,
							{},
							{}
						}
					);

					a.beacon = std::make_unique<CQEngine>(a.name, b.speed, b.hz, output(false), seed());
					a.beacon->options(8, 3, WorkPreference::random, {}, [this, &a]
					{
						return level(a);
					},
					b.offset, b.repeat-2*frameSeconds(b.speed), false, false);
				}
			}
		}

		EngineOutput output(bool local)
		{
			return
			{
				[this, local](Transmission tx)
				{
					tx.start = std::max(now, tx.start);
					active.push_back(
					{
						tx,
						std::llround(tx.start*sampleRate),
						modulate(
							tx.packet,
							tx.speed,
							tx.hz,
							0,
							tx.amplitude
						),
						local
					});
					++result.sent;
				},
				[this, local](Update u)
				{
					if (!local)
					{
						return;
					}
					if (u.activity == Activity::complete)
					{
						++result.confirmed;
					}
					if (u.activity == Activity::missed)
					{
						++result.missed;
					}
					if (u.activity == Activity::ended)
					{
						++result.unconfirmed;
					}
					if (u.activity == Activity::batch)
					{
						++result.batches;
					}
					result.updates.push_back(std::move(u));
				}
			};
		}

		int choose(int avoid, int low, int high, Speed speed)
		{
			std::vector<int> busy{avoid};

			for(const auto &i:invitations)
			{
				busy.push_back(i.hz);
			}

			for(const auto &a:agents)
			{
				if(a.caller && !a.caller->finished())
				{
					busy.push_back(a.caller->carrierHz());
				}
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

		std::vector<std::int16_t> render(double until)
		{
			const auto end = std::int64_t(until*sampleRate);
			std::vector<float> mix(end-rendered);

			for (auto &x:mix)
			{
				x = settings.simulatedNoise ? float(noise(noiseRng)) : 0.f;
			}

			for (const auto &s:active)
			{
				const auto last = std::min(end, s.first+std::int64_t(s.wave.size()));
				for (auto i = std::max(rendered, s.first); i<last; ++i)
				{
					mix[i-rendered] += s.wave[i-s.first];
				}
			}

			std::erase_if(active, [=](const Signal &s)
			{
				return s.first+std::int64_t(s.wave.size())<=end;
			});

			const auto rnd = [&]
			{
				return std::generate_canonical<double, 53>(noiseRng);
			};

			if (settings.simulatedNoise && !mix.empty() && rnd()<settings.qrn*.05*mix.size()/sampleRate)
			{
				bursts.push_back(
				{
					rendered+std::int64_t(noiseRng()%mix.size()),
					40+int(noiseRng()%260),
					.2+rnd()*.5
				});
			}

			for (const auto &b:bursts)
			{
				for (auto i=std::max(rendered, b.start); i<std::min(end, b.start+b.length); ++i)
				{
					mix[i-rendered]+=float((2*rnd()-1)*b.level*(1-double(i-b.start)/b.length));
				}
			}

			std::erase_if(bursts,[=](const Burst &b)
			{
				return b.start+b.length <= end;
			});

			std::vector<std::int16_t> pcm(mix.size());
			constexpr double tau = 2*std::numbers::pi;

			for (std::size_t i=0; i<mix.size(); ++i)
			{
				const double t = (rendered+std::int64_t(i))/double(sampleRate);
				const double qrm = (std::sin(tau*t/7.3)>.4?std::sin(tau*1150*t):0)+(std::sin(tau*t/11.1+1)>.2?std::sin(tau*2350*t):0);
				pcm[i] = std::int16_t(30000*std::clamp(mix[i]+(settings.simulatedNoise ? settings.qrm*.005*qrm : 0.),-1., 1.));
			}
			rendered = end;
			return pcm;
		}

		void hear(const Frame &f)
		{
			++result.decoded;
			if (f.kind() == FrameType::call)
			{
				++result.calls;
			}

			if (settings.searchAndPounce)
			{
				const auto p = f.packet.payload;

				if (f.kind()==FrameType::cq)
				{
					const auto name = f.callsign();
					const auto id = std::uint16_t(Misc::stationId(name));
					if (id == std::uint16_t(Misc::stationId(settings.callsign)))
					{
						return;
					}

					auto it = std::find_if(invitations.begin(), invitations.end(), [=](const Invitation &i)
					{
						return i.id == id;
					});

					const auto agent = std::find_if(agents.begin(), agents.end(), [=](const Agent &a)
					{
						return std::uint16_t(Misc::stationId(a.name)) == id;
					});

					std::string resolved = it!=invitations.end()
								? it->name
								: (agent != agents.end() ? agent->name : name);
					Invitation item
					{
						std::move(resolved),
						id,
						f.carrierHz,
						f.snr,
						int((p>>5)&3),
						f.speed,
						now,
						Misc::cqWidth(p),
						f.locator ? Misc::decodeLocator(*f.locator) : std::string{}
					};

					if (it==invitations.end())
					{
						invitations.push_back(std::move(item));
					}
					else
					{
						*it = std::move(item);
					}
				}
			}

			if (dx)
			{
				dx->hear(f);
			}

			for (auto &caller:ours)
			{
				caller->hear(f);
			}

			for (auto &a:agents)
			{
				if (a.caller)
				{
					auto heard = f;
					if(f.kind() == FrameType::cq)
					{
						heard.snr = int(std::nearbyint(a.pathSnr(f.endSeconds) + a.receiveOffset));
					}
					a.caller->hear(heard);
				}

				if (a.beacon)
				{
					a.beacon->hear(f);
				}
			}
		}

		SimulationStatus advance(double time, std::span<const std::uint16_t> queue)
		{
			if (!std::isfinite(time) || time < now || time-now > 1)
			{
				throw std::invalid_argument("Simulator steps must be monotonic and no longer than one second");
			}

			if (settings.searchAndPounce)
			{
				for (const auto id:queue)
				{
					if (std::any_of(ours.begin(), ours.end(), [=](const auto &c) { return c->targetId()==id && !c->finished(); }))
					{
						continue;
					}

					const auto it = std::find_if(invitations.begin(), invitations.end(), [=](const Invitation &i)
					{
						return i.id==id;
					});

					if (it!=invitations.end())
					{
						auto caller = std::make_unique<SearchAndPounceEngine>(settings.callsign, it->name, it->id, 0, output(true), seed());
						caller->prime(it->hz, it->speed, it->batch);
						caller->setLocator(ownLocator());
						caller->options(settings.retries, [this](int avoid, int low, int high, Speed speed)
						{
							return choose(avoid, low, high, speed);
						});
						result.updates.push_back(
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
				}
			}
			now = time;
			result.elapsed = now;
			result.pcm = render(now);
			band.observe(result.pcm);
			sense.feed(result.pcm);
			receiver.feed(result.pcm, [&](const Frame &f)
			{
				result.frames.push_back(f);
			});

			for (const auto &f:result.frames)
			{
				hear(f);
			}

			if (dx)
			{
				dx->step(now);
			}

			for (auto &caller:ours)
			{
				caller->step(now);
			}

			std::erase_if(ours,[](const auto &c)
			{
				return c->finished();
			});

			for (auto &a:agents)
			{
				if (a.beacon)
				{
					a.beacon->step(now);
					continue;
				}

				if (a.caller && a.caller->finished())
				{
					if (now>=a.resume)
					{
						a.caller.reset();
						continue;
					}
				}
				if (!a.caller && now >= a.resume)
				{
					auto out = output(false);
					out.update = [this, &a](Update u)
					{
						if (u.activity == Activity::complete || u.activity == Activity::ended)
						{
							a.resume = now+15+unit()*45;
						}
					};
					a.caller = std::make_unique<SearchAndPounceEngine>(a.name, settings.callsign, std::uint16_t(Misc::stationId(settings.callsign)), a.hz, std::move(out), seed());
					a.caller->setLocator(settings.useLocators ? std::optional<int>(int(rng() % 32400)) : std::nullopt);
					a.caller->options(3,
					[this](int avoid, int low, int high, Speed speed)
					{
						return choose(avoid, low, high, speed);
					},
					[this, &a]
					{
						return level(a);
					},
					settings.retries>0 && rng()%20 == 0);
				}
				if (a.caller)
				{
					a.caller->step(now);
				}
			}
			std::erase_if(invitations,[&](const Invitation &i)
			{
				return now-i.heardAt>settings.invitationSeconds;
			});
			result.invitations = invitations;
			const auto own = std::find_if(active.begin(), active.end(),[&](const Signal &s)
			{
				return s.local && s.tx.start<=now && s.tx.end()>now;
			});

			if (own != active.end())
			{
				result.ownHz = own->tx.hz;
				result.ownWidth = int(std::ceil((1+rollOff)*sampleRate/symbolSamples(own->tx.speed)));
			}

			SimulationStatus step = result;
			result.pcm.clear();
			result.frames.clear();
			result.updates.clear();
			result.ownHz = result.ownWidth = 0;
			return step;
		}
	};

	Simulator::Simulator(SimulationSettings settings, unsigned seed):state_(std::make_unique<State>(std::move(settings), seed))
	{
	}

	Simulator::~Simulator() = default;

	void Simulator::setPreference(WorkPreference preference)
	{
		if(state_->dx)
		{
			state_->dx->setPreference(preference);
		}
	}

	SimulationStatus Simulator::advance(double seconds, std::span<const std::uint16_t> queue)
	{
		return state_->advance(seconds, queue);
	}
};
