#include <algorithm>
#include <array>
#include <cmath>
#include <QString>

#include "EngineOutput.h"
#include "ModemSettings.h"
#include "Update.h"
#include "Misc.h"

namespace Brutus
{
	/*
	** Callback to Update events
	*/
	void Misc::notify(const EngineOutput &out, Update update)
	{
		if(out.update)
		{
			out.update(std::move(update));
		}
	}

	/*
	** Zero-tail length of a CALL or callsign fragment whose callsign segment has this many characters
	*/
	int Misc::callZeroBits(int length)
	{
		return payloadBits - std::array{6,11,16,21,27,32,37}.at(length-1) - 8;
	}

	/*
	** Extract 12-bit address hash from payload
	*/
	int Misc::reportCaller(std::uint64_t payload)
	{
		return int((payload >> 12) & 0xfff);
	}

	/*
	** Read 4-bit DX address hash
	*/
	int Misc::reportDx(std::uint64_t payload)
	{
		return int((payload >> 3) & 15);
	}

	/*
	** Multiply id by fixed value, return 12 bits
	*/
	int Misc::hash12(std::uint32_t id)
	{
		return int(((id * 2654435761u) >> 20) & 0xfff);
	}

	/*
	** Take top 4 bits off hash12 value
	*/
	int Misc::hash4(std::uint16_t id)
	{
		return hash12(id) >> 8;
	}

	/*
	** Map 16-bit station Id to 2-bit address tag (used in call frames)
	*/
	int Misc::dxHash(std::uint16_t id)
	{
		return int((std::uint32_t(id)*2654435761u)>>30);
	}

	/*
	** Extract and decode the 5-bit SNR report
	*/
	int Misc::reportSnr(std::uint64_t payload)
	{
		return snr5(int((payload >> 7) & 31));
	}

	/*
	** Extract 2-bit batch Id
	*/
	int Misc::reportBatch(std::uint64_t payload)
	{
		return int((payload >> 1) & 3);
	}

	/*
	** Estimate signal bandwidth from symbol rate and pulse-shaping roll-off
	*/
	int Misc::nominalWidth(Speed speed)
	{
		return int(std::ceil((1+rollOff)*sampleRate/symbolSamples(speed)));
	}

	/*
	** Encode 3-bit dB report to nearest 4dB step, -24dB to +4dB
	*/
	int Misc::report3(int snr)
	{
		return std::clamp(int(std::nearbyint((snr + 24) / 4.0)),0,7);
	}

	/*
	** Decode 3-bit encoded signal report to dB value
	*/
	int Misc::snr3(int n)
	{
		return -24 + 4 * std::clamp(n,0,7);
	}

	/*
	** Encode 5-bit dB report to nearest 2dB step, -30dB to +30dB
	*/
	int Misc::report5(int snr)
	{
		const int n = std::clamp(int(std::nearbyint(snr/2.0)),-15,15);
		return n<0 ? 16-n : n;
	}

	/*
	** Decode 5-bit encoded signal report to dB value, -30dB to +30dB
	*/
	int Misc::snr5(int n)
	{
		return (n&16) ? -2*(n&15) : 2*n;
	}

	/*
	** Shift integer into its assigned payload position
	*/
	std::uint64_t Misc::field(std::uint64_t value, int shift)
	{
		return value << shift;
	}

	/*
	** Pack caller Id, dx hash, batch id into a "73" frame
	*/
	std::uint64_t Misc::ackPayload(std::uint32_t caller,std::uint16_t dx,int batch)
	{
		return (std::uint64_t(caller & 0xfffffff) << 15) | (std::uint64_t(hash12(dx)) << 3) | (std::uint64_t(batch & 3) << 1) | 1;
	}

	/*
	** Extract caller's 28-bit Id from payload
	*/
	std::uint32_t Misc::ackCaller(std::uint64_t payload)
	{
		return std::uint32_t((payload >> 15) & 0xfffffff);
	}

