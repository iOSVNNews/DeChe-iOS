#include "../localization.hpp"
#include "../engine/gfx.hpp"
#include "../engine.hpp"
#include "../world/pc_random_maps.hpp"
#include "bb_ios.h"
#include <algorithm>
#include <cstdint>

namespace aoe {

bool Engine::mobile_home_active() const {
	return menu_state == MenuState::init || menu_state == MenuState::start ||
		menu_state == MenuState::singleplayer_menu || menu_state == MenuState::singleplayer_host ||
		menu_state == MenuState::multiplayer_menu || menu_state == MenuState::multiplayer_host ||
		menu_state == MenuState::editor_menu;
}

void Engine::show_mobile_home() {
	ImGuiViewport *vp = ImGui::GetMainViewport();
	const float W = vp->WorkSize.x, H = vp->WorkSize.y, u = H / 600.0f;
	const ImVec2 origin = vp->WorkPos;
	if (!bb_menu_texture) {
		char *base = SDL_GetBasePath();
		std::string path = std::string(base ? base : "./") + "art/main-menu.bmp";
		SDL_free(base);
		SDL_Surface *src = SDL_LoadBMP(path.c_str());
		SDL_Surface *rgba = src ? SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_ABGR8888, 0) : nullptr;
		if (rgba) {
			glGenTextures(1, &bb_menu_texture);
			glBindTexture(GL_TEXTURE_2D, bb_menu_texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rgba->w, rgba->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba->pixels);
			bb_menu_width = rgba->w; bb_menu_height = rgba->h;
			SDL_FreeSurface(rgba);
		} else {
			printf("[ui] cannot load menu art: %s\n", SDL_GetError());
		}
		SDL_FreeSurface(src);
	}
	ImGui::SetNextWindowPos(origin);
	ImGui::SetNextWindowSize(vp->WorkSize);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
	ImGui::Begin("##mobile-home", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground);
	ImDrawList *dl = ImGui::GetWindowDrawList();
	ImVec2 end(origin.x + W, origin.y + H);
	dl->AddRectFilled(origin, end, IM_COL32(28, 16, 9, 255));
	if (bb_menu_texture) {
		// Cover the viewport, anchoring the logo to the top on wide iPhones.
		float scale = std::max(W / bb_menu_width, H / bb_menu_height);
		float visible_x = W / (bb_menu_width * scale), visible_y = H / (bb_menu_height * scale);
		dl->AddImage((ImTextureID)(intptr_t)bb_menu_texture, origin, end,
			ImVec2((1 - visible_x) * 0.5f, 0), ImVec2((1 + visible_x) * 0.5f, visible_y));
	}
	const float bw = std::min(400 * u, W - 100 * u), bh = 68 * u, gap = 14 * u;
	const float x = origin.x + (W - bw) / 2, y = origin.y + H * 0.44f;
	const bool busy = bb_loading_data || bb_quick_stage != 0;
	ImFont *font = fnt.copper.fnt ? fnt.copper.fnt : ImGui::GetFont();
	auto text = [&](const char *label, float size, ImVec2 at, ImU32 color) {
		dl->AddText(font, size * u, at, color, label);
	};
	auto menu_button = [&](const char *id, const char *label, int row, bool primary, bool enabled, const char *tag = nullptr) {
		ImVec2 a(x, y + row * (bh + gap)), b(x + bw, a.y + bh);
		ImGui::SetCursorScreenPos(a);
		ImGui::BeginDisabled(!enabled);
		bool clicked = ImGui::InvisibleButton(id, ImVec2(bw, bh));
		bool hover = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
		ImGui::EndDisabled();
		ImU32 rim = primary ? IM_COL32(238, 194, 115, 255) : IM_COL32(172, 132, 77, 235);
		dl->AddRectFilled(ImVec2(a.x, a.y + 5 * u), ImVec2(b.x, b.y + 5 * u), IM_COL32(0, 0, 0, 115), 7 * u);
		dl->AddRectFilled(a, b, held ? IM_COL32(104, 62, 24, 250) : hover ? IM_COL32(81, 49, 25, 245) : IM_COL32(24, 17, 13, 230), 7 * u);
		dl->AddRect(a, b, rim, 7 * u, 0, primary ? 2.0f * u : 1.2f * u);
		dl->AddLine(ImVec2(a.x + 12 * u, a.y + 3 * u), ImVec2(b.x - 12 * u, a.y + 3 * u), IM_COL32(255, 221, 157, primary ? 110 : 45), u);
		float fs = (primary ? 25 : 22) * u;
		ImVec2 ts = font->CalcTextSizeA(fs, 1e6f, 0, label);
		ImVec2 at(a.x + (bw - ts.x) / 2, a.y + (bh - ts.y) / 2);
		if (tag) at.x = a.x + 28 * u;
		dl->AddText(font, fs, ImVec2(at.x + u, at.y + u), IM_COL32(0, 0, 0, 220), label);
		dl->AddText(font, fs, at, enabled ? IM_COL32(255, 233, 191, 255) : IM_COL32(186, 164, 131, 255), label);
		if (tag) {
			ImVec2 ts2 = font->CalcTextSizeA(15 * u, 1e6f, 0, tag);
			float tx = b.x - ts2.x - 25 * u;
			dl->AddRectFilled(ImVec2(tx - 10 * u, a.y + 22 * u), ImVec2(b.x - 15 * u, b.y - 22 * u), IM_COL32(161, 119, 57, 50), 4 * u);
			text(tag, 15, ImVec2(tx, a.y + (bh - ts2.y) / 2), IM_COL32(207, 174, 122, 255));
		}
		return clicked;
	};
	if (menu_button("##play", bb_quick_stage ? tr("Đang vào trận...") : tr("CHƠI NGAY"), 0, true, assets_good && !busy)) {
		sp_player_ui_count = cfg.opponents + 1; sp_player_count = sp_player_ui_count + 1;
		sfx.play_sfx(SfxId::ui_click);
		bb_quick_game();
	}
	const bool in_lobby = menu_state == MenuState::multiplayer_menu || menu_state == MenuState::multiplayer_host;
	int save_count = 0;
	if (!in_lobby) {
		for (int s = 1; s <= bb::max_save_slots; ++s) if (bb::has_save_game(s)) ++save_count;
	}
	bool has_save = save_count != 0;
	std::string save_tag = has_save ? (std::to_string(std::max(1, save_count)) + tr("/12 ô")) : tr("Chưa lưu");
	if (menu_button("##continue", tr("TIẾP TỤC TRẬN"), 1, false, assets_good && !busy && has_save, save_tag.c_str())) {
		sfx.play_sfx(SfxId::ui_click);
		ImGui::OpenPopup(tr("Chọn ô lưu trận##home"));
	}
	if (menu_button("##settings", tr("CÀI ĐẶT"), 2, false, true)) ImGui::OpenPopup(tr("Cài đặt##home"));
	{
		float y3 = y + 3 * (bh + gap), h3 = 52 * u;
		ImVec2 a(x, y3), b(x + bw, y3 + h3);
		ImGui::SetCursorScreenPos(a);
		bool online_ok = assets_good && !busy;
		ImGui::BeginDisabled(!online_ok);
		bool clicked = ImGui::InvisibleButton("##online", ImVec2(bw, h3));
		bool hover = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
		ImGui::EndDisabled();
		dl->AddRectFilled(ImVec2(a.x, a.y + 4 * u), ImVec2(b.x, b.y + 4 * u), IM_COL32(0, 0, 0, 115), 7 * u);
		dl->AddRectFilled(a, b, held ? IM_COL32(104, 62, 24, 250) : hover ? IM_COL32(81, 49, 25, 245) : IM_COL32(28, 36, 48, 232), 7 * u);
		dl->AddRect(a, b, IM_COL32(126, 186, 224, 235), 7 * u, 0, 1.4f * u);
		const char *olbl = tr("CHƠI ONLINE / LAN");
		float fs = 20 * u;
		ImVec2 ts = font->CalcTextSizeA(fs, 1e6f, 0, olbl);
		ImVec2 at(a.x + (bw - ts.x) / 2, a.y + (h3 - ts.y) / 2);
		dl->AddText(font, fs, ImVec2(at.x + u, at.y + u), IM_COL32(0, 0, 0, 220), olbl);
		dl->AddText(font, fs, at, online_ok ? IM_COL32(226, 244, 255, 255) : IM_COL32(150, 160, 170, 255), olbl);
		if (clicked) {
			sfx.play_sfx(SfxId::ui_click);
			next_menu_state = MenuState::multiplayer_menu;
		}
	}

