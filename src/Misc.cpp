#include <cmath>
#include <QString>

#include "EngineOutput.h"
#include "Update.h"
#include "Misc.h"

namespace Brutus
{
	void Misc::notify(const EngineOutput& out, Update update)
	{
		if(out.update)
		{
			out.update(std::move(update));
		}
	}

	int Misc::reportCaller(std::uint64_t payload)
	{
		return int((payload>>33)&0xfff);
	}

	int Misc::reportDx(std::uint64_t payload)
	{
		return int((payload>>24)&15);
	}

	int Misc::hash12(std::uint32_t id)
	{
		return int(((id * 2654435761u) >> 20) & 0xfff);
	}

	int Misc::hash4(std::uint16_t id)
	{
		return hash12(id) >> 8;
	}

	int Misc::dxHash(std::uint16_t id)
	{
		return int((std::uint32_t(id)*2654435761u)>>30);
	}

	int Misc::snr5(int n)
	{
		return (n&16) ? -2*(n&15) : 2*n;
	}

	int Misc::reportSnr(std::uint64_t payload)
	{
		return snr5(int((payload>>28)&31));
	}

	int Misc::reportBatch(std::uint64_t payload)
	{
		return int((payload>>22)&3);
	}

	int Misc::nominalWidth(Speed speed)
	{
		return int(std::ceil((1+rollOff)*sampleRate/symbolSamples(speed)));
	}

	int Misc::report3(int snr)
	{
		return std::clamp(int(std::nearbyint((snr + 24) / 4.0)),0,7);
	}

	int Misc::snr3(int n)
	{
		return -24 + 4 * std::clamp(n,0,7);
	}

	std::uint64_t Misc::field(std::uint64_t value, int shift)
	{
		return value << shift;
	}

	std::uint64_t Misc::ackPayload(std::uint32_t caller,std::uint16_t dx,int batch)
	{
		return field(caller,17)|field(hash12(dx),5)|field(batch&3,1)|1;
	}

	std::uint32_t Misc::ackCaller(std::uint64_t payload)
	{
		return std::uint32_t((payload>>17)&0xfffffff);
	}

	Speed Misc::replySpeed(int snr,Speed cqSpeed)
	{
		for(int n=0;n<int(cqSpeed);++n)
		{
			if(snr>=-13-3*n+8)
			{
				return static_cast<Speed>(n);
			}
		}
		return cqSpeed;
	}

	std::uint64_t Misc::cqPayload(std::string_view call,int batch,int width)
	{
		return field(encodeCallsign(call)+callsignPeriod,7)|field(batch&3,5)|field(1,2)|(width&3);
	}

	int Misc::report5(int snr)
	{
		const int n = std::clamp(int(std::nearbyint(snr/2.0)),-15,15);
		return n<0 ? 16-n : n;
	}

	std::uint64_t Misc::reportPayload(std::uint32_t caller,std::uint16_t dx,int snr,int batch)
	{
		return field(hash12(caller),33)|field(report5(snr),28)|field(hash4(dx),24)|field(batch&3,22);
	}

	int Misc::cqWidth(std::uint64_t payload)
	{
		return (payload>>7)>=callsignPeriod ? widths[payload&3] : widths[3]; 
	}

	std::uint32_t Misc::stationId(std::string_view call)
	{
		std::uint32_t value = 2166136261u;
		for(const char c:call)
		{
			value = (value^static_cast<unsigned char>(c))*16777619u;
		}
		return value & 0xfffffff;
	}

	int Misc::callSpacing(Speed speed)
	{
		return (nominalWidth(speed)+59)/50*50;
	}

	std::pair<int,int> Misc::cqCenterLimits(int width)
	{
		return {400+width/2,2900-width/2};
	}

	std::pair<int,int> Misc::cqBounds(int center,int width)
	{
		const auto [low,high] = cqCenterLimits(width);
		center = std::clamp(center,low,high);
		return {center-width/2,center+width/2};
	}

	QString Misc::text(std::string_view s)
	{
		return QString::fromLatin1(s.data(), qsizetype(s.size()));
	}
}