	int Misc::ackDx(std::uint64_t payload) { return int((payload >> 3) & 0xfff); }
	int Misc::ackBatch(std::uint64_t payload) { return int((payload >> 1) & 3); }
	bool Misc::ackSignoff(std::uint64_t payload) { return (payload & 1) != 0; }

	Packet Misc::ackPacket(std::uint32_t caller,std::uint16_t dx,int batch,bool signoff)
	{
		const auto payload = (std::uint64_t(caller & 0xfffffff) << 15) | (std::uint64_t(hash12(dx)) << 3) | (std::uint64_t(batch & 3) << 1) | unsigned(signoff);
		return {MessageType::rogerReport, payload, ackZeroBits};
	}

	/*
	** Select fastest reply speed based on the caller's SNR
	*/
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

	/*
	** Pack callsign, batch, and adaptive-window code into CQ frame
	*/
	std::uint64_t Misc::cqPayload(std::string_view call,int batch,int width)
	{
		return cqPacket(call,batch,width).payload;
	}

	Packet Misc::cqPacket(std::string_view call,int batch,int width)
	{
		const auto code = static_cast<std::uint64_t>(width & 3);
		if (call.size() <= 7)
		{
			const int callBits = std::array{6,11,16,21,27,32,37}.at(call.size()-1);
			return {MessageType::control, (encodeCallsign(call) << 7) | (std::uint64_t(batch & 3) << 5) | (std::uint64_t(1) << 2) | code, payloadBits - callBits - 7};
		}
		const std::uint64_t radix7 = callsignPeriod;
		const std::uint64_t slot = radix7 + (std::uint64_t(stationId(call)) << 5) + call.size();
		return {MessageType::control, (slot << 7) | (std::uint64_t(batch & 3) << 5) | (std::uint64_t(1) << 2) | code, callsignDescriptorZeroBits};
	}

	Packet Misc::callPacket(std::string_view call,int snr,int dxHash,int batch)
	{
		const int report = report3(snr);
		if (call.size() <= 7)
		{
			const int callBits = std::array{6,11,16,21,27,32,37}.at(call.size()-1);
			const auto payload = (encodeCallsign(call) << 8) | (std::uint64_t(report) << 4) | (std::uint64_t(dxHash & 3) << 2) | std::uint64_t(batch & 3);
			return {MessageType::call, payload, payloadBits - callBits - 8};
		}
		const auto payload = (std::uint64_t(stationId(call)) << 13) | (std::uint64_t(call.size()) << 8) | (std::uint64_t(1) << 7) | (std::uint64_t(report) << 4) | (std::uint64_t(dxHash & 3) << 2) | std::uint64_t(batch & 3);
		return {MessageType::call, payload, extendedCallZeroBits};
	}

	std::vector<Packet> Misc::fragmentPackets(std::string_view call)
	{
		std::vector<Packet> result;
		if (call.size() <= 7) return result;
		const auto tag = stationId(call) & 31;
		for (std::size_t offset = 0, part = 0; offset < call.size(); ++part)
		{
			const auto count = std::min<std::size_t>(7, call.size() - offset);
			const auto segment = encodeCallsign(call.substr(offset, count));
			const int codeBits = std::array{6,11,16,21,27,32,37}.at(count-1);
			const int subtype = std::array{6,7,0}.at(part);
			result.push_back({MessageType::control, (segment << 8) | (std::uint64_t(tag) << 3) | unsigned(subtype), payloadBits - codeBits - 8});
			offset += count;
		}
		return result;
	}

	/*
	** Decode the CQ bandwidth code (0..3 = 500, 1000, 1700, 2400 Hz)
	*/
	int Misc::cqWidth(std::uint64_t payload)
	{
		return widths[payload & 3];
	}

	/*
	** Pack dxHash and SNR into a single report frame
	*/
	std::uint64_t Misc::reportPayload(std::uint32_t caller,std::uint16_t dx,int snr,int batch)
	{
		return (std::uint64_t(hash12(caller)) << 12) | (std::uint64_t(report5(snr)) << 7) | (std::uint64_t(hash4(dx)) << 3) | (std::uint64_t(batch & 3) << 1);
	}

