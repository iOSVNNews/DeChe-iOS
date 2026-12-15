#include "../localization.hpp"
#include "../server.hpp"
#ifdef BB_IOS
#include "bb_diagnostics.hpp"
#include <stdexcept>
#endif

#include "../legacy/legacy.hpp"

namespace aoe {

const Peer *Server::try_peer(IdPoolRef ref) {
	std::lock_guard<std::mutex> lk(m_peers);
	Peer p(refs.at(ref).sock, "", "", false);

	auto it = peers.find(p);
	if (it == peers.end())
		return nullptr;

	return &it->first;
}

ClientInfo &Server::get_ci(IdPoolRef ref) {
	Peer p(refs.at(ref).sock, "", "", false);
	return peers.at(p);
}

bool Server::process(const Peer &p, NetPkg &pkg, std::deque<uint8_t> &out) {
	pkg.ntoh();

	// TODO for broadcasts, check packet on bogus data if reusing pkg
	switch (pkg.type()) {
		case NetPkgType::set_protocol:
			return chk_protocol(p, out, pkg);
		case NetPkgType::chat_text:
			broadcast(pkg);
			break;
		case NetPkgType::start_game:
			start_game(p);
			break;
		case NetPkgType::set_scn_vars: {
			auto scn = pkg.get_scn_vars();
			return set_scn_vars(p, scn);
		}
		case NetPkgType::set_username:
			return chk_username(p, out, pkg.username());
		case NetPkgType::client_info:
			return process_clientinfo(p, pkg);
		case NetPkgType::playermod: {
			auto cntl = pkg.get_player_control();
			return process_playermod(p, cntl, out);
		}
		case NetPkgType::entity_mod: {
			auto ent = pkg.get_entity_mod();
			return process_entity_mod(p, ent, out);
		}
		case NetPkgType::cam_set: {
			auto cam = pkg.get_cam_set();
			return cam_set(p, cam);
		}
		case NetPkgType::gamespeed_control: {
			auto spd = pkg.get_gamespeed();
			gamespeed_control(p, spd);
			break;
		}
		case NetPkgType::match_cmd:
			return process_match_cmd(p, pkg.get_match_cmd());
		default:
			fprintf(stderr, "bad type: %u\n", (unsigned)pkg.type());
			throw "invalid type";
	}

	return true;
}

IdPoolRef Server::peer2ref(const Peer &p) {
	return peers.at(p).ref;
}

bool Server::cam_set(const Peer &p, NetCamSet &cam) {
	IdPoolRef ref = peer2ref(p);
	w.add_event(ref, WorldEventType::peer_cam_move, EventCameraMove(ref, cam));

	return true;
}

bool Server::process_match_cmd(const Peer &p, const NetMatchCmd &c) {
	IdPoolRef peer = peer2ref(p);
	auto opt_pid = w.ref2idx(peer);
	switch (c.cmd) {
	case MatchCmdType::lobby_cfg: {
		if (!p.is_host) return true;
		unsigned mode = c.a & 0xff, rmap = (c.a >> 8) & 0xff, rsz = (c.a >> 16) & 0xff;
		unsigned midx = c.b & 0xff, lvl = (c.b >> 8) & 0xff, pace = (c.b >> 16) & 0xff;
		(void)rsz;
		configure_match(w.game_root, lvl, midx, int(pace), mode, rmap, w.load_path);
		NetPkg pkg;
		pkg.set_match_cmd(c);
		broadcast(pkg);
		return true;
	}
	case MatchCmdType::cycle_speed:
		if (m_running) cycle_speed();
		return true;
	case MatchCmdType::trade_goods:
		if (opt_pid) select_trade_good(*opt_pid, IdPoolRef(c.a, c.b), c.c);
		return true;
	case MatchCmdType::cycle_stance: {
		if (!opt_pid.has_value()) return true;
		IdPoolRef er(c.a, c.b);
		{
			std::lock_guard<std::mutex> guard(w.m);
			auto *u = w.entities.try_get(er);
			if (!u || !u->is_alive() || u->playerid != *opt_pid) return true;
		}
		cycle_stance(er);
		return true;
	}
	case MatchCmdType::toggle_ally:
		if (opt_pid.has_value()) {
			toggle_ally(*opt_pid, c.a);
			w.send_scores();
		}
		return true;
	case MatchCmdType::tribute:
		if (opt_pid.has_value())
			tribute(*opt_pid, c.a, c.b, int(c.c));
		return true;
	case MatchCmdType::cheat:
		// The offline HUD calls the local world directly. No peer can submit cheats.
		if (opt_pid.has_value()) {
			NetPkg ack;
			ack.set_chat_text(invalid_ref, tr("Không thể dùng cheat qua mạng"));
			send(p, ack);
		}
		return true;
	}
	return true;
}

void Server::gamespeed_control(const Peer &p, const NetGamespeedControl &control) {
	IdPoolRef ref = peer2ref(p);
	w.add_event(ref, WorldEventType::gamespeed_control, control);
}

void Server::start_game(const Peer &p) {
	if (!active() || m_running || !p.is_host)
		return;

	// only start if all clients are ready
	lock lk(m_peers);

	bool ready = true;

	for (auto kv : peers) {
		ClientInfo &ci = kv.second;
		if (!(ci.flags & (unsigned)ClientInfoFlags::ready)) {
			ready = false;
			break;
		}
	}

	if (!ready) {
		NetPkg pkg;
		pkg.set_chat_text(invalid_ref, "Click \"I\'m ready!\" so the game can start");
		broadcast(pkg);
		return;
	}

	if (simulation_thread.joinable()) simulation_thread.join();
#ifdef BB_IOS
	bb::diag::record(bb::diag::players_ready);
#endif
	m_match_failed = false;
	m_running = true;
	simulation_thread = std::thread([this]() {
		try { w.eventloop(*this, nullptr); }
		catch (const std::exception &err) {
#ifdef BB_IOS
			bb::diag::record(dynamic_cast<const std::out_of_range *>(&err)
				? bb::diag::simulation_range_error : bb::diag::simulation_error);
#endif
			fprintf(stderr, "simulation stopped: %s\n", err.what());
			m_match_failed = true;
		}
		m_running = false;
	});
}

}