	std::string error;
	{ std::lock_guard<std::mutex> lk(m_async); error = bb_data_error; }
	const char *status = busy ? (bb_quick_stage ? tr("Đang vào trận...") : tr("Đang chuẩn bị dữ liệu...")) : nullptr;
	if (!error.empty()) status = tr("Không nạp được dữ liệu · Mở Cài đặt để thử lại");
	if (status) {
		ImVec2 ts = font->CalcTextSizeA(15 * u, 1e6f, 0, status);
		text(status, 15, ImVec2(origin.x + (W - ts.x) / 2, y - 24 * u), IM_COL32(255, 224, 175, 255));
	}

	// Mobile Online / LAN Hub & Lobby Overlays
	static bool lobby_synced = false;
	static SaveSlotSummary host_resume;
	if (menu_state != MenuState::multiplayer_host || !server.get()) lobby_synced = false;
	if (menu_state == MenuState::multiplayer_menu || (menu_state == MenuState::multiplayer_host && bb_quick_stage == 0)) {
		float px = origin.x + 28 * u, py = origin.y + 16 * u, pw = W - 56 * u, ph = H - 32 * u;
		dl->AddRectFilled(origin, end, IM_COL32(10, 8, 6, 175));
		ImGui::SetNextWindowPos(ImVec2(px, py));
		ImGui::SetNextWindowSize(ImVec2(pw, ph));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.09f, 0.07f, 0.055f, 0.96f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.86f, 0.72f, 0.47f, 0.90f));
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.17f, 0.11f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.42f, 0.27f, 0.13f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.67f, 0.43f, 0.19f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.16f, 0.12f, 0.09f, 1.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.8f * u);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8 * u);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6 * u);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * u, 14 * u));
		ImGui::PushFont(font);
		if (ImGui::Begin("##mobile-mp-panel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
			static char name_buf[40]{};
			if (!name_buf[0]) {
				std::string init_name = username.empty() ? "Player" : username;
				snprintf(name_buf, sizeof name_buf, "%s", init_name.c_str());
			}
			static std::string mp_notice;
			std::string my_ip = bb::local_ip();
			if (menu_state == MenuState::multiplayer_menu) {
				ImGui::TextColored(ImVec4(0.88f, 0.75f, 0.48f, 1.0f),
					tr("CHƠI ONLINE / WI-FI LAN   ·   IP MÁY BẠN: %s   ·   PORT: %u"), my_ip.c_str(), unsigned(connection_port));
				ImGui::Separator();
				ImGui::Spacing();
				float col_w = (ImGui::GetContentRegionAvail().x - 16 * u) * 0.5f;
				if (ImGui::BeginChild("##mp-left", ImVec2(col_w, -56 * u), true)) {
					ImGui::TextUnformatted(tr("Hồ sơ & Tạo phòng"));
					ImGui::SetNextItemWidth(-1);
					if (ImGui::InputText("##mp_name", name_buf, sizeof name_buf)) {
						std::string clean(name_buf);
						clean.erase(std::remove(clean.begin(), clean.end(), ':'), clean.end());
						username = clean;
					}
					ImGui::TextColored(ImVec4(0.78f, 0.72f, 0.62f, 1.0f), tr("Tên người chơi (không chứa dấu ':')"));
					ImGui::Spacing();
					ImGui::SetNextItemWidth(160 * u);
					ImGui::InputScalar(tr("Cổng (Port)"), ImGuiDataType_U16, &connection_port);
					if (!connection_port) connection_port = 32768;
					ImGui::Spacing();
					bool has_name = false;
					for (unsigned char ch : username) if (ch > ' ') { has_name = true; break; }
					bool can_host = has_name && ui_tasks.size() == 0;
					ImGui::BeginDisabled(!can_host);
					ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.62f, 0.39f, 0.14f, 1.0f));
					if (ImGui::Button(tr("TẠO PHÒNG MỚI (HOST)"), ImVec2(-1, 52 * u))) {
						sfx.play_sfx(SfxId::ui_click);
						mp_notice.clear();
						host_resume = {};
						start_server(connection_port);
					}
					ImGui::PopStyleColor();
					ImGui::SetNextItemWidth(-1);
					if (ImGui::BeginCombo("##resume-online", tr("TẠO PHÒNG TỪ TRẬN ONLINE ĐÃ LƯU"))) {
						bool found = false;
						for (int s = 1; s <= bb::max_save_slots; ++s) {
							auto meta = World::peek_save(bb::online_save_game_path(s), MatchMode::Online);
							if (!meta.exists || !meta.player_count) continue;
							found = true;
							char label[128];
							snprintf(label, sizeof label, tr("Ô #%d  ·  %ux%u  ·  %u người"), s, meta.width, meta.height, meta.player_count);
							if (ImGui::Selectable(label)) {
								mp_notice.clear();
								host_resume = meta;
								start_server(connection_port, MatchMode::Online, s);
							}
						}
						if (!found) ImGui::TextDisabled(tr("Máy chủ này chưa có trận online đã lưu."));
						ImGui::EndCombo();
					}
					ImGui::EndDisabled();
					ImGui::Spacing();
					ImGui::TextWrapped(tr("Mẹo: Nếu chơi qua Wi-Fi/Hotspot chung, máy kia sẽ tự thấy phòng bên phải. Nếu chơi từ xa qua Internet/ZeroTier/Radmin, nhập IP hoặc tên miền rồi bấm Kết nối."));
					ImGui::Spacing();
					ImGui::TextUnformatted(tr("Kết nối thủ công (IP / Tên miền / ZeroTier)"));
					ImGui::SetNextItemWidth(-1);
					ImGui::InputTextWithHint("##join_host", tr("VD: 192.168.1.10 hoặc play.domain.com"), connection_host, sizeof connection_host);
					ImGui::BeginDisabled(!can_host);
					if (ImGui::Button(tr("KẾT NỐI TRỰC TIẾP"), ImVec2(-1, 46 * u))) {
						if (!connection_host[0]) multiplayer_set_localhost();
						sfx.play_sfx(SfxId::ui_click);
						mp_notice.clear();
						start_client(connection_host, connection_port);
					}
					ImGui::EndDisabled();
				}
				ImGui::EndChild();
				ImGui::SameLine();
				if (ImGui::BeginChild("##mp-right", ImVec2(0, -56 * u), true)) {
					ImGui::TextColored(ImVec4(0.62f, 0.85f, 1.0f, 1.0f), tr("Phòng đang mở trên Wi-Fi / LAN (UDP 32769)"));
					ImGui::Separator();
					auto rooms = bb::poll_lan_rooms();
					if (rooms.empty()) {
						ImGui::Spacing();
						ImGui::TextColored(ImVec4(0.75f, 0.72f, 0.65f, 1.0f), tr("Đang quét phòng cùng mạng Wi-Fi..."));
					}
					for (size_t ri = 0; ri < rooms.size(); ++ri) {
						const auto &r = rooms[ri];
						ImGui::PushID(int(ri));
						const char *mname = r.map_mode == 1 ? "Random" : r.map_mode == 2 ? tr("Chiến dịch") : tr("Địa hình");
						char rlbl[160];
						snprintf(rlbl, sizeof rlbl, tr("%s · %s:%u · %u/%u người · %s"),
							r.host_name.c_str(), r.ip.c_str(), unsigned(r.port), r.players, r.max_players, mname);
						ImGui::TextWrapped("%s", rlbl);
						if (ImGui::Button(tr("VÀO PHÒNG NÀY"), ImVec2(-1, 40 * u))) {
							sfx.play_sfx(SfxId::ui_click);
							snprintf(connection_host, sizeof connection_host, "%s", r.ip.c_str());
							connection_port = r.port;
							start_client(connection_host, connection_port);
						}
						ImGui::Separator();
						ImGui::PopID();
					}
				}
				ImGui::EndChild();
				if (ImGui::Button(tr("Quay lại màn hình chính"), ImVec2(240 * u, 44 * u))) {
					sfx.play_sfx(SfxId::ui_click);
					next_menu_state = MenuState::start;
				}
			} else {
				// Multiplayer Lobby (multiplayer_host)
				ScenarioSettings &scn = cv.scn;
				auto *srv = dynamic_cast<Server *>(server.get());
				const bool is_host = srv && srv->online();
				const bool resuming = is_host && host_resume.exists;
				auto *rc = dynamic_cast<Client *>(client.get());
				if (is_host && !lobby_synced && client && client->connected() && cv.me != invalid_ref) {
					lobby_synced = true;
					unsigned n = resuming ? host_resume.player_count + 1 : std::clamp<unsigned>(unsigned(cfg.opponents + 2), 3u, MAX_PLAYERS);
					client->send_players_resize(n);
					ScenarioSettings init_scn = scn;
					init_scn.width = init_scn.height = uint32_t(cfg.map_tiles());
					init_scn.fixed_start = false;
					init_scn.explored = cfg.reveal_map;
					init_scn.fog_of_war = cfg.fog_of_war;
					init_scn.full_light = cfg.full_light;
					init_scn.cheating = false;
					if (resuming) {
						init_scn.width = host_resume.width;
						init_scn.height = host_resume.height;
					}
					if (cfg.death_match) init_scn.res = Resources(20000, 20000, 10000, 5000);
					else if (cfg.rich_start) init_scn.res = Resources(800, 800, 300, 300);
					client->send_scn_vars(init_scn);
					unsigned p1_col = (cfg.player_color >= 1 && cfg.player_color <= 8) ? unsigned(cfg.player_color) : 1u;
					unsigned ncol = 1u;
					for (unsigned si = 1; si < n; ++si) {
						if (!old_lang.civ_names.empty())
							client->send_set_player_civ(si, unsigned((cfg.civilization + int(si) - 1) % old_lang.civ_names.size()));
						unsigned col = (si == 1) ? p1_col : ncol;
						if (si > 1) {
							if (col == p1_col) col = ++ncol > 8 ? 1u : ncol;
							++ncol; if (ncol == p1_col) ++ncol; if (ncol > 8) ncol = 1;
						}
						client->send_set_player_color(si, col);
						unsigned tm = si;
						if (cfg.team_mode == 1) tm = 1u + ((si - 1u) & 1u);
						else if (cfg.team_mode == 2) tm = 1u + ((si - 1u) % 3u);
						else if (cfg.team_mode == 3) tm = 1u + ((si - 1u) % 4u);
						else if (cfg.team_mode == 5) tm = unsigned(std::clamp(cfg.custom_teams[(si - 1u) % 8u], 1, 8));
						client->send_set_player_team(si, tm);
					}
					client->claim_player(1);
					NetMatchCmd mc;
					mc.cmd = MatchCmdType::lobby_cfg;
					mc.a = unsigned(cfg.map_mode) | (unsigned(cfg.random_map) << 8) | (unsigned(cfg.random_size) << 16);
					mc.b = unsigned(cfg.map_size) | (unsigned(cfg.difficulty) << 8) | (unsigned(cfg.pace) << 16);
					client->send_match_cmd(mc);
				}
				if (is_host)
					bb::advertise_lan(true, username, connection_port,
						unsigned(std::max<size_t>(1, scn.players.size()) - 1), MAX_PLAYERS - 1, unsigned(cfg.map_mode));
				ImGui::TextColored(ImVec4(0.88f, 0.75f, 0.48f, 1.0f),
					is_host ? tr("PHÒNG CHỜ ONLINE / LAN (CHỦ PHÒNG)   ·   IP: %s:%u   ·   Đã kết nối: %zu")
					        : tr("PHÒNG CHỜ ONLINE / LAN (ĐÃ VÀO PHÒNG: %s:%u)"),
					my_ip.c_str(), unsigned(connection_port), rc ? rc->peers_snapshot().size() : 1);
				ImGui::Separator();
				float left_w = ImGui::GetContentRegionAvail().x * 0.58f;
				if (ImGui::BeginChild("##lobby-players", ImVec2(left_w, -56 * u), true)) {
					unsigned slot_count = unsigned(std::max<size_t>(1, scn.players.size()) - 1);
					ImGui::Text(tr("Số ô người chơi / AI: %u"), slot_count);
					if (is_host && !multiplayer_ready && !resuming) {
						ImGui::SameLine();
						if (ImGui::Button("-##p", ImVec2(34 * u, 28 * u)) && slot_count > 1) {
							client->send_players_resize(slot_count);
							scn.players.resize(slot_count);
						}
						ImGui::SameLine();
						if (ImGui::Button("+##p", ImVec2(34 * u, 28 * u)) && slot_count < MAX_PLAYERS - 1) {
							client->send_players_resize(slot_count + 2);
							scn.players.resize(slot_count + 2);
						}
					}
					ImGui::Separator();
					unsigned my_slot = 0;
					if (auto oit = scn.owners.find(cv.me); oit != scn.owners.end()) my_slot = oit->second;
					static int civ_pick_slot = -1;
					static int color_pick_slot = -1;
					const ImVec4 pcols[9] = {
						ImVec4(0.5f,0.5f,0.5f,1),
						ImVec4(0.39f,0.76f,1.0f,1), ImVec4(1.0f,0.37f,0.28f,1), ImVec4(1.0f,0.90f,0.28f,1),
						ImVec4(0.77f,0.53f,1.0f,1), ImVec4(1.0f,0.62f,0.26f,1), ImVec4(0.27f,0.92f,0.70f,1),
						ImVec4(1.0f,0.61f,0.79f,1), ImVec4(0.96f,0.96f,0.96f,1)
					};
					const char *cnames_vi[9] = {tr("Tự động"), "Xanh", tr("Đỏ"), tr("Vàng"), tr("Tím"), "Cam", tr("Ngọc"), tr("Hồng"), tr("Trắng")};
					const auto &cnames = old_lang.civ_names;
					for (unsigned i = 1; i < scn.players.size(); ++i) {
						ImGui::PushID(int(i));
						PlayerSetting &ps = scn.players[i];
						std::string owner_name;
						for (const auto &okv : scn.owners) {
							if (okv.second != i) continue;
							if (okv.first == cv.me) { owner_name = tr("Bạn"); break; }
							if (rc) {
								auto pm = rc->peers_snapshot();
								auto pit = pm.find(okv.first);
								if (pit != pm.end()) owner_name = pit->second.username;
							}
							if (owner_name.empty()) owner_name = tr("Người chơi");
						}
						if (i == my_slot) {
							if (ImGui::Button(tr("Bỏ"), ImVec2(52 * u, 32 * u))) client->claim_player(0);
						} else if (owner_name.empty()) {
							if (ImGui::Button(tr("Nhận"), ImVec2(52 * u, 32 * u))) client->claim_player(i);
						} else {
							ImGui::BeginDisabled(true);
							ImGui::Button(tr("Đã có"), ImVec2(52 * u, 32 * u));
							ImGui::EndDisabled();
						}
						ImGui::SameLine();
						unsigned col_idx = (ps.color >= 1 && ps.color <= 8) ? ps.color : ((i - 1) % 8 + 1);
						ImGui::BeginDisabled(resuming || multiplayer_ready || (!is_host && i != my_slot));
						ImGui::PushStyleColor(ImGuiCol_Button, pcols[col_idx]);
						ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.05f, 0.05f, 1.0f));
						if (ImGui::Button((std::string("#") + std::to_string(col_idx) + "##col").c_str(), ImVec2(36 * u, 32 * u))) {
							color_pick_slot = int(i);
							ImGui::OpenPopup(tr("Chọn màu##mp"));
						}
						ImGui::PopStyleColor(2);
						ImGui::EndDisabled();
						ImGui::SameLine();
						ImGui::Text("%-10s", owner_name.empty() ? tr("(AI máy)") : owner_name.c_str());
						ImGui::SameLine();
						std::string cname = !cnames.empty() ? cnames[unsigned(ps.civ) % cnames.size()] : "Random";
						ImGui::BeginDisabled(resuming || multiplayer_ready || (!is_host && i != my_slot));
						if (ImGui::Button((cname + "##civ").c_str(), ImVec2(114 * u, 32 * u))) {
							civ_pick_slot = int(i);
							ImGui::OpenPopup(tr("Chọn văn minh##mp"));
						}
						ImGui::EndDisabled();
						ImGui::SameLine();
						unsigned tm = std::max(1u, ps.team);
						ImGui::BeginDisabled(resuming || multiplayer_ready || (!is_host && i != my_slot));
						if (ImGui::Button("-##t", ImVec2(26 * u, 32 * u)) && tm > 1) client->send_set_player_team(i, tm - 1);
						ImGui::SameLine();
						ImGui::Text(tr("Đ%u"), tm);
						ImGui::SameLine();
						if (ImGui::Button("+##t", ImVec2(26 * u, 32 * u)) && tm < MAX_PLAYERS - 1) client->send_set_player_team(i, tm + 1);
						ImGui::EndDisabled();
						ImGui::PopID();
					}
					if (ImGui::BeginPopupModal(tr("Chọn màu##mp"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
						for (unsigned ci = 1; ci <= 8; ++ci) {
							if ((ci - 1) % 4) ImGui::SameLine();
							ImGui::PushStyleColor(ImGuiCol_Button, pcols[ci]);
							ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.05f, 0.05f, 1.0f));
							if (ImGui::Button((std::to_string(ci) + " · " + cnames_vi[ci]).c_str(), ImVec2(120 * u, 40 * u))) {
								if (color_pick_slot > 0 && color_pick_slot < int(scn.players.size()))
									client->send_set_player_color(unsigned(color_pick_slot), ci);
								ImGui::CloseCurrentPopup();
							}
							ImGui::PopStyleColor(2);
						}
						if (ImGui::Button(tr("Đóng"), ImVec2(-1, 36 * u))) ImGui::CloseCurrentPopup();
						ImGui::EndPopup();
					}
					if (ImGui::BeginPopupModal(tr("Chọn văn minh##mp"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
						for (unsigned ci = 0; ci < cnames.size(); ++ci) {
							if (ci % 4) ImGui::SameLine();
							if (ImGui::Button(cnames[ci].c_str(), ImVec2(140 * u, 42 * u))) {
								if (civ_pick_slot > 0 && civ_pick_slot < int(scn.players.size()))
									client->send_set_player_civ(unsigned(civ_pick_slot), ci);
								ImGui::CloseCurrentPopup();
							}
						}
						if (ImGui::Button(tr("Đóng"), ImVec2(-1, 40 * u))) ImGui::CloseCurrentPopup();
						ImGui::EndPopup();
					}
				}
				ImGui::EndChild();
				ImGui::SameLine();
				if (ImGui::BeginChild("##lobby-cfg", ImVec2(0, -56 * u), true)) {
					if (resuming) {
						ImGui::TextWrapped(tr("Chơi tiếp trận trên máy chủ. Chọn lại ô người chơi. Bản đồ, quân và đội sẽ theo bản lưu. Cheat: Tắt."));
					} else if (is_host && !locked_settings()) {
						const char *mmodes[] = {tr("Địa hình"), "Random Map", tr("Chiến dịch")};
						int mm = cfg.map_mode % 3;
						bool changed_cfg = false, changed_vars = false;
						for (int k = 0; k < 3; ++k) {
							if (k) ImGui::SameLine();
							ImGui::PushStyleColor(ImGuiCol_Button, mm == k ? ImVec4(0.61f, 0.36f, 0.13f, 1.0f) : ImVec4(0.20f, 0.14f, 0.10f, 1.0f));
							if (ImGui::Button(mmodes[k], ImVec2((ImGui::GetContentRegionAvail().x - 16 * u) / 3, 30 * u))) {
								cfg.map_mode = k; changed_cfg = true;
							}
							ImGui::PopStyleColor();
						}
						if (cfg.map_mode == 1) {
							const auto &rm = pc_random_maps[unsigned(cfg.random_map) % pc_random_map_count];
							if (ImGui::Button((std::string("Random: ") + tr(rm.title)).c_str(), ImVec2(ImGui::GetContentRegionAvail().x * 0.68f, 30 * u))) {
								cfg.random_map = (cfg.random_map + 1) % pc_random_map_count;
								changed_cfg = true;
							}
							ImGui::SameLine();
							const char *szlbl[] = {"72", "120", "168", "250"};
							if (ImGui::Button((std::string(szlbl[unsigned(cfg.random_size) % 4]) + "##rmsz").c_str(), ImVec2(-1, 30 * u))) {
								cfg.random_size = (cfg.random_size + 1) % 4;
								changed_cfg = true;
							}
						} else {
							const auto &mp = pc_maps[unsigned(cfg.map_size) % pc_map_count];
							if (ImGui::Button((std::string(tr("Bản đồ: ")) + mp.title).c_str(), ImVec2(-1, 30 * u))) {
								cfg.map_size = (cfg.map_size + 1) % pc_map_count;
								changed_cfg = true;
							}
						}
						{
							const char *tp[] = {tr("Tự do"), tr("2 Đội"), tr("3 Đội"), tr("4 Đội")};
							float bw3 = (ImGui::GetContentRegionAvail().x - 18 * u) / 4;
							for (int k = 0; k < 4; ++k) {
								if (k) ImGui::SameLine();
								if (ImGui::Button(tp[k], ImVec2(bw3, 26 * u))) {
									for (unsigned si = 1; si < scn.players.size(); ++si) {
										unsigned tm = k == 0 ? si : k == 1 ? (1u + ((si - 1u) & 1u)) : k == 2 ? (1u + ((si - 1u) % 3u)) : (1u + ((si - 1u) % 4u));
										client->send_set_player_team(si, tm);
									}
								}
							}
						}
						changed_vars |= ImGui::Checkbox(tr("Sương mù"), &scn.fog_of_war);
						ImGui::SameLine();
						changed_vars |= ImGui::Checkbox(tr("Mở map"), &scn.explored);
						ImGui::SameLine();
						changed_vars |= ImGui::Checkbox(tr("Sáng toàn phần"), &scn.full_light);
						ImGui::TextUnformatted(tr("Cheat: Tắt"));
						ImGui::SameLine();
						if (ImGui::Button(scn.res.food >= 2000 ? tr("Vốn: Death Match") : tr("Vốn: Chuẩn"), ImVec2(-1, 28 * u))) {
							scn.res = scn.res.food >= 2000 ? Resources(200, 200, 0, 0) : Resources(20000, 20000, 10000, 5000);
							changed_vars = true;
						}
						if (changed_cfg) {
							scn.width = scn.height = uint32_t(cfg.map_tiles());
							cfg.save(cfg.path.empty() ? "config.ini" : cfg.path);
							NetMatchCmd mc;
							mc.cmd = MatchCmdType::lobby_cfg;
							mc.a = unsigned(cfg.map_mode) | (unsigned(cfg.random_map) << 8) | (unsigned(cfg.random_size) << 16);
							mc.b = unsigned(cfg.map_size) | (unsigned(cfg.difficulty) << 8) | (unsigned(cfg.pace) << 16);
							client->send_match_cmd(mc);
							changed_vars = true;
						}
						if (changed_vars) client->send_scn_vars(scn);
					} else {
						const char *mname = gv.hud.map_mode == 1 ? "Random Map" : gv.hud.map_mode == 2 ? tr("Chiến dịch") : tr("Địa hình PC");
						ImGui::Text(tr("Kiểu bản đồ: %s (%ux%u)"), mname, scn.width, scn.height);
						ImGui::Text(tr("Sương mù: %s · Mở map: %s · Sáng full: %s"),
							scn.fog_of_war ? tr("Có") : tr("Tắt"), scn.explored ? tr("Có") : tr("Tắt"), scn.full_light ? tr("Có") : tr("Tắt"));
						ImGui::Text(tr("Cheat: Tắt  ·  Vốn: %d/%d/%d/%d"),
							scn.res.wood, scn.res.food, scn.res.gold, scn.res.stone);
					}
					ImGui::Separator();
					ImGui::TextColored(ImVec4(0.88f, 0.75f, 0.48f, 1.0f), tr("Trò chuyện phòng chờ"));
					if (ImGui::BeginChild("##lobby-chat", ImVec2(-1, -40 * u), true)) {
						for (const std::string &line : chat) ImGui::TextWrapped("%s", line.c_str());
						if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20.0f) ImGui::SetScrollHereY(1.0f);
					}
					ImGui::EndChild();
					static char lchat[160]{};
					ImGui::SetNextItemWidth(-78 * u);
					bool enter = ImGui::InputTextWithHint("##lchat", tr("Nhắn tin..."), lchat, sizeof lchat, ImGuiInputTextFlags_EnterReturnsTrue);
					ImGui::SameLine();
					if ((ImGui::Button(tr("Gửi"), ImVec2(-1, 30 * u)) || enter) && lchat[0] && client) {
						client->send_chat_text(lchat);
						lchat[0] = '\0';
					}
				}
				ImGui::EndChild();
				if (ImGui::Button(tr("Rời phòng"), ImVec2(140 * u, 44 * u))) {
					sfx.play_sfx(SfxId::ui_click);
					quit_game(MenuState::multiplayer_menu);
				}
				ImGui::SameLine();
				ImGui::PushStyleColor(ImGuiCol_Button, multiplayer_ready ? ImVec4(0.18f, 0.52f, 0.24f, 1.0f) : ImVec4(0.28f, 0.22f, 0.16f, 1.0f));
				if (ImGui::Button(multiplayer_ready ? tr("ĐÃ SẴN SÀNG") : tr("Bấm Sẵn sàng"), ImVec2(180 * u, 44 * u)) && client) {
					multiplayer_ready = !multiplayer_ready;
					client->send_ready(multiplayer_ready);
				}
				ImGui::PopStyleColor();
				if (is_host) {
					ImGui::SameLine();
					ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.41f, 0.14f, 1.0f));
					if (ImGui::Button(tr("BẮT ĐẦU TRẬN"), ImVec2(210 * u, 44 * u)) && client) {
						if (!multiplayer_ready) {
							multiplayer_ready = true;
							client->send_ready(true);
						}
						client->send_start_game();
					}
					ImGui::PopStyleColor();
				}
				if (!mp_notice.empty()) {
					ImGui::SameLine();
					ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.5f, 1.0f), "%s", mp_notice.c_str());
				}
			}
		}
		ImGui::End();
		ImGui::PopFont();
		ImGui::PopStyleVar(4);
		ImGui::PopStyleColor(6);
	}
	ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.10f, 0.075f, 0.055f, 0.99f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24 * u, 12 * u));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8 * u, 5 * u));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6 * u);
	ImGui::SetNextWindowPos(ImVec2(origin.x + W / 2, origin.y + H / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(std::min(760 * u, W - 40), 0));
	ImGui::PushFont(fnt.copper.fnt);
	if (ImGui::BeginPopupModal(tr("Chọn ô lưu trận##home"), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
		ImGui::TextColored(ImVec4(0.88f, 0.75f, 0.48f, 1.0f), tr("CHỌN Ô LƯU ĐỂ CHƠI TIẾP (12 Ô LƯU)"));
		ImGui::Separator();
		for (int s = 1; s <= bb::max_save_slots; ++s) {
			ImGui::PushID(s);
			auto meta = World::peek_save(bb::save_game_path(s, true));
			if (meta.exists) {
				const char *mtitle = meta.map_mode == 1
					? tr(pc_random_maps[meta.random_map % pc_random_map_count].title)
					: pc_maps[meta.map_index % pc_map_count].title;
				std::string cname = !old_lang.civ_names.empty() ? old_lang.civ_names[unsigned(meta.civ) % old_lang.civ_names.size()] : "";
				char lbl[192];
				snprintf(lbl, sizeof lbl, tr("Ô #%2d  ·  %s (%ux%u)  ·  %s  ·  %u người"), s, mtitle, meta.width, meta.height, cname.c_str(), meta.player_count);
				if (ImGui::Button(lbl, ImVec2(540 * u, 36 * u))) {
					sfx.play_sfx(SfxId::ui_click);
					ImGui::CloseCurrentPopup();
					bb_load_game(s);
				}
				ImGui::SameLine();
				if (ImGui::Button(tr("Xóa"), ImVec2(80 * u, 36 * u))) bb::delete_save_game(s);
			} else {
				ImGui::BeginDisabled(true);
				ImGui::Button((std::string(tr("Ô #")) + std::to_string(s) + tr("  ·  [Trống]")).c_str(), ImVec2(-1, 32 * u));
				ImGui::EndDisabled();
			}
			ImGui::PopID();
		}
		if (ImGui::Button(tr("Đóng"), ImVec2(-1, 44 * u))) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::SetNextWindowPos(ImVec2(origin.x + W / 2, origin.y + H / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(std::min(742 * u, W - 50), 0));
	ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(W - 50, H - 40 * u));
	if (ImGui::BeginPopupModal(tr("Cài đặt##home"), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
		auto save = [&]() { cfg.game_dir = game_dir; cfg.autostart = assets_good; cfg.save(cfg.path.empty() ? "config.ini" : cfg.path); };
		ImGui::TextUnformatted("Language / Ngôn ngữ");
		ImGui::SameLine();
		const bool vi = ImGui::RadioButton("Tiếng Việt###deche-lang-vi", !cfg.english);
		ImGui::SameLine();
		const bool en = ImGui::RadioButton("English###deche-lang-en", cfg.english);
		if ((vi && cfg.english) || (en && !cfg.english)) {
			ImGui::CloseCurrentPopup();
			cfg.english = en;
			set_english(cfg.english);
			save();
		}
		ImGui::Separator();
		auto choices = [&](const char *title, const char **labels, int n, int value) {
			ImGui::PushID(title);
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(title);
			ImGui::SameLine(168 * u);
			float width = (ImGui::GetContentRegionAvail().x - (n - 1) * ImGui::GetStyle().ItemSpacing.x) / n;
			for (int i = 0; i < n; ++i) {
				if (i) ImGui::SameLine();
				ImGui::PushStyleColor(ImGuiCol_Button, i == value ? ImVec4(.61f,.36f,.13f,1) : ImVec4(.2f,.14f,.1f,1));
				if (ImGui::Button(labels[i], ImVec2(width, 34 * u))) value = i;
				ImGui::PopStyleColor();
			}
			ImGui::PopID();
			return value;
		};
		static int page = 0;
		const char *rivals[] = {"1", "2", "3", "4", "5", "6", "7"};
		const char *resources[] = {tr("Tiêu chuẩn"), tr("Dồi dào"), "Death Match"};
		const char *teams[] = {tr("Tự do"), tr("2 Đội"), tr("3 Đội"), tr("4 Đội"), tr("Ngẫu nhiên"), tr("Tùy chỉnh")};
		const char *levels[] = {tr("Dễ"), tr("Vừa"), tr("Khó")};
		const char *map_modes[] = {tr("Địa hình (64)"), "Random (10)", tr("Chiến dịch (64)")};
		const char *rmap_sizes[] = {"72×72", "120×120", "168×168", "250×250"};
		int mode = choices(tr("Kiểu bản đồ"), map_modes, 3, cfg.map_mode);
		int rmap = cfg.random_map;
		int rsize = cfg.random_size;
		int size = cfg.map_size;
		float half_w = !old_lang.civ_names.empty() ? (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f : -1.0f;
		if (mode == 1) {
			const auto &rm = pc_random_maps[unsigned(rmap) % pc_random_map_count];
			std::string rtitle = std::string(tr(rm.title)) + "  ·  " + rmap_sizes[unsigned(rsize) % 4];
			if (ImGui::Button(rtitle.c_str(), ImVec2(half_w, 42 * u))) ImGui::OpenPopup("Random Map PC");
			ImGui::SetNextWindowSize(ImVec2(std::min(W - 40, 730 * u), 0));
			if (ImGui::BeginPopupModal("Random Map PC", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
				for (int i = 0; i < pc_random_map_count; ++i) {
					if (i % 2) ImGui::SameLine();
					if (ImGui::Button(tr(pc_random_maps[i].title), ImVec2(320 * u, 44 * u))) {
						rmap = i; ImGui::CloseCurrentPopup();
					}
				}
				if (ImGui::Button(tr("Đóng"), ImVec2(-1, 48 * u))) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
		} else {
			const auto &map = pc_maps[size];
			std::string title = std::string(map.title)+"  ·  "+std::to_string(map.size)+"×"+std::to_string(map.size);
			if (ImGui::Button(title.c_str(),ImVec2(half_w,42*u))) {
				page = size/8;
				ImGui::OpenPopup(tr("Bản đồ PC"));
			}
			ImGui::SetNextWindowSize(ImVec2(std::min(W-40,730*u),0));
			if (ImGui::BeginPopupModal(tr("Bản đồ PC"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
				for (int i=page*8; i<std::min(pc_map_count,page*8+8); ++i) {
					auto &m = pc_maps[i];
					std::string name = std::string(m.title)+"   ·   "+std::to_string(m.size)+tr("   ·   Nước ")+std::to_string(m.water_percent)+tr("%   Rừng ")+std::to_string(m.forest_percent)+"%";
					if (ImGui::Button(name.c_str(),ImVec2(-1,42*u))) {size=i; ImGui::CloseCurrentPopup();}
				}
				float width=(ImGui::GetContentRegionAvail().x-2*ImGui::GetStyle().ItemSpacing.x)/3;
				int pages=(pc_map_count+7)/8;
				if (ImGui::Button(tr("Trang trước"),ImVec2(width,48*u))) page=(page+pages-1)%pages;
				ImGui::SameLine();
				if (ImGui::Button((tr("Đóng   ")+std::to_string(page+1)+"/"+std::to_string(pages)).c_str(),ImVec2(width,48*u))) ImGui::CloseCurrentPopup();
				ImGui::SameLine();
				if (ImGui::Button("Trang sau",ImVec2(width,48*u))) page=(page+1)%pages;
				ImGui::EndPopup();
			}
		}
		if (!old_lang.civ_names.empty()) {
			ImGui::SameLine();
			const auto &names = old_lang.civ_names;
			cfg.civilization %= (int)names.size();
			if (ImGui::Button((tr("Văn minh  ·  ")+names[cfg.civilization]).c_str(),ImVec2(-1,42*u))) ImGui::OpenPopup(tr("Nền văn minh"));
			if (ImGui::BeginPopupModal(tr("Nền văn minh"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
				for (unsigned i=0; i<names.size(); ++i) {
					if (i%4) ImGui::SameLine();
					if (ImGui::Button(names[i].c_str(),ImVec2(158*u,58*u))) {
						cfg.civilization = i; save(); ImGui::CloseCurrentPopup();
					}
				}
				if (ImGui::Button(tr("Đóng"),ImVec2(-1,48*u))) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
		}
		if (mode == 1) rsize = choices(tr("Kích thước"), rmap_sizes, 4, rsize);
		{
			ImGui::PushID(tr("Màu quân"));
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(tr("Màu quân"));
			ImGui::SameLine(168 * u);
			const ImVec4 pcols[9] = {
				ImVec4(0.32f,0.26f,0.20f,1),
				ImVec4(0.39f,0.76f,1.0f,1), ImVec4(1.0f,0.37f,0.28f,1), ImVec4(1.0f,0.90f,0.28f,1),
				ImVec4(0.77f,0.53f,1.0f,1), ImVec4(1.0f,0.62f,0.26f,1), ImVec4(0.27f,0.92f,0.70f,1),
				ImVec4(1.0f,0.61f,0.79f,1), ImVec4(0.96f,0.96f,0.96f,1)
			};
			const char *clbls[9] = {"Auto", "1", "2", "3", "4", "5", "6", "7", "8"};
			float cw = (ImGui::GetContentRegionAvail().x - 8 * ImGui::GetStyle().ItemSpacing.x) / 9;
			for (int ci = 0; ci <= 8; ++ci) {
				if (ci) ImGui::SameLine();
				ImGui::PushStyleColor(ImGuiCol_Button, pcols[ci]);
				ImGui::PushStyleColor(ImGuiCol_Text, ci == 0 ? ImVec4(1,0.93f,0.8f,1) : ImVec4(0.05f,0.05f,0.05f,1));
				ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, ci == cfg.player_color ? 2.5f * u : 0.f);
				if (ImGui::Button(clbls[ci], ImVec2(cw, 30 * u))) {
					cfg.player_color = ci;
					save();
				}
				ImGui::PopStyleVar();
				ImGui::PopStyleColor(2);
			}
			ImGui::PopID();
		}
		const char *speeds[] = {tr("Chậm 0,75×"),tr("Chuẩn 1×"),tr("Nhanh 1,5×")};
		int pace = choices(tr("Tốc độ"), speeds, 3, cfg.pace);
		int level = choices(tr("Độ khó AI"), levels, 3, cfg.difficulty);
		int count = 1 + choices(tr("Đối thủ"), rivals, 7, cfg.opponents - 1);
		int tmode = choices(tr("Chia đội"), teams, 6, cfg.team_mode);
		if (tmode == 5) {
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(tr("Chạm đổi đội:"));
			int slots = count + 1;
			for (int si = 0; si < slots && si < 8; ++si) {
				ImGui::SameLine();
				ImGui::PushID(si + 900);
				char tlbl[24];
				snprintf(tlbl, sizeof tlbl, tr("%s:Đ%d"), si == 0 ? tr("Bạn") : ("A" + std::to_string(si)).c_str(), cfg.custom_teams[si]);
				if (ImGui::Button(tlbl, ImVec2(56 * u, 28 * u))) {
					cfg.custom_teams[si] = (cfg.custom_teams[si] % 8) + 1;
					save();
				}
				ImGui::PopID();
			}
		}
		int rmode = choices(tr("Tài nguyên"), resources, 3, cfg.death_match ? 2 : (cfg.rich_start ? 1 : 0));
		bool rich = rmode == 1, dm = rmode == 2;
		if (pace != cfg.pace || level != cfg.difficulty || size != cfg.map_size || count != cfg.opponents ||
		    rich != cfg.rich_start || dm != cfg.death_match || tmode != cfg.team_mode ||
		    mode != cfg.map_mode || rmap != cfg.random_map || rsize != cfg.random_size) {
			cfg.pace = pace; cfg.difficulty = level; cfg.map_size = size; cfg.opponents = count;
			cfg.rich_start = rich; cfg.death_match = dm; cfg.team_mode = tmode;
			cfg.map_mode = mode; cfg.random_map = rmap; cfg.random_size = rsize;
			save();
		}
		bool fow = cfg.fog_of_war, revealed = cfg.reveal_map, full_l = cfg.full_light;
		if (ImGui::Checkbox(tr("Có sương mù"), &fow)) { cfg.fog_of_war = fow; save(); }
		ImGui::SameLine();
		if (ImGui::Checkbox(tr("Mở sẵn bản đồ"), &revealed)) { cfg.reveal_map = revealed; save(); }
		ImGui::SameLine();
		if (ImGui::Checkbox(tr("Sáng toàn phần"), &full_l)) { cfg.full_light = full_l; save(); }
		ImGui::SameLine();
		bool enabled = sfx.is_enabled_sound();
		if (ImGui::Checkbox(tr("Âm thanh"), &enabled)) { sfx.set_enable_sound(enabled); save(); }
		float volume = sfx.get_sound_volume();
		ImGui::SetNextItemWidth(-1);
		if (ImGui::SliderFloat("##volume", &volume, 0, 1, tr("Âm lượng %.1f"))) sfx.set_sound_volume(volume);
		if (ImGui::IsItemDeactivatedAfterEdit()) save();
		if (!error.empty()) {
			ImGui::TextWrapped("%s", error.c_str());
			ImGui::BeginDisabled(busy);
			if (ImGui::Button(tr("Thử lại dữ liệu"), ImVec2(-1, 52 * u))) {
				bb::import_game_data(true);
				std::string dir = bb::find_game_dir();
				if (!dir.empty()) verify_game_data(dir);
			}
			ImGui::EndDisabled();
		}
		if (ImGui::Button(tr("Đóng"), ImVec2(-1, 48 * u))) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::PopFont();
	ImGui::PopStyleVar(3);
	ImGui::PopStyleColor();
	ImGui::End();
	ImGui::PopStyleVar(2);
}

} // namespace aoe
