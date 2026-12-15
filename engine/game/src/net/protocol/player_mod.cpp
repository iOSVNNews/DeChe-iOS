#include "../../server.hpp"

#include <cassert>
#include <except.hpp>

#include "../../debug.hpp"

namespace aoe {

void NetPkg::set_player_resize(size_t size) {
	if (size > UINT16_MAX)
		throw std::runtime_error("overflow player resize");

	PkgWriter out(*this, NetPkgType::playermod);
	clear();
	writef("2H", NetPlayerControlType::resize, size);
}

void NetPkg::claim_player_setting(uint16_t idx) {
	PkgWriter out(*this, NetPkgType::playermod);
	clear();
	writef("2H", NetPlayerControlType::set_ref, idx);
}

void NetPkg::set_player_died(uint16_t idx) {
	PkgWriter out(*this, NetPkgType::playermod);
	writef("2H", NetPlayerControlType::died, idx);
}

void NetPkg::set_player_score(uint16_t idx, const PlayerAchievements &pa, uint16_t team) {
	PkgWriter out(*this, NetPkgType::playermod);

	unsigned flags = 0;

	if (pa.alive)
		flags |= 1 << 0;

	clear();
	writef("2HHBi6IlB",
		NetPlayerControlType::set_score,
		idx, team, pa.age, pa.economy_score, pa.military_score,
		pa.religion_score, pa.technology_score, pa.kills, pa.losses, pa.razings,
		pa.score, flags);
}

NetPlayerControl NetPkg::get_player_control() {
	ntoh();

	// TODO check data size
	if ((NetPkgType)hdr.type != NetPkgType::playermod)
		throw std::runtime_error("not a player control packet");

	args.clear();
	unsigned pos = 0;

	pos += read("H", args, pos);
	NetPlayerControlType type = (NetPlayerControlType)u16(0);

	switch (type) {
		case NetPlayerControlType::resize:
			pos += read("H", args, pos);
			return NetPlayerControl(type, u16(1));
		case NetPlayerControlType::erase:
		case NetPlayerControlType::died:
		case NetPlayerControlType::set_ref:
			pos += read("H", args, pos);
			return NetPlayerControl(type, u16(1));
		case NetPlayerControlType::set_player_name:
			pos += read("H40s", args, pos);
			return NetPlayerControl(type, u16(1), str(2));
		case NetPlayerControlType::set_civ:
		case NetPlayerControlType::set_team:
		case NetPlayerControlType::set_color:
			pos += read("2H", args, pos);
			return NetPlayerControl(type, u16(1), u16(2));
		case NetPlayerControlType::set_score: {
			NetPlayerScore ps{};
			unsigned flags;

			pos += read("2HBi6IlB", args, pos);
			ps.playerid = u16(1);
			ps.team = u16(2);
			ps.age = u8(3);
			ps.economy = i32(4);
			ps.military = u32(5);
			ps.religion = u32(6);
			ps.technology = u32(7);
			ps.kills = u32(8);
			ps.losses = u32(9);
			ps.razings = u32(10);
			ps.score = u64(11);
			flags = u8(12);

			ps.alive = !!(flags & (1 << 0));

			return NetPlayerControl(ps);
		}
		default:
			throw std::runtime_error("bad player control type");
	}
}

void NetPkg::playermod2(NetPlayerControlType type, uint16_t idx, uint16_t pos) {
	PkgWriter out(*this, NetPkgType::playermod);
	clear();
	writef("3H", type, idx, pos);
}

void NetPkg::set_player_civ(uint16_t idx, uint16_t civ) {
	playermod2(NetPlayerControlType::set_civ, idx, civ);
}

void NetPkg::set_player_team(uint16_t idx, uint16_t team) {
	playermod2(NetPlayerControlType::set_team, idx, team);
}

void NetPkg::set_player_color(uint16_t idx, uint16_t color) {
	playermod2(NetPlayerControlType::set_color, idx, color);
}

void NetPkg::set_player_name(uint16_t idx, const std::string &s) {
	PkgWriter out(*this, NetPkgType::playermod);
	clear();
	writef("2H40s", NetPlayerControlType::set_player_name, idx, s.size(), s.c_str());
}

namespace {
inline void push_u8(std::vector<uint8_t> &d, uint8_t v) { d.push_back(v); }
inline void push_u16(std::vector<uint8_t> &d, uint16_t v) { d.push_back(uint8_t(v >> 8)); d.push_back(uint8_t(v)); }
inline void push_u32(std::vector<uint8_t> &d, uint32_t v) {
	d.push_back(uint8_t(v >> 24)); d.push_back(uint8_t(v >> 16)); d.push_back(uint8_t(v >> 8)); d.push_back(uint8_t(v));
}
inline void push_u64(std::vector<uint8_t> &d, uint64_t v) {
	push_u32(d, uint32_t(v >> 32)); push_u32(d, uint32_t(v));
}
inline void push_ref(std::vector<uint8_t> &d, const IdPoolRef &r) { push_u32(d, r.first); push_u32(d, r.second); }
inline void push_str(std::vector<uint8_t> &d, const std::string &s) {
	uint16_t len = uint16_t(std::min<size_t>(s.size(), 512));
	push_u16(d, len);
	d.insert(d.end(), s.data(), s.data() + len);
}

struct BinReader {
	const std::vector<uint8_t> &d;
	size_t off = 0;
	uint8_t u8() { return off < d.size() ? d[off++] : 0; }
	uint16_t u16() { uint16_t a = u8(), b = u8(); return uint16_t((a << 8) | b); }
	uint32_t u32() { uint32_t a = u16(), b = u16(); return (a << 16) | b; }
	uint64_t u64() { uint64_t a = u32(), b = u32(); return (a << 32) | b; }
	IdPoolRef ref() { uint32_t a = u32(), b = u32(); return IdPoolRef(a, b); }
	std::string str() {
		uint16_t n = u16();
		size_t avail = off < d.size() ? std::min<size_t>(n, d.size() - off) : 0;
		std::string s(reinterpret_cast<const char *>(d.data() + off), avail);
		off += avail;
		return s;
	}
};
} // namespace

void NetPkg::set_hud_sync(const NetHudState &h) {
	PkgWriter out(*this, NetPkgType::hud_sync);
	clear();
	push_u8(data, uint8_t(h.dev.age));
	push_u8(data, uint8_t(h.dev.gear));
	push_u8(data, h.dev.equipping ? 1 : 0);
	// Old HUD readers show a representative countdown. The optional tail
	// carries independent timers and identifies an informational projection.
	const bool projected = !h.dev.seconds && !h.dev.jobs.empty();
	const auto first = h.dev.jobs.begin();
	push_u16(data, uint16_t(research_id(projected ? first->second.upgrade : h.dev.project)));
	push_ref(data, projected ? first->first : h.dev.lab);
	push_u16(data, uint16_t(projected ? first->second.seconds : h.dev.seconds));
	push_u64(data, h.dev.completed.lo);
	push_u64(data, h.dev.completed.hi);
	for (size_t i = 0; i < 9; ++i) push_u8(data, h.ages[i]);
	for (size_t i = 0; i < 9; ++i) { push_u64(data, h.techs[i].lo); push_u64(data, h.techs[i].hi); }
	push_u8(data, h.age_blds);
	push_u8(data, h.gamespeed);
	push_u8(data, h.map_mode);
	push_u8(data, h.random_map);
	push_u8(data, h.random_size);
	push_u8(data, h.map_size);
	push_u8(data, h.difficulty);
	push_u8(data, h.pace);
	push_u16(data, h.wonder_team);
	push_u16(data, h.wonder_sec);
	push_u16(data, h.objective_team);
	push_u16(data, h.objective_sec);
	uint16_t nq = uint16_t(std::min<size_t>(h.queues.size(), 32));
	push_u16(data, nq);
	for (uint16_t i = 0; i < nq; ++i) {
		const auto &q = h.queues[i];
		push_ref(data, q.bld);
		push_u16(data, q.seconds);
		uint8_t nu = uint8_t(std::min<size_t>(q.units.size(), 5));
		push_u8(data, nu);
		for (uint8_t j = 0; j < nu; ++j) push_u16(data, uint16_t(q.units[j]));
	}
	uint16_t nst = uint16_t(std::min<size_t>(h.stances.size(), 256));
	push_u16(data, nst);
	size_t idx = 0;
	for (const auto &kv : h.stances) {
		if (idx++ >= nst) break;
		push_ref(data, kv.first);
		push_u8(data, uint8_t(kv.second));
	}
	uint16_t nc = uint16_t(std::min<size_t>(h.cargos.size(), 64));
	push_u16(data, nc);
	idx = 0;
	for (const auto &kv : h.cargos) {
		if (idx++ >= nc) break;
		push_ref(data, kv.first);
		push_u16(data, kv.second);
	}
	uint16_t nf = uint16_t(std::min<size_t>(h.farms.size(), 128));
	push_u16(data, nf);
	idx = 0;
	for (const auto &kv : h.farms) {
		if (idx++ >= nf) break;
		push_ref(data, kv.first);
		push_u16(data, kv.second);
	}
	push_str(data, h.mission_brief);
	// Optional, owner-only extension. Never displace transport cargo entries.
	if (!h.trades.empty() || !h.dev.jobs.empty()) {
		const auto n = uint16_t(std::min<size_t>(h.trades.size(), 256));
		push_u16(data, n);
		idx = 0;
		for (const auto &kv : h.trades) {
			if (idx++ >= n) break;
			push_ref(data, kv.first);
			push_u8(data, uint8_t(kv.second.good));
			push_u16(data, kv.second.gold);
		}
	}
	if (!h.dev.jobs.empty()) {
		push_u8(data, 1); // Research extension version.
		push_u8(data, projected ? 1 : 0);
		push_u16(data, uint16_t(h.dev.jobs.size()));
		for (const auto &entry : h.dev.jobs) {
			push_ref(data, entry.first);
			push_u16(data, uint16_t(research_id(entry.second.upgrade)));
			push_u16(data, uint16_t(entry.second.seconds));
		}
	}
}

NetHudState NetPkg::get_hud_sync() {
	chktype(NetPkgType::hud_sync);
	BinReader r{data, 0};
	NetHudState h;
	h.dev.age = std::max<unsigned>(1u, r.u8());
	h.dev.gear = r.u8();
	h.dev.equipping = r.u8() != 0;
	h.dev.project = research_from_id(r.u16());
	h.dev.lab = r.ref();
	h.dev.seconds = r.u16();
	h.dev.completed.lo = r.u64();
	h.dev.completed.hi = r.u64();
	for (size_t i = 0; i < 9; ++i) h.ages[i] = std::max<uint8_t>(1, r.u8());
	for (size_t i = 0; i < 9; ++i) { h.techs[i].lo = r.u64(); h.techs[i].hi = r.u64(); }
	h.age_blds = r.u8();
	h.gamespeed = r.u8();
	h.map_mode = r.u8();
	h.random_map = r.u8();
	h.random_size = r.u8();
	h.map_size = r.u8();
	h.difficulty = r.u8();
	h.pace = r.u8();
	h.wonder_team = r.u16();
	h.wonder_sec = r.u16();
	h.objective_team = r.u16();
	h.objective_sec = r.u16();
	uint16_t nq = std::min<uint16_t>(r.u16(), 32);
	for (uint16_t i = 0; i < nq; ++i) {
		NetQueueEntry q;
		q.bld = r.ref();
		q.seconds = r.u16();
		uint8_t nu = std::min<uint8_t>(r.u8(), 5);
		for (uint8_t j = 0; j < nu; ++j) q.units.push_back(EntityType(r.u16()));
		h.queues.push_back(std::move(q));
	}
	uint16_t nst = std::min<uint16_t>(r.u16(), 256);
	for (uint16_t i = 0; i < nst; ++i) {
		auto ref = r.ref();
		h.stances[ref] = UnitStance(r.u8());
	}
	uint16_t nc = std::min<uint16_t>(r.u16(), 64);
	for (uint16_t i = 0; i < nc; ++i) {
		auto ref = r.ref();
		h.cargos[ref] = r.u16();
	}
	uint16_t nf = std::min<uint16_t>(r.u16(), 128);
	for (uint16_t i = 0; i < nf; ++i) {
		auto ref = r.ref();
		h.farms[ref] = r.u16();
	}
	h.mission_brief = r.str();
	if (r.off < data.size()) {
		const auto n = std::min<uint16_t>(r.u16(), 256);
		for (unsigned i = 0; i < n && r.off + 11 <= data.size(); ++i) {
			auto ref = r.ref();
			auto good = r.u8();
			auto gold = r.u16();
			if (good <= uint8_t(TradeGood::stone)) h.trades[ref] = {TradeGood(good), gold};
		}
	}
	if (data.size() - r.off >= 4) {
		const auto ext = r.u8(), projected = r.u8();
		const auto n = r.u16();
		if (ext != 1 || projected > 1 || !n || n > unsigned(Upgrade::count) ||
		    data.size() - r.off != 12u * n) return h;
		std::map<IdPoolRef, TechnologyJob> jobs;
		TechMask pending{};
		for (unsigned i = 0; i < n; ++i) {
			auto ref = r.ref();
			auto u = research_from_id(r.u16());
			auto seconds = r.u16();
			if (ref == invalid_ref || !is_upgrade(u) || !seconds || seconds > pc::techs[unsigned(u)].seconds ||
			    pending.has(u) || !jobs.emplace(ref, TechnologyJob{u, seconds}).second) return h;
			pending.set(u);
		}
		if (projected) {
			h.dev.project = Upgrade::count;
			h.dev.lab = invalid_ref;
			h.dev.seconds = 0;
		}
		h.dev.jobs = std::move(jobs);
	}
	return h;
}

void NetPkg::set_fog_sync(const std::vector<uint8_t> &fog) {
	PkgWriter out(*this, NetPkgType::fog_sync);
	clear();
	uint32_t n = uint32_t(fog.size());
	push_u32(data, n);
	for (size_t i = 0; i < fog.size(); i += 4) {
		uint8_t b = 0;
		for (size_t j = 0; j < 4 && i + j < fog.size(); ++j)
			b |= uint8_t((fog[i + j] & 3u) << (j * 2));
		data.push_back(b);
	}
}

void NetPkg::get_fog_sync(std::vector<uint8_t> &out) {
	chktype(NetPkgType::fog_sync);
	BinReader r{data, 0};
	uint32_t n = r.u32();
	if (n > 256u * 256u) { out.clear(); return; }
	out.assign(n, 0);
	for (size_t i = 0; i < n; i += 4) {
		uint8_t b = r.u8();
		for (size_t j = 0; j < 4 && i + j < n; ++j)
			out[i + j] = (b >> (j * 2)) & 3u;
	}
}

void NetPkg::set_match_cmd(const NetMatchCmd &c) {
	PkgWriter out(*this, NetPkgType::match_cmd);
	clear();
	push_u8(data, uint8_t(c.cmd));
	push_u32(data, c.a);
	push_u32(data, c.b);
	push_u32(data, c.c);
	push_u32(data, c.d);
	push_str(data, c.text);
}

NetMatchCmd NetPkg::get_match_cmd() {
	chktype(NetPkgType::match_cmd);
	BinReader r{data, 0};
	NetMatchCmd c;
	c.cmd = MatchCmdType(r.u8());
	c.a = r.u32();
	c.b = r.u32();
	c.c = r.u32();
	c.d = r.u32();
	c.text = r.str();
	return c;
}

}
