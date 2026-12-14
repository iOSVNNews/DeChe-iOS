#include "../server.hpp"
#include "pc_maps.hpp"
#include "pc_random_maps.hpp"

#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <cmath>

namespace aoe {

namespace {

const char *save_magic(MatchMode mode) {
	// Keep existing solo files unchanged. A renamed solo file is not an online save.
	return mode == MatchMode::Online ? "DCO1" : "DCH1";
}

template <class T>
void write_pod(std::ostream &out, const T &v) {
	out.write(reinterpret_cast<const char *>(&v), sizeof(T));
}

template <class T>
bool read_pod(std::istream &in, T &v) {
	return bool(in.read(reinterpret_cast<char *>(&v), sizeof(T)));
}

bool read_pod(std::istream &in, bool &v) {
	uint8_t raw = 0;
	if (!read_pod(in, raw) || raw > 1) return false;
	v = raw != 0;
	return true;
}

void write_str(std::ostream &out, const std::string &s) {
	uint32_t len = (uint32_t)s.size();
	write_pod(out, len);
	if (len) out.write(s.data(), len);
}

bool read_str(std::istream &in, std::string &s) {
	uint32_t len = 0;
	if (!read_pod(in, len) || len > (1u << 20)) return false;
	s.resize(len);
	if (len && !in.read(s.data(), len)) return false;
	return true;
}

void write_res(std::ostream &out, const Resources &r) {
	write_pod(out, r.wood);
	write_pod(out, r.food);
	write_pod(out, r.gold);
	write_pod(out, r.stone);
}

bool read_res(std::istream &in, Resources &r) {
	return read_pod(in, r.wood) && read_pod(in, r.food) && read_pod(in, r.gold) && read_pod(in, r.stone);
}

void write_ps(std::ostream &out, const PlayerSetting &ps) {
	write_str(out, ps.name);
	write_pod(out, ps.color);
	write_pod(out, ps.civ);
	write_pod(out, ps.team);
	write_res(out, ps.res);
	write_pod(out, ps.active);
	uint8_t pt = (uint8_t)ps.type;
	write_pod(out, pt);
}

bool read_ps(std::istream &in, PlayerSetting &ps, bool importing) {
	uint8_t pt = 0;
	if (!read_str(in, ps.name) || !read_pod(in, ps.color) || !read_pod(in, ps.civ) ||
	    !read_pod(in, ps.team) || !read_res(in, ps.res) || !read_pod(in, ps.active) || !read_pod(in, pt))
		return false;
	if (importing && pt > uint8_t(PlayerType::cpu)) return false;
	ps.type = (PlayerType)pt;
	return true;
}

// Both v1.0.80 and v1.0.92 wrote offline DCH1/version 4, but used different
// layouts. Parse into temporary state so preview and Continue identify the same
// layout, even when the player has copied or renamed a save file.
struct SaveHeader {
	ScenarioSettings scn;
	uint32_t map_index = 0, map_mode = 0, random_map = 0, ai = 0, speed = 0;
	uint64_t ticks = 0;
	bool gameover = false, campaign = false, enemies = false, steroids = false, legacy = false;
	uint32_t nofog = 0, wonder_team = 0, wonder_ticks = 0, objective_team = 0, objective_ticks = 0;
	std::string briefing;
};

bool read_header(std::istream &in, MatchMode mode, SaveHeader &h, bool importing = false) {
	char magic[4]{};
	uint32_t version = 0;
	if (!in.read(magic, 4) || std::memcmp(magic, save_magic(mode), 4) != 0 ||
	    !read_pod(in, version) || (version != 3 && version != 4)) return false;
	const auto start = in.tellg();
	auto parse = [&](bool legacy) {
		h.legacy = legacy;
		bool known = false, permanent = false;
		if (legacy && version == 4 && (!read_pod(in, known) || !read_pod(in, permanent) ||
		    !read_pod(in, h.campaign) || !read_pod(in, h.steroids) || !read_pod(in, h.nofog))) return false;
		if (!read_pod(in, h.map_index) || !read_pod(in, h.map_mode) || h.map_mode > 2 ||
		    !read_pod(in, h.random_map) || !read_pod(in, h.ai) || h.ai > 2 || !read_pod(in, h.speed) ||
		    !h.speed || !read_pod(in, h.ticks) || !read_pod(in, h.gameover) ||
		    !read_pod(in, h.wonder_team) || !read_pod(in, h.wonder_ticks) ||
		    !read_pod(in, h.objective_team) || !read_pod(in, h.objective_ticks) || !read_str(in, h.briefing))
			return false;
		auto &scn = h.scn;
		uint8_t tt = 0;
		if (!read_pod(in, scn.width) || !read_pod(in, scn.height) ||
		    scn.width < Terrain::min_size || scn.width > Terrain::max_size ||
		    scn.height < Terrain::min_size || scn.height > Terrain::max_size ||
		    !read_pod(in, scn.popcap) || !read_pod(in, scn.age) || !read_pod(in, scn.seed) ||
		    !read_pod(in, scn.villagers) || !read_pod(in, tt) || tt >= uint8_t(TerrainType::max) ||
		    !read_res(in, scn.res) || !read_pod(in, scn.fixed_start) || !read_pod(in, scn.explored) ||
		    !read_pod(in, scn.all_technologies) || !read_pod(in, scn.cheating) ||
		    !read_pod(in, scn.square) || !read_pod(in, scn.wrap)) return false;
		scn.type = TerrainType(tt);
		if (!legacy || version == 3) h.campaign = h.map_mode == 2;
		if (legacy) {
			scn.full_light = scn.explored;
			scn.explored = scn.explored || known;
			scn.fog_of_war = !permanent;
		} else if (!read_pod(in, scn.fog_of_war) || !read_pod(in, scn.full_light) || !read_pod(in, h.enemies))
			return false;
		uint32_t count = 0;
		if (!read_pod(in, count) || count <= first_player_idx || count > MAX_PLAYERS) return false;
		scn.players.resize(count);
		for (auto &ps : scn.players) if (!read_ps(in, ps, importing)) return false;
		return true;
	};
	if (version == 3) return mode == MatchMode::Offline && parse(true);
	if (parse(false)) return true;
	if (mode != MatchMode::Offline) return false;
	in.clear();
	in.seekg(start);
	h = SaveHeader{};
	return parse(true);
}

bool read_entity_type(std::istream &in, bool legacy, EntityType &type) {
	uint16_t id = 0;
	if (!read_pod(in, id)) return false;
	// Old fish..bigmomma shifted four places when the predator IDs moved
	// from the end of the enum into the animal group in v1.0.92.
	constexpr uint16_t first = uint16_t(EntityType::lion);
	constexpr uint16_t predator = uint16_t(EntityType::big_momma) - 4 + 1;
	if (legacy && id >= first) {
		if (id < predator) id += 4;
		else {
			constexpr EntityType old[] = { EntityType::crocodile, EntityType::dead_crocodile,
			                               EntityType::lion, EntityType::dead_lion };
			if (id - predator >= 4) return false;
			type = old[id - predator];
			return true;
		}
	}
	if (id >= uint16_t(EntityType::max)) return false;
	type = EntityType(id);
	return true;
}

} // namespace

bool World::save_game(const std::string &path) {
	std::lock_guard<std::mutex> lk(m);
	if (path.empty()) return false;
	// Refuse a path mix-up before opening the temporary output or replacing a save.
	{
		std::ifstream prior(path, std::ios::binary);
		char magic[4]{};
		const auto other = match_mode == MatchMode::Online ? MatchMode::Offline : MatchMode::Online;
		if (prior.read(magic, 4) && std::memcmp(magic, save_magic(other), 4) == 0) return false;
	}
	std::string tmp = path + ".tmp";
	std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
	if (!out) return false;

	const uint32_t version = 4;
	out.write(save_magic(match_mode), 4);
	write_pod(out, version);

	write_pod(out, map_index);
	write_pod(out, map_mode);
	write_pod(out, random_map);
	write_pod(out, ai_level);
	uint32_t speed = logic_gamespeed.load();
	write_pod(out, speed);
	write_pod(out, strategy_ticks);
	write_pod(out, gameover);
	write_pod(out, wonder_team);
	write_pod(out, wonder_ticks);
	write_pod(out, objective_team);
	write_pod(out, objective_ticks);
	write_str(out, campaign_briefing);

	write_pod(out, scn.width);
	write_pod(out, scn.height);
	write_pod(out, scn.popcap);
	write_pod(out, scn.age);
	write_pod(out, scn.seed);
	write_pod(out, scn.villagers);
	uint8_t tt = (uint8_t)scn.type;
	write_pod(out, tt);
	write_res(out, scn.res);
	write_pod(out, scn.fixed_start);
	write_pod(out, scn.explored);
	write_pod(out, scn.all_technologies);
	write_pod(out, scn.cheating);
	write_pod(out, scn.square);
	write_pod(out, scn.wrap);
	write_pod(out, scn.fog_of_war);
	write_pod(out, scn.full_light);
	write_pod(out, campaign_has_enemies);
	uint32_t scn_pcount = (uint32_t)scn.players.size();
	write_pod(out, scn_pcount);
	for (const auto &ps : scn.players) write_ps(out, ps);

	write_pod(out, t.w);
	write_pod(out, t.h);
	write_pod(out, t.seed);
	write_pod(out, t.players);
	write_pod(out, t.wrap);
	uint8_t ttype = (uint8_t)t.type;
	write_pod(out, ttype);
	uint32_t tile_n = (uint32_t)t.tiles.size();
	write_pod(out, tile_n);
	if (tile_n) {
		out.write(reinterpret_cast<const char *>(t.tiles.data()), tile_n * sizeof(tile_t));
		out.write(reinterpret_cast<const char *>(t.hmap.data()), tile_n * sizeof(uint8_t));
		for (size_t i = 0; i < tile_n; ++i) {
			uint8_t b = t.obstructed[i] ? 1 : 0;
			write_pod(out, b);
		}
	}
	uint32_t pc_n = (uint32_t)pc_tiles.size();
	write_pod(out, pc_n);
	if (pc_n) out.write(reinterpret_cast<const char *>(pc_tiles.data()), pc_n);

	uint32_t pcount = (uint32_t)players.size();
	write_pod(out, pcount);
	for (unsigned i = 0; i < pcount; ++i) {
		const Player &p = players[i];
		write_ps(out, p.init);
		write_res(out, p.res);
		write_pod(out, p.development.completed);
		uint32_t proj = (uint32_t)p.development.project;
		write_pod(out, proj);
		write_pod(out, p.development.lab);
		write_pod(out, p.development.age);
		write_pod(out, p.development.gear);
		write_pod(out, p.development.seconds);
		write_pod(out, p.development.equipping);
		write_res(out, p.yield_credit);
		write_pod(out, p.explored_max);
		write_pod(out, p.alive);
		uint8_t pt = (uint8_t)p.type;
		write_pod(out, pt);
		uint32_t fog_n = i < player_fog.size() ? (uint32_t)player_fog[i].size() : 0;
		write_pod(out, fog_n);
		if (fog_n) out.write(reinterpret_cast<const char *>(player_fog[i].data()), fog_n);
	}

	uint32_t ecount = (uint32_t)entities.size();
	write_pod(out, ecount);
	for (const auto &kv : entities) {
		const Entity &e = kv.second;
		write_pod(out, e.ref);
		uint16_t et = (uint16_t)e.type;
		write_pod(out, et);
		write_pod(out, e.playerid);
		write_pod(out, e.x);
		write_pod(out, e.y);
		write_pod(out, e.angle);
		write_pod(out, e.target_ref);
		write_pod(out, e.target_x);
		write_pod(out, e.target_y);
		write_pod(out, e.subimage);
		uint8_t st = (uint8_t)e.state;
		write_pod(out, st);
		write_pod(out, e.xflip);
		write_pod(out, e.autotask);
		write_res(out, e.cargo);
		write_pod(out, e.upgrades);
		uint8_t stn = (uint8_t)e.stance;
		write_pod(out, stn);
		write_pod(out, e.anchor_x);
		write_pod(out, e.anchor_y);
		write_pod(out, e.work_credit);
		write_pod(out, e.build_ticks);
		write_pod(out, e.food_left);
		write_pod(out, e.cooldown);
		write_pod(out, e.convert_progress);
		write_str(out, e.civ_tag);
		uint32_t pass_n = (uint32_t)e.passengers.size();
		write_pod(out, pass_n);
		for (IdPoolRef pr : e.passengers) write_pod(out, pr);
		write_pod(out, e.boarded_in);
		write_pod(out, e.unload_pending);
		write_pod(out, e.unload_x);
		write_pod(out, e.unload_y);
		write_pod(out, e.drop);
		write_pod(out, e.stats.hp);
		write_pod(out, e.stats.maxhp);
		write_pod(out, e.stats.attack);
		write_pod(out, e.stats.attack_bld);
		write_pod(out, e.bonus_range);
		write_pod(out, e.bonus_speed);
	}

	uint32_t qcount = (uint32_t)train_queues.size();
	write_pod(out, qcount);
	for (const auto &kv : train_queues) {
		write_pod(out, kv.first);
		write_pod(out, kv.second.ticks);
		uint32_t ucount = (uint32_t)kv.second.units.size();
		write_pod(out, ucount);
		for (EntityType ut : kv.second.units) {
			uint16_t u = (uint16_t)ut;
			write_pod(out, u);
		}
	}

	// The v1.0.92 reader stops after the queues. Preserve its layout and
	// carry over the extra offline v1.0.80 settings in a tagged trailer.
	if (match_mode == MatchMode::Offline) {
		out.write("DCS1", 4);
		write_pod(out, campaign_loaded);
		write_pod(out, cheat_steroids);
		write_pod(out, nofog_mask);
	}
	out.close();
	// On iOS/Linux rename atomically replaces the slot; never delete the
	// previous save before the new one has been successfully closed.
	return out && std::rename(tmp.c_str(), path.c_str()) == 0;
}

SaveSlotSummary World::peek_save(const std::string &path, MatchMode mode) {
	SaveSlotSummary out;
	std::ifstream in(path, std::ios::binary);
	SaveHeader h;
	if (!in || !read_header(in, mode, h)) return out;
	out.map_index = h.map_index;
	out.map_mode = h.map_mode;
	out.random_map = h.random_map;
	out.width = h.scn.width;
	out.height = h.scn.height;
	out.player_count = h.scn.players.size() - first_player_idx;
	out.civ = h.scn.players[first_player_idx].civ;
	out.exists = true;
	return out;
}

bool World::load_game(const std::string &path) {
	std::ifstream in(path, std::ios::binary);
	return read_save(in, false);
}

// Validate exactly the bytes that will later be installed. No new match,
// simulation, server, or slot write is involved in inspecting a picked file.
bool World::valid_offline_save(const std::string &bytes) {
	std::istringstream in(bytes, std::ios::binary | std::ios::in);
	World preview(MatchMode::Offline);
	return preview.read_save(in, true) && !in.bad() && in.peek() == std::char_traits<char>::eof();
}

bool World::read_save(std::istream &in, bool importing) {
	SaveHeader h;
	if (!in || !read_header(in, match_mode, h, importing)) return false;
	// Scenario settings also represent Nomad (0) and Post-Iron (5);
	// actual development below is always Stone through Iron (1..4).
	if (importing && (h.scn.age < 0 || h.scn.age > 5 || h.speed > unsigned(gamespeed_max / gamespeed_step) ||
	    (h.map_mode == 1 ? h.random_map >= pc_random_map_count : h.map_index >= pc_map_count))) return false;
	map_index = h.map_index;
	map_mode = h.map_mode;
	random_map = h.random_map;
	ai_level = h.ai;
	logic_gamespeed = h.speed;
	strategy_ticks = h.ticks;
	gameover = h.gameover;
	wonder_team = h.wonder_team;
	wonder_ticks = h.wonder_ticks;
	objective_team = h.objective_team;
	objective_ticks = h.objective_ticks;
	campaign_briefing = std::move(h.briefing);
	campaign_loaded = h.campaign;
	campaign_has_enemies = h.enemies;
	cheat_steroids = h.steroids;
	nofog_mask = h.nofog;
	h.scn.owners = std::move(scn.owners);
	scn = std::move(h.scn);
	if (match_mode == MatchMode::Online) scn.cheating = false;

	unsigned tw = 0, th = 0, tseed = 0, tplayers = 0;
	bool twrap = false;
	uint8_t ttype = 0;
	uint32_t tile_n = 0, pc_n = 0;
	if (!read_pod(in, tw) || !read_pod(in, th) || !read_pod(in, tseed) || !read_pod(in, tplayers) ||
	    !read_pod(in, twrap) || !read_pod(in, ttype) || !read_pod(in, tile_n))
		return false;
	if (tw < Terrain::min_size || tw > Terrain::max_size || th < Terrain::min_size || th > Terrain::max_size ||
	    tile_n != size_t(tw) * th)
		return false;
	if (importing && (ttype >= uint8_t(TerrainType::max) || tplayers != scn.players.size())) return false;
	t.resize(tw, th, tseed, tplayers, twrap, (TerrainType)ttype);
	t.tiles.resize(tile_n);
	t.hmap.resize(tile_n);
	t.obstructed.assign(tile_n, false);
	if (!in.read(reinterpret_cast<char *>(t.tiles.data()), tile_n * sizeof(tile_t))) return false;
	if (!in.read(reinterpret_cast<char *>(t.hmap.data()), tile_n * sizeof(uint8_t))) return false;
	for (size_t i = 0; i < tile_n; ++i) {
		uint8_t b = 0;
		if (!read_pod(in, b)) return false;
		if (importing && b > 1) return false;
		t.obstructed[i] = b != 0;
	}
	if (!read_pod(in, pc_n) || (pc_n && pc_n != tile_n)) return false;
	pc_tiles.resize(pc_n);
	if (pc_n && !in.read(reinterpret_cast<char *>(pc_tiles.data()), pc_n)) return false;
	t.mark_pc_fords(pc_tiles);

	uint32_t pcount = 0;
	if (!read_pod(in, pcount) || pcount != scn.players.size()) return false;
	for (const auto &owner : scn.owners)
		if (owner.second >= pcount) return false;
	players.clear();
	player_fog.resize(pcount);
	for (unsigned i = 0; i < pcount; ++i) {
		PlayerSetting ps;
		if (!read_ps(in, ps, importing)) return false;
		players.emplace_back(ps, size_t(tw) * th);
		Player &p = players.back();
		uint32_t proj = 0, fog_n = 0;
		uint8_t pt = 0;
		if (!read_res(in, p.res) || !read_pod(in, p.development.completed) || !read_pod(in, proj) ||
		    !read_pod(in, p.development.lab) || !read_pod(in, p.development.age) ||
		    !read_pod(in, p.development.gear) || !read_pod(in, p.development.seconds) ||
		    !read_pod(in, p.development.equipping) || !read_res(in, p.yield_credit) ||
		    !read_pod(in, p.explored_max) || !read_pod(in, p.alive) || !read_pod(in, pt) ||
		    !read_pod(in, fog_n) || fog_n > tile_n)
			return false;
		if (importing && (p.development.age < 1 || p.development.age > 4 ||
		    proj > unsigned(Upgrade::count) || pt > uint8_t(PlayerType::cpu) ||
		    (fog_n && fog_n != tile_n))) return false;
		p.development.project = (Upgrade)proj;
		p.type = (PlayerType)pt;
		player_fog[i].resize(fog_n);
		if (fog_n && !in.read(reinterpret_cast<char *>(player_fog[i].data()), fog_n)) return false;
		if (importing && std::any_of(player_fog[i].begin(), player_fog[i].end(),
		                             [](uint8_t value) { return value > 2; })) return false;
		if (player_fog[i].size() != tile_n)
			player_fog[i].resize(tile_n, scn.explored ? 2 : 0);
	}

	uint32_t ecount = 0;
	if (!read_pod(in, ecount) || ecount > 100000u) return false;
	entities.clear();
	gate_owners.assign(size_t(t.w) * t.h, 0);
	std::map<IdPoolRef, IdPoolRef> ref_map;
	for (uint32_t i = 0; i < ecount; ++i) {
		IdPoolRef old_ref{};
		EntityType et;
		unsigned pid = 0;
		float x = 0, y = 0, angle = 0;
		if (!read_pod(in, old_ref) || !read_entity_type(in, h.legacy, et) ||
		    !read_pod(in, pid) || pid >= pcount || !read_pod(in, x) || !read_pod(in, y) || !read_pod(in, angle))
			return false;
		if (importing && (old_ref == invalid_ref || ref_map.count(old_ref) || !std::isfinite(x) ||
		    !std::isfinite(y) || !std::isfinite(angle) || x < 0 || y < 0 || x >= tw || y >= th)) return false;
		auto ins = entities.emplace(et, pid, x, y, angle, EntityState::alive);
		Entity &e = ins.first->second;
		ref_map[old_ref] = e.ref;
		uint8_t st = 0, stn = 0;
		uint32_t pass_n = 0;
		if (!read_pod(in, e.target_ref) || !read_pod(in, e.target_x) || !read_pod(in, e.target_y) ||
		    !read_pod(in, e.subimage) || !read_pod(in, st) || !read_pod(in, e.xflip) || !read_pod(in, e.autotask) ||
		    !read_res(in, e.cargo) || !read_pod(in, e.upgrades) || !read_pod(in, stn) ||
		    !read_pod(in, e.anchor_x) || !read_pod(in, e.anchor_y) || !read_pod(in, e.work_credit) ||
		    !read_pod(in, e.build_ticks) || !read_pod(in, e.food_left) || !read_pod(in, e.cooldown) ||
		    !read_pod(in, e.convert_progress) || !read_str(in, e.civ_tag) || !read_pod(in, pass_n) || pass_n > 16)
			return false;
		if (importing && (st > uint8_t(EntityState::garrisoned) || stn > uint8_t(UnitStance::stand_ground) ||
		    !std::isfinite(e.target_x) || !std::isfinite(e.target_y) || !std::isfinite(e.subimage))) return false;
		e.state = (EntityState)st;
		e.stance = (UnitStance)stn;
		e.passengers.resize(pass_n);
		for (uint32_t j = 0; j < pass_n; ++j)
			if (!read_pod(in, e.passengers[j])) return false;
		if (!read_pod(in, e.boarded_in) || !read_pod(in, e.unload_pending) || !read_pod(in, e.unload_x) ||
		    !read_pod(in, e.unload_y) || !read_pod(in, e.drop) ||
		    !read_pod(in, e.stats.hp) || !read_pod(in, e.stats.maxhp) ||
		    !read_pod(in, e.stats.attack) || !read_pod(in, e.stats.attack_bld))
			return false;
		if (!h.legacy) {
			if (!read_pod(in, e.bonus_range) || !read_pod(in, e.bonus_speed)) return false;
		}
		if (importing && !std::isfinite(e.bonus_speed)) return false;
		if (e.type == EntityType::gate && e.is_alive() && !e.is_constructing())
			set_gate(int(std::round(e.x)), int(std::round(e.y)), e.playerid);
		players.at(e.playerid).new_entity(e);
		if (h.legacy && campaign_loaded && pid > first_player_idx && !is_objective(et) &&
		    players[pid].init.team != players[first_player_idx].init.team)
			campaign_has_enemies = true;
	}

	auto remap = [&](IdPoolRef r) -> IdPoolRef {
		auto it = ref_map.find(r);
		return it != ref_map.end() ? it->second : invalid_ref;
	};
	for (auto &kv : entities) {
		Entity &e = kv.second;
		e.target_ref = remap(e.target_ref);
		e.drop = remap(e.drop);
		e.boarded_in = remap(e.boarded_in);
		for (auto &pr : e.passengers) pr = remap(pr);
		if ((e.state == EntityState::attack || e.state == EntityState::attack_follow) && e.target_ref == invalid_ref)
			e.state = EntityState::alive;
	}
	for (auto &p : players) p.development.lab = remap(p.development.lab);

	uint32_t qcount = 0;
	if (!read_pod(in, qcount) || qcount > 10000u) return false;
	train_queues.clear();
	for (uint32_t i = 0; i < qcount; ++i) {
		IdPoolRef old_b{};
		unsigned qticks = 0;
		uint32_t ucount = 0;
		if (!read_pod(in, old_b) || !read_pod(in, qticks) || !read_pod(in, ucount) || ucount > 16) return false;
		TrainQueue tq;
		tq.ticks = qticks;
		for (uint32_t j = 0; j < ucount; ++j) {
			EntityType u;
			if (!read_entity_type(in, h.legacy, u)) return false;
			tq.units.push_back(u);
		}
		IdPoolRef new_b = remap(old_b);
		if (new_b != invalid_ref) train_queues[new_b] = std::move(tq);
	}

	if (!h.legacy && match_mode == MatchMode::Offline && in.peek() != std::char_traits<char>::eof()) {
		char tag[4]{};
		if (!in.read(tag, 4) || std::memcmp(tag, "DCS1", 4) != 0 || !read_pod(in, campaign_loaded) ||
		    !read_pod(in, cheat_steroids) || !read_pod(in, nofog_mask)) return false;
	}
	land_regions.clear();
	dirty_entities.clear();
	spawned_entities.clear();
	died_entities.clear();
	killed_entities.clear();
	return true;
}

} // namespace aoe
