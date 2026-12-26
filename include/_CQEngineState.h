#pragma once

#include "Speed.h"
#include "EngineOutput.h"
#include "WorkPreference.h"

namespace Brutus
{
	struct CQEngine::State
	{
		struct Caller { std::uint32_t id; std::string name; int hz,snr,remoteSnr; };
		struct Attempt { int sends,batch; Speed speed; };
		struct Candidate { Caller caller; int sends; std::optional<Speed> previous; };
		std::string call;
		Speed speed;
		int hz;
		EngineOutput out;
		std::mt19937 rng;
		bool simultaneous=false,workDupes=false,listening=false;
		int capacity=8,retries=3,batch=0,batchSequence=0;
		double next=0,lo=0,hi=0,idle=0;
		WorkPreference preference=WorkPreference::random;
		std::function<int(int)> choose;
		std::function<double()> amp;
		std::vector<Caller> callers;
		std::unordered_map<std::uint32_t,Attempt> attempts;
		std::unordered_set<std::uint32_t> worked;
		std::unordered_map<std::uint32_t,Caller> awaiting73;
		std::vector<std::pair<double,Update>> later;
		State(std::string c,Speed s,int h,EngineOutput o,unsigned seed):call(std::move(c)),speed(s),hz(h),out(std::move(o)),rng(seed){}
		std::uint16_t dxId() const { return id16(call); }
		Speed reportSpeed(const Candidate &candidate,int loss=0) const {
			const auto adaptive=replySpeed(candidate.caller.snr-loss,speed);
			return candidate.previous ? std::max(adaptive,static_cast<Speed>(std::min(int(Speed::deep),int(*candidate.previous)+1))) : adaptive;
		}
		void send(Packet packet,Speed at,int carrier,double start,double amplitude=0.3,bool compact=false) {
			out.send({packet,at,carrier,start,amplitude,compact,FecScheme::ldpc});
		}
		void invite(double start) {
			batch=(batch+1)&3; ++batchSequence;
			const int demand=int(callers.size())*callSpacing(speed)/callSpacing(Speed::fast);
			const int code=demand<2?0:demand<5?1:demand<9?2:3;
			const int width=widths[code];
			const auto [low,high]=cqCenterLimits(width); hz=std::clamp(choose?choose(width):hz,low,high);
			send({MessageType::control,cqPayload(call,batch,code)},speed,hz,start,amp?amp():.3);
			later.emplace_back(start,Update{Activity::ownCq,call,hz,{},{},speed,width});
			callers.clear(); listening=true;
			const double callStart=start+frameSeconds(speed)+guard;
			lo=callStart+frameSeconds(speed)-.3;
			hi=callStart+frameSeconds(speed)+.2+slack;
		}
		void hear(const Frame &f) {
			if(!listening || f.endSeconds<lo || f.endSeconds>hi) return;
			const auto p=f.packet.payload;
			if(f.kind()==FrameKind::rogerReport && (p&1) && f.speed==speed &&
			   hash12(dxId())==int((p>>5)&0xfff) && int((p>>1)&3)==((batch+3)&3)) {
				const auto callerId=ackCaller(p);
				auto it=awaiting73.find(callerId);
				if(it!=awaiting73.end() && std::abs(f.carrierHz-it->second.hz)<=replyTolerance) {
					const auto caller=it->second; awaiting73.erase(it); attempts.erase(callerId);
					notify(out,{Activity::resendConfirmed,caller.name,caller.hz});
				}
				return;
			}
			if(f.kind()!=FrameKind::call || f.speed!=speed || int(p&3)!=batch || int((p>>2)&3)!=dxHash(dxId())) return;
			const auto name=f.callsign(); const auto id=stationId(name);
			const auto attempt=attempts.find(id);
			const bool retry=attempt!=attempts.end() && attempt->second.batch==batchSequence-1;
			if(!workDupes && worked.contains(id) && !retry) return;
			if(std::any_of(callers.begin(),callers.end(),[=](const Caller &c){return c.id==id;})) return;
			Caller c{id,name,f.carrierHz,f.snr,snr3(int((p>>4)&7))}; callers.push_back(c);
			notify(out,{Activity::queued,c.name,c.hz,{},{},speed});
		}
		void finish(const Caller &c,int sends,double end,Speed at) {
			attempts[c.id]={sends,batchSequence,at};
			notify(out,{Activity::report,c.name,c.hz,snr5(report5(c.snr)),c.remoteSnr,at});
			if(sends==1) worked.insert(c.id);
			later.emplace_back(end,Update{sends==1?Activity::complete:Activity::reportResent,c.name,c.hz,snr5(report5(c.snr)),c.remoteSnr,at});
			if(sends>1) awaiting73[c.id]=c;
		}
		void sendReports(double start) {
			if(preference==WorkPreference::random) std::shuffle(callers.begin(),callers.end(),rng);
			else std::stable_sort(callers.begin(),callers.end(),[&](const Caller &a,const Caller &b){return preference==WorkPreference::weak?a.snr<b.snr:a.snr>b.snr;});
			std::vector<Candidate> chosen;
			for(const auto &c:callers) {
				const auto it=attempts.find(c.id);
				const bool retry=it!=attempts.end()&&it->second.batch==batchSequence-1;
				if(retry&&it->second.sends>retries) continue;
				chosen.push_back({c,retry?it->second.sends+1:1,retry?std::optional{it->second.speed}:std::nullopt});
				if(int(chosen.size())>=std::min(capacity,maxCallers)) break;
			}
			for(const auto &entry:chosen) if(entry.sends>1) awaiting73.erase(entry.caller.id);
			closeConfirmations();
			double offset=0; std::unordered_set<std::uint32_t> used;
			for(std::size_t first=0;first<chosen.size();++first) {
				if(used.contains(chosen[first].caller.id)) continue;
				std::vector<std::size_t> group{first}; used.insert(chosen[first].caller.id);
				double longest=0;
				const auto &a=chosen[first].caller;
				if(!simultaneous && chosen[first].sends==1 && a.snr>=-8 && a.remoteSnr>=-8) {
					const Candidate* partner=nullptr;
					int gap=121;
					for(const auto &entry:chosen) {
						const auto &b=entry.caller;
						const int distance=std::abs(a.hz-b.hz);
						if(entry.sends==1 && !used.contains(b.id) && b.snr>=-8 && b.remoteSnr>=-8 && distance<gap) {
							partner=&entry; gap=distance;
						}
					}
					if(partner) {
						const auto &b=partner->caller;
						used.insert(b.id);
						const auto at=replySpeed(std::min(a.snr,b.snr),speed);
						const auto p=field(hash12(a.id),33)|field(report5(a.snr),28)|field(hash12(b.id),16)|
							field(report5(b.snr),11)|field(hash4(dxId()),7)|field(batch,5);
						send({MessageType::rogerReport,p},at,(a.hz+b.hz)/2,start+offset,amp?amp():.3);
						offset+=frameSeconds(at);
						finish(a,1,start+offset,at); finish(b,1,start+offset,at);
						continue;
					}
				}
				if(simultaneous) {
					std::vector<std::size_t> neighbours(chosen.size());
					for(std::size_t i=0;i<chosen.size();++i) neighbours[i]=i;
					std::stable_sort(neighbours.begin(),neighbours.end(),[&](auto x,auto y){
						return std::abs(chosen[x].caller.hz-a.hz)<std::abs(chosen[y].caller.hz-a.hz);
					});
					for(auto i:neighbours) {
						if(used.contains(chosen[i].caller.id)) continue;
						std::vector<std::size_t> prospective=group; prospective.push_back(i);
						int loHz=chosen[i].caller.hz,hiHz=loHz;
						for(auto g:prospective){loHz=std::min(loHz,chosen[g].caller.hz);hiHz=std::max(hiHz,chosen[g].caller.hz);}
						if(hiHz-loHz>simultaneousSpan) continue;
						const int loss=int(std::ceil(20*std::log10(prospective.size())));
						int spacing=replyTolerance+10;
						for(auto g:prospective) spacing=std::max(spacing,std::max(replyTolerance,nominalWidth(reportSpeed(chosen[g],loss)))+10);
						if(std::any_of(prospective.begin(),prospective.end(),[&](auto a){return std::any_of(prospective.begin(),prospective.end(),[&](auto b){return a!=b&&std::abs(chosen[a].caller.hz-chosen[b].caller.hz)<spacing;});})) continue;
						group.push_back(i); used.insert(chosen[i].caller.id);
					}
				}
				const int loss=int(std::ceil(20*std::log10(group.size())));
				const double level=(amp?amp():.3)/group.size();
				for(auto index:group) {
					const auto &entry=chosen[index];
					const auto &c=entry.caller;
					const bool retry=entry.sends>1;
					const auto at=reportSpeed(entry,loss);
					std::uint64_t payload=reportPayload(c.id,dxId(),c.snr,batch); if(retry) payload|=1;
					send({MessageType::report,payload},at,c.hz,start+offset,level,!retry);
					longest=std::max(longest,frameSeconds(at,!retry));
					finish(c,entry.sends,start+offset+frameSeconds(at,!retry),at);
				}
				offset+=longest;
			}
			later.emplace_back(start+offset,Update{Activity::batch,call});
			invite(start+offset);
		}
		void closeConfirmations() {
			for(const auto &[id,c]:awaiting73) notify(out,{Activity::ended,c.name,c.hz});
			awaiting73.clear();
		}
		void step(double now) {
			if(!listening && now>=next) invite(now);
			for(auto it=later.begin();it!=later.end();) if(it->first<=now){notify(out,it->second);it=later.erase(it);}else ++it;
			if(!listening || now<hi+latency) return;
			if(callers.empty()){closeConfirmations();listening=false;next=now+idle;return;}
			sendReports(now);
		}
	};

}