	Packet Misc::reportPacket(std::uint32_t caller,std::uint16_t dx,int snr,int batch,bool retry)
	{
		return {MessageType::report, reportPayload(caller, dx, snr, batch) | unsigned(retry), reportZeroBits};
	}


	/*
	** Compute 28-bit hash from a callsign
	*/
	std::uint32_t Misc::stationId(std::string_view call)
	{
		std::uint32_t value = 2166136261u;
		for(const char c:call)
		{
			const auto normalized = c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c;
			value = (value^static_cast<unsigned char>(normalized))*16777619u;
		}
		return value & 0xfffffff;
	}

	/*
	** Round nominal signal width up to 50Hz channel width. 
	*/
	int Misc::callSpacing(Speed speed)
	{
		return (nominalWidth(speed)+59)/50*50;
	}

	/*
	** Return CQ carrier centers that keep the advertised window between 400Hz-2900Hz.
	*/
	std::pair<int,int> Misc::cqCenterLimits(int width)
	{
		return {400+width/2,2900-width/2};
	}

	/*
	** Return upper and lower limits for adviertised CQ window
	*/
	std::pair<int,int> Misc::cqBounds(int center,int width)
	{
		const auto [low,high] = cqCenterLimits(width);
		center = std::clamp(center,low,high);
		return {center-width/2,center+width/2};
	}

	/*
	** Convert std::string_view to QString with Latin1 encoding
	*/
	QString Misc::text(std::string_view s)
	{
		return QString::fromLatin1(s.data(), qsizetype(s.size()));
	}

	/*
	** Four-character Maidenhead square (e.g. JO59, or 6 characters where the extra pair is ignored) as ((f1*18+f2)*10+d1)*10+d2
	*/
	std::optional<int> Misc::encodeLocator(std::string_view grid)
	{
		std::string g;
		for (const char c : grid)
		{
			if (c != ' ') g += static_cast<char>(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
		}
		if (g.size() < 4 ||
			g[0] < 'A' ||
			g[0] > 'R' ||
			g[1] < 'A' ||
			g[1] > 'R' ||
			g[2] < '0' ||
			g[2] > '9' ||
			g[3] < '0' ||
			g[3] > '9')
		{
			return std::nullopt;
		}
		return (((g[0] - 'A') * 18 + (g[1] - 'A')) * 10 + (g[2] - '0')) * 10 + (g[3] - '0');
	}

	std::string Misc::decodeLocator(int value)
	{
		return {static_cast<char>('A' + value / 1800), static_cast<char>('A' + value / 100 % 18),
				static_cast<char>('0' + value / 10 % 10), static_cast<char>('0' + value % 10)};
	}

	/*
	** Calls shorter than three characters cannot carry a locator without their zero-tail length colliding with another frame
	*/
	bool Misc::canCarryLocator(std::string_view call)
	{
		return call.size() >= 3;
	}

	/*
	** Adds a locator to a logical CQ or CALL: 15 more low payload bits, and a zero tail 15 bits shorter
	*/
	Packet Misc::withLocator(const Packet &logical, int locator)
	{
		return {logical.type, (logical.payload << locatorBits) | static_cast<std::uint64_t>(locator), logical.zeroPayloadBits - locatorBits};
	}

	/*
	** Recognises a locator frame by its zero-tail length and returns the logical packet with its locator
	*/
	std::pair<Packet, std::optional<int>> Misc::splitLocator(const Packet &wire)
	{
		const int z = wire.zeroPayloadBits;
		const bool cq = wire.type == MessageType::control && (z == 1 || z == 6 || z == 11 || z == 17 || z == 22);
		const bool call = wire.type == MessageType::call && (z == 0 || z == 4 || z == 5 || z == 10 || z == 16 || z == 21);
		if (!cq && !call)
		{
			return
			{
				wire,
				std::nullopt
			};
		}
		const std::uint64_t mask = (1ULL << locatorBits) - 1;
		return
		{
			{
				wire.type,
				wire.payload >> locatorBits,
				z + locatorBits
			},
			static_cast<int>(wire.payload & mask)
		};
	}
}


