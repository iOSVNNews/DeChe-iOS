// Online / Wi-Fi LAN hub and lobby for the phone layout.
//
// Presentation only: the networking calls are the same ones the earlier
// screen made. Layout rules that keep it readable on an iPhone in landscape:
//   * every control is at least 40 pt tall and its label shrinks to fit
//     instead of being clipped;
//   * nothing important sits below the fold: name, create, room list and the
//     manual IP box all fit without scrolling at 844x390;
//   * chat lives in its own sheet, so it does not squeeze the match settings.
#include "../localization.hpp"
#include "../engine/gfx.hpp"
#include "../engine.hpp"
#include "../world/pc_random_maps.hpp"
#include "bb_ios.h"
#include "bb_save_files.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

namespace aoe {

namespace {

constexpr ImU32 c_ivory = IM_COL32(248, 241, 227, 255);
constexpr ImU32 c_muted = IM_COL32(190, 181, 166, 255);
constexpr ImU32 c_amber = IM_COL32(237, 194, 128, 255);
constexpr ImU32 c_mint = IM_COL32(180, 241, 218, 255);
constexpr ImU32 c_text_off = IM_COL32(140, 128, 110, 255);

struct Kit {
	enum Kind { Normal, Primary, Good, Ghost, On };

	float u, T, C; // scale, body text px, control height
	ImFont *font;

	float base() const { return font->FontSize * ImGui::GetIO().FontGlobalScale; }
	// ImGui widgets (inputs, combos) size themselves from the window font.
	void fit_window_font() const { ImGui::SetWindowFontScale(T / base()); }

	ImVec2 measure(const char *s, float px, float wrap = 0) const {
		return font->CalcTextSizeA(px, 1e6f, wrap, s);
	}

	// Text that shrinks to fit its box, centred or left-aligned.
	void fit_text(const char *s, ImVec2 a, ImVec2 b, float px, ImU32 col, bool left = false, float inset = 8) const {
		const float w = b.x - a.x - 2 * inset;
		ImVec2 ts = measure(s, px);
		if (ts.x > w && ts.x > 0 && w > 0) {
			px *= w / ts.x;
			ts = measure(s, px);
		}
		const ImVec2 at(left ? a.x + inset : a.x + (b.x - a.x - ts.x) / 2, a.y + (b.y - a.y - ts.y) / 2);
		ImGui::GetWindowDrawList()->AddText(font, px, at, col, s);
	}

	// Plain wrapped paragraph that takes real layout space.
	void paragraph(const char *s, float px, ImU32 col) const {
		const float w = ImGui::GetContentRegionAvail().x;
		const ImVec2 p = ImGui::GetCursorScreenPos();
		ImGui::GetWindowDrawList()->AddText(font, px, p, col, s, nullptr, w);
		ImGui::Dummy({w, measure(s, px, w).y});
	}

	void heading(const char *s) const {
		const ImVec2 p = ImGui::GetCursorScreenPos();
		const float w = ImGui::GetContentRegionAvail().x;
		ImGui::GetWindowDrawList()->AddText(font, T * 0.86f, p, c_amber, s);
		const float h = measure(s, T * 0.86f).y;
		ImGui::GetWindowDrawList()->AddLine({p.x, p.y + h + 4}, {p.x + w, p.y + h + 4}, IM_COL32(140, 105, 60, 120), 1.0f);
		ImGui::Dummy({w, h + 8});
	}

	// dot: -1 none, 0 off, 1 on.
	bool button_raw(const char *label, ImVec2 sz, ImU32 bg, ImU32 border, ImU32 fg, bool enabled, int dot = -1) const {
		ImGui::PushID(label);
		const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + sz.x, a.y + sz.y);
		ImGui::BeginDisabled(!enabled);
		const bool hit = ImGui::InvisibleButton("##b", sz);
		const bool held = ImGui::IsItemActive();
		ImGui::EndDisabled();
		auto *dl = ImGui::GetWindowDrawList();
		if (held && enabled) bg = IM_COL32(104, 64, 26, 255);
		if (!enabled) {
			bg = (bg & 0x00FFFFFF) | (((bg >> 24) / 2) << 24);
			fg = c_text_off;
		}
		dl->AddRectFilled(a, b, bg, 8);
		if (border) dl->AddRect(a, b, border, 8, 0, 1.2f);
		float left_inset = 8;
		if (dot >= 0) {
			const ImVec2 c(a.x + 16, a.y + sz.y * 0.5f);
			if (dot) dl->AddCircleFilled(c, 5.5f, c_mint);
			else dl->AddCircle(c, 5.5f, IM_COL32(170, 160, 140, 255), 0, 1.5f);
			left_inset = 30;
		}
		fit_text(label, {a.x + (dot >= 0 ? left_inset - 8 : 0), a.y}, b, T, fg, false, dot >= 0 ? 8 : 8);
		ImGui::PopID();
		// A vertical swipe through a button must scroll, not press it.
		return hit && (!ImGui::IsMouseReleased(0) || ImGui::GetIO().MouseDragMaxDistanceSqr[0] < 100 * u * u);
	}

	bool button(const char *label, ImVec2 sz, Kind kind = Normal, bool enabled = true) const {
		ImU32 bg = IM_COL32(60, 44, 31, 255), border = IM_COL32(150, 112, 64, 190), fg = IM_COL32(255, 236, 200, 255);
		switch (kind) {
		case Primary: bg = IM_COL32(158, 100, 36, 255); border = IM_COL32(238, 194, 115, 255); fg = IM_COL32(255, 244, 220, 255); break;
		case Good: bg = IM_COL32(44, 118, 62, 255); border = IM_COL32(150, 220, 160, 220); break;
		case Ghost: bg = IM_COL32(255, 255, 255, 14); border = 0; break;
		case On: bg = IM_COL32(40, 84, 76, 255); border = IM_COL32(110, 190, 170, 200); fg = c_mint; break;
		default: break;
		}
		return button_raw(label, sz, bg, border, fg, enabled);
	}

	bool toggle(const char *label, bool &value, float w) const {
		const bool hit = button_raw(label, {w, C}, value ? IM_COL32(40, 84, 76, 255) : IM_COL32(46, 35, 26, 255),
			value ? IM_COL32(110, 190, 170, 200) : IM_COL32(120, 92, 56, 150), value ? c_mint : c_muted, true, value ? 1 : 0);
		if (hit) value = !value;
		return hit;
	}

	// Equal-width segmented choice. Returns the index pressed, or -1.
	int segmented(const char *id, const char **labels, int n, int value, bool mark = true) const {
		int picked = -1;
		ImGui::PushID(id);
		const float avail = ImGui::GetContentRegionAvail().x, w = std::floor(avail / n);
		const ImVec2 p = ImGui::GetCursorScreenPos();
		ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + w * n, p.y + C}, IM_COL32(26, 20, 15, 255), 8);
		for (int i = 0; i < n; ++i) {
			if (i) ImGui::SameLine(0, 0);
			if (button(labels[i], {w, C}, mark && i == value ? On : Ghost)) picked = i;
		}
		ImGui::PopID();
		return picked;
	}

	void swipe_scroll() const {
		if (ImGui::GetScrollMaxY() <= 0 || !ImGui::IsMouseDragging(0, 10 * u) ||
		    !ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) return;
		const auto &io = ImGui::GetIO();
		const auto start = io.MouseClickedPos[0], origin = ImGui::GetWindowPos();
		if (start.x >= origin.x && start.x < origin.x + ImGui::GetWindowWidth() - ImGui::GetStyle().ScrollbarSize &&
		    start.y >= origin.y && start.y < origin.y + ImGui::GetWindowHeight())
			ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
	}

	bool begin_card(const char *id, ImVec2 size) const {
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.118f, 0.090f, 0.067f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.55f, 0.42f, 0.24f, 0.55f));
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
		const bool open = ImGui::BeginChild(id, size, true);
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(2);
		fit_window_font();
		return open;
	}

	// Compact "label ........ value" row for read-only information.
	void kv(const char *key, const char *value) const {
		const float w = ImGui::GetContentRegionAvail().x, px = T * 0.92f;
		const ImVec2 p = ImGui::GetCursorScreenPos();
		auto *dl = ImGui::GetWindowDrawList();
		dl->AddText(font, px, p, c_muted, key);
		const ImVec2 vs = measure(value, px);
		dl->AddText(font, px, {p.x + w - vs.x, p.y}, c_ivory, value);
		ImGui::Dummy({w, vs.y + 6});
	}
};

} // namespace

void Engine::show_mobile_online(const ImVec2 &origin, float W, float H, float u, ImFont *font) {
	static bool lobby_synced = false;
	static SaveSlotSummary host_resume;
	if (menu_state != MenuState::multiplayer_host || !server.get()) lobby_synced = false;
	if (!(menu_state == MenuState::multiplayer_menu || (menu_state == MenuState::multiplayer_host && bb_quick_stage == 0)))
		return;

	ImDrawList *home_dl = ImGui::GetWindowDrawList();
	home_dl->AddRectFilled(origin, ImVec2(origin.x + W, origin.y + H), IM_COL32(10, 8, 6, 200));

	Kit k{u, std::clamp(u * 28.0f, 16.0f, 21.0f), std::max(40.0f, 52.0f * u), font};
	const float side = std::clamp(W * 0.06f, 24.0f, 56.0f), top = std::max(8.0f, 12 * u);
	ImGui::SetNextWindowPos(ImVec2(origin.x + side, origin.y + top));
	ImGui::SetNextWindowSize(ImVec2(W - 2 * side, H - 2 * top));

	ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.075f, 0.058f, 0.044f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.62f, 0.47f, 0.26f, 0.85f));
	ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.10f, 0.075f, 0.055f, 0.99f));
	ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.16f, 0.12f, 0.09f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.20f, 0.15f, 0.11f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.24f, 0.18f, 0.12f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.97f, 0.945f, 0.89f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImVec4(0.62f, 0.57f, 0.50f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, ImVec4(0.55f, 0.40f, 0.20f, 0.70f));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, ImVec4(0.70f, 0.50f, 0.25f, 0.85f));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, ImVec4(0.85f, 0.62f, 0.30f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.30f, 0.20f, 0.11f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.42f, 0.27f, 0.13f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.55f, 0.35f, 0.16f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.17f, 0.11f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0, 0, 0, 0.62f));
	constexpr int colors = 17;
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12);
	ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 12);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 10));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 8));
	ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6);
	ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 3);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12, std::max(4.0f, (k.C - k.T) * 0.5f)));
	constexpr int vars = 9;
	ImGui::PushFont(font);

	if (ImGui::Begin("##mobile-mp-panel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
		k.fit_window_font();
		const ImVec2 panel_pos = ImGui::GetWindowPos(), panel_size = ImGui::GetWindowSize();
		const ImVec2 mid(panel_pos.x + panel_size.x * 0.5f, panel_pos.y + panel_size.y * 0.5f);
		static char name_buf[40]{};
		if (!name_buf[0]) {
			std::string init_name = username.empty() ? "Player" : username;
			snprintf(name_buf, sizeof name_buf, "%s", init_name.c_str());
			// The box shows this name, so it must also be the real one; otherwise
			// Create / Join stay greyed out until the player edits the text.
			if (username.empty()) username = init_name;
		}
		static std::string mp_notice;
		const std::string my_ip = bb::local_ip();
		const float gap = 10;

		// Header: back button, title, address chip.
		auto header = [&](const char *back, const char *title, const std::string &right) {
			const ImVec2 p = ImGui::GetCursorScreenPos();
			const float full = ImGui::GetContentRegionAvail().x;
			const float bw = std::max(k.C * 2.7f, k.measure(back, k.T).x + 34);
			const bool pressed = k.button(back, {bw, k.C}, Kit::Ghost);
			auto *dl = ImGui::GetWindowDrawList();
			const float tpx = k.T * 1.12f;
			const ImVec2 ts = k.measure(title, tpx);
			dl->AddText(font, tpx, {p.x + bw + 12, p.y + (k.C - ts.y) / 2}, c_amber, title);
			const float px = k.T * 0.9f;
			const ImVec2 rs = k.measure(right.c_str(), px);
			dl->AddText(font, px, {p.x + full - rs.x, p.y + (k.C - rs.y) / 2}, c_muted, right.c_str());
			dl->AddLine({p.x, p.y + k.C + 4}, {p.x + full, p.y + k.C + 4}, IM_COL32(150, 112, 64, 150), 1.2f);
			ImGui::Dummy({0, 4});
			return pressed;
		};

		if (menu_state == MenuState::multiplayer_menu) {
			char addr[96];
			snprintf(addr, sizeof addr, tr("IP máy bạn: %s"), my_ip.c_str());
			if (header(tr("< Quay lại"), tr("CHƠI ONLINE / LAN"), addr)) {
				sfx.play_sfx(SfxId::ui_click);
				next_menu_state = MenuState::start;
			}
			const ImVec2 av = ImGui::GetContentRegionAvail();
			const float lw = (av.x - gap) * 0.44f, rw = av.x - gap - lw;
			bool has_name = false;
			for (unsigned char ch : username) if (ch > ' ') { has_name = true; break; }
			const bool can_host = has_name && ui_tasks.size() == 0;

			// ---- Host card
			if (k.begin_card("##mp-left", ImVec2(lw, av.y))) {
				k.swipe_scroll();
				k.heading(tr("TẠO PHÒNG CỦA BẠN"));
				const float portw = 96;
				ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - portw - 8);
				if (ImGui::InputTextWithHint("##mp_name", tr("Tên người chơi"), name_buf, sizeof name_buf)) {
					std::string clean(name_buf);
					clean.erase(std::remove(clean.begin(), clean.end(), ':'), clean.end());
					username = clean;
				}
				ImGui::SameLine();
				ImGui::SetNextItemWidth(portw);
				ImGui::InputScalar("##mp_port", ImGuiDataType_U16, &connection_port, nullptr, nullptr, "%u");
				if (!connection_port) connection_port = 32768;
				if (k.button(tr("TẠO PHÒNG MỚI"), {ImGui::GetContentRegionAvail().x, k.C * 1.25f}, Kit::Primary, can_host)) {
					sfx.play_sfx(SfxId::ui_click);
					mp_notice.clear();
					host_resume = {};
					start_server(connection_port);
				}
				ImGui::BeginDisabled(!can_host);
				ImGui::SetNextItemWidth(-1);
				if (ImGui::BeginCombo("##resume-online", tr("Tiếp tục trận online đã lưu"))) {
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
					if (!found) ImGui::TextDisabled("%s", tr("Chưa có trận online đã lưu."));
					ImGui::EndCombo();
				}
				ImGui::EndDisabled();
				k.paragraph(tr("Máy khác cùng Wi-Fi sẽ tự thấy phòng của bạn."), k.T * 0.8f, c_muted);
			}
			ImGui::EndChild();
			ImGui::SameLine(0, gap);

			// ---- Join card
			if (k.begin_card("##mp-right", ImVec2(rw, av.y))) {
				auto rooms = bb::poll_lan_rooms();
				static double scan_since = 0;
				if (!rooms.empty() || scan_since == 0) scan_since = ImGui::GetTime();
				{
					const ImVec2 p = ImGui::GetCursorScreenPos();
					const float w = ImGui::GetContentRegionAvail().x;
					k.heading(tr("THAM GIA PHÒNG"));
					char st[48];
					if (rooms.empty()) snprintf(st, sizeof st, "%s", tr("Đang quét Wi-Fi..."));
					else snprintf(st, sizeof st, tr("%zu phòng"), rooms.size());
					const float px = k.T * 0.8f;
					const ImVec2 ss = k.measure(st, px);
					ImGui::GetWindowDrawList()->AddText(font, px, {p.x + w - ss.x, p.y}, c_muted, st);
				}
				const float manual_h = k.C + gap;
				if (ImGui::BeginChild("##rooms", ImVec2(0, -manual_h), false)) {
					k.fit_window_font();
					k.swipe_scroll();
					if (rooms.empty()) {
						k.paragraph(tr("Chưa thấy phòng nào."), k.T, c_ivory);
						if (ImGui::GetTime() - scan_since > 6.0)
							k.paragraph(tr("Không thấy phòng? Bấm Cho phép khi iPhone hỏi quyền Mạng cục bộ (hoặc bật trong Cài đặt > Đế Chế Rebuild 1). Hai máy phải cùng Wi-Fi. Hoặc nhập IP của chủ phòng bên dưới."),
								k.T * 0.82f, c_muted);
					}
					for (size_t ri = 0; ri < rooms.size(); ++ri) {
						const auto &r = rooms[ri];
						ImGui::PushID(int(ri));
						const float w = ImGui::GetContentRegionAvail().x, rh = k.C * 1.35f, bw = k.C * 2.0f;
						const ImVec2 p = ImGui::GetCursorScreenPos();
						auto *dl = ImGui::GetWindowDrawList();
						dl->AddRectFilled(p, {p.x + w, p.y + rh}, IM_COL32(40, 30, 22, 255), 8);
						const char *mname = r.map_mode == 1 ? "Random" : r.map_mode == 2 ? tr("Chiến dịch") : tr("Địa hình");
						char detail[128];
						snprintf(detail, sizeof detail, tr("%s:%u  ·  %u/%u người  ·  %s"),
							r.ip.c_str(), unsigned(r.port), r.players, r.max_players, mname);
						const float tw = w - bw - 24;
						k.fit_text(r.host_name.c_str(), {p.x, p.y + 4}, {p.x + tw + 12, p.y + rh * 0.55f}, k.T, c_ivory, true, 12);
						k.fit_text(detail, {p.x, p.y + rh * 0.5f}, {p.x + tw + 12, p.y + rh - 4}, k.T * 0.76f, c_muted, true, 12);
						ImGui::SetCursorScreenPos({p.x + w - bw - 8, p.y + (rh - k.C) / 2});
						if (k.button(tr("VÀO"), {bw, k.C}, Kit::Primary, can_host)) {
							sfx.play_sfx(SfxId::ui_click);
							snprintf(connection_host, sizeof connection_host, "%s", r.ip.c_str());
							connection_port = r.port;
							start_client(connection_host, connection_port);
						}
						ImGui::SetCursorScreenPos({p.x, p.y + rh + 6});
						ImGui::Dummy({1, 1});
						ImGui::PopID();
					}
				}
				ImGui::EndChild();
				// Manual connection stays pinned in view: no scrolling to find it.
				const float bw = k.C * 2.6f;
				ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw - 8);
				ImGui::InputTextWithHint("##join_host", tr("IP hoặc tên miền (VD 192.168.1.10)"), connection_host, sizeof connection_host);
				ImGui::SameLine();
				if (k.button(tr("KẾT NỐI"), {bw, k.C}, Kit::Normal, can_host)) {
					if (!connection_host[0]) multiplayer_set_localhost();
					sfx.play_sfx(SfxId::ui_click);
					mp_notice.clear();
					start_client(connection_host, connection_port);
				}
			}
			ImGui::EndChild();
		} else {
			// ===================== Lobby (multiplayer_host) =====================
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
				if (!resuming) init_scn.seed = cfg.match_seed();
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
				const auto teams = cfg.match_teams(n, init_scn.seed);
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
					client->send_set_player_team(si, teams[si]);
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

			char right[128];
			if (is_host)
				snprintf(right, sizeof right, tr("Chủ phòng  ·  %s:%u  ·  %zu đã kết nối"), my_ip.c_str(), unsigned(connection_port),
					rc ? rc->peers_snapshot().size() : size_t(1));
			else
				snprintf(right, sizeof right, tr("Đã vào phòng  ·  %s:%u"), connection_host, unsigned(connection_port));
			if (header(tr("< Rời phòng"), tr("PHÒNG CHỜ"), right)) {
				sfx.play_sfx(SfxId::ui_click);
				quit_game(MenuState::multiplayer_menu);
			}

			const ImVec2 av = ImGui::GetContentRegionAvail();
			const float footer_h = k.C * 1.1f;
			const float body_h = av.y - footer_h - gap;
			const float lw = (av.x - gap) * 0.58f;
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

			// ---- Players card
			if (k.begin_card("##lobby-players", ImVec2(lw, body_h))) {
				k.swipe_scroll();
				unsigned slot_count = unsigned(std::max<size_t>(1, scn.players.size()) - 1);
				{
					const ImVec2 p = ImGui::GetCursorScreenPos();
					const float w = ImGui::GetContentRegionAvail().x;
					char head[64];
					snprintf(head, sizeof head, tr("NGƯỜI CHƠI  ·  %u ô"), slot_count);
					k.heading(head);
				}
				unsigned my_slot = 0;
				if (auto oit = scn.owners.find(cv.me); oit != scn.owners.end()) my_slot = oit->second;
				bool want_color = false, want_civ = false;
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
					const bool locked = resuming || multiplayer_ready || (!is_host && i != my_slot);
					const float sp = 6, claim_w = k.C * 1.5f, sw_w = k.C * 0.8f, step_w = k.C * 0.8f;
					const float avail = ImGui::GetContentRegionAvail().x;
					const float civ_w = std::clamp(avail * 0.30f, 92.0f, 150.0f);
					const float name_w = std::max(50.0f, avail - claim_w - sw_w - civ_w - 3 * step_w - 6 * sp - 8);
					if (i == my_slot) {
						if (k.button(tr("Bỏ"), {claim_w, k.C})) client->claim_player(0);
					} else if (owner_name.empty()) {
						if (k.button(tr("Nhận"), {claim_w, k.C}, Kit::Primary)) client->claim_player(i);
					} else {
						k.button(tr("Đã có"), {claim_w, k.C}, Kit::Normal, false);
					}
					ImGui::SameLine(0, sp);
					const unsigned col_idx = (ps.color >= 1 && ps.color <= 8) ? ps.color : ((i - 1) % 8 + 1);
					{
						const ImVec4 pc = pcols[col_idx];
						const ImU32 bg = ImGui::GetColorU32(pc);
						if (k.button_raw((std::string("#") + std::to_string(col_idx)).c_str(), {sw_w, k.C}, bg,
						                 IM_COL32(255, 255, 255, 90), IM_COL32(18, 14, 10, 255), !locked)) {
							color_pick_slot = int(i);
							want_color = true;
						}
					}
					ImGui::SameLine(0, sp);
					{
						const ImVec2 np = ImGui::GetCursorScreenPos();
						ImGui::Dummy({name_w, k.C});
						k.fit_text(owner_name.empty() ? tr("(Máy)") : owner_name.c_str(), np, {np.x + name_w, np.y + k.C}, k.T,
							owner_name.empty() ? c_muted : c_ivory, true, 4);
					}
					ImGui::SameLine(0, sp);
					const std::string cname = !cnames.empty() ? cnames[unsigned(ps.civ) % cnames.size()] : "Random";
					if (k.button(cname.c_str(), {civ_w, k.C}, Kit::Normal, !locked)) {
						civ_pick_slot = int(i);
						want_civ = true;
					}
					ImGui::SameLine(0, sp);
					const unsigned tm = std::max(1u, ps.team);
					if (k.button("-", {step_w, k.C}, Kit::Normal, !locked && tm > 1)) client->send_set_player_team(i, tm - 1);
					ImGui::SameLine(0, 0);
					{
						char lbl[16];
						snprintf(lbl, sizeof lbl, tr("Đ%u"), tm);
						const ImVec2 tp = ImGui::GetCursorScreenPos();
						ImGui::Dummy({step_w, k.C});
						k.fit_text(lbl, tp, {tp.x + step_w, tp.y + k.C}, k.T, c_amber, false, 0);
					}
					ImGui::SameLine(0, 0);
					if (k.button("+", {step_w, k.C}, Kit::Normal, !locked && tm < MAX_PLAYERS - 1)) client->send_set_player_team(i, tm + 1);
					ImGui::PopID();
				}
				// Popups open outside the per-row ID scope so their IDs match.
				if (want_color) ImGui::OpenPopup("###mp-color");
				if (want_civ) ImGui::OpenPopup("###mp-civ");
				if (is_host && !multiplayer_ready && !resuming) {
					const float half = (ImGui::GetContentRegionAvail().x - 8) / 2;
					if (k.button(tr("+ Thêm ô"), {half, k.C * 0.85f}, Kit::Ghost, slot_count < MAX_PLAYERS - 1)) {
						client->send_players_resize(slot_count + 2);
						scn.players.resize(slot_count + 2);
					}
					ImGui::SameLine(0, 8);
					if (k.button(tr("- Bớt ô"), {half, k.C * 0.85f}, Kit::Ghost, slot_count > 1)) {
						client->send_players_resize(slot_count);
						scn.players.resize(slot_count);
					}
				}
				ImGui::SetNextWindowPos(mid, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
				ImGui::SetNextWindowSize(ImVec2(std::min(W * 0.78f, 600.0f), 0));
				if (ImGui::BeginPopupModal((std::string(tr("Chọn màu")) + "###mp-color").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
					k.fit_window_font();
					const float cw = (ImGui::GetContentRegionAvail().x - 3 * 8) / 4;
					for (unsigned ci = 1; ci <= 8; ++ci) {
						if ((ci - 1) % 4) ImGui::SameLine();
						const std::string lbl = std::to_string(ci) + " · " + cnames_vi[ci];
						if (k.button_raw(lbl.c_str(), {cw, k.C}, ImGui::GetColorU32(pcols[ci]), IM_COL32(255, 255, 255, 90), IM_COL32(18, 14, 10, 255), true)) {
							if (color_pick_slot > 0 && color_pick_slot < int(scn.players.size()))
								client->send_set_player_color(unsigned(color_pick_slot), ci);
							ImGui::CloseCurrentPopup();
						}
					}
					if (k.button(tr("Đóng"), {ImGui::GetContentRegionAvail().x, k.C})) ImGui::CloseCurrentPopup();
					ImGui::EndPopup();
				}
				ImGui::SetNextWindowPos(mid, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
				ImGui::SetNextWindowSize(ImVec2(std::min(W * 0.78f, 640.0f), 0));
				if (ImGui::BeginPopupModal((std::string(tr("Chọn văn minh")) + "###mp-civ").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
					k.fit_window_font();
					const float cw = (ImGui::GetContentRegionAvail().x - 3 * 8) / 4;
					for (unsigned ci = 0; ci < cnames.size(); ++ci) {
						if (ci % 4) ImGui::SameLine();
						if (k.button(cnames[ci].c_str(), {cw, k.C})) {
							if (civ_pick_slot > 0 && civ_pick_slot < int(scn.players.size()))
								client->send_set_player_civ(unsigned(civ_pick_slot), ci);
							ImGui::CloseCurrentPopup();
						}
					}
					if (k.button(tr("Đóng"), {ImGui::GetContentRegionAvail().x, k.C})) ImGui::CloseCurrentPopup();
					ImGui::EndPopup();
				}
			}
			ImGui::EndChild();
			ImGui::SameLine(0, gap);

			// ---- Match settings card
			if (k.begin_card("##lobby-cfg", ImVec2(0, body_h))) {
				k.swipe_scroll();
				k.heading(tr("TRẬN ĐẤU"));
				if (resuming) {
					k.paragraph(tr("Chơi tiếp trận đã lưu. Chọn lại ô người chơi. Bản đồ, quân và đội theo bản lưu. Cheat: Tắt."), k.T * 0.9f, c_muted);
				} else if (is_host && !locked_settings()) {
					const float rowh = k.C * 0.92f;
					Kit kc = k;
					kc.C = rowh;
					const char *mmodes[] = {tr("Địa hình"), "Random", tr("Chiến dịch")};
					bool changed_cfg = false, changed_vars = false;
					const int picked_mode = kc.segmented("mode", mmodes, 3, cfg.map_mode % 3);
					if (picked_mode >= 0) { cfg.map_mode = picked_mode; changed_cfg = true; }
					const float avail = ImGui::GetContentRegionAvail().x;
					if (cfg.map_mode == 1) {
						const auto &rm = pc_random_maps[unsigned(cfg.random_map) % pc_random_map_count];
						if (kc.button((std::string(tr(rm.title)) + "  >").c_str(), {avail * 0.7f - 4, rowh})) {
							cfg.random_map = (cfg.random_map + 1) % pc_random_map_count;
							changed_cfg = true;
						}
						ImGui::SameLine(0, 8);
						const char *szlbl[] = {"72", "120", "168", "250"};
						if (kc.button((std::string(szlbl[unsigned(cfg.random_size) % 4]) + " ô").c_str(), {avail * 0.3f - 4, rowh})) {
							cfg.random_size = (cfg.random_size + 1) % 4;
							changed_cfg = true;
						}
					} else {
						const auto &mp = pc_maps[unsigned(cfg.map_size) % pc_map_count];
						if (kc.button((std::string(mp.title) + "  >").c_str(), {avail, rowh})) {
							cfg.map_size = (cfg.map_size + 1) % pc_map_count;
							changed_cfg = true;
						}
					}
					{
						static int team_preset = 0;
						const char *tp[] = {tr("Chia đội: Tự do"), tr("Chia đội: 2 đội"), tr("Chia đội: 3 đội"), tr("Chia đội: 4 đội")};
						if (kc.button((std::string(tp[team_preset]) + "  >").c_str(), {ImGui::GetContentRegionAvail().x, rowh})) {
							team_preset = (team_preset + 1) % 4;
							for (unsigned si = 1; si < scn.players.size(); ++si) {
								unsigned tm = team_preset == 0 ? si : team_preset == 1 ? (1u + ((si - 1u) & 1u)) : team_preset == 2 ? (1u + ((si - 1u) % 3u)) : (1u + ((si - 1u) % 4u));
								client->send_set_player_team(si, tm);
							}
						}
					}
					{
						const float tw = (ImGui::GetContentRegionAvail().x - 2 * 6) / 3;
						ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6, 8));
						changed_vars |= kc.toggle(tr("Sương mù"), scn.fog_of_war, tw);
						ImGui::SameLine();
						changed_vars |= kc.toggle(tr("Mở map"), scn.explored, tw);
						ImGui::SameLine();
						changed_vars |= kc.toggle(tr("Sáng toàn phần"), scn.full_light, tw);
						ImGui::PopStyleVar();
					}
					if (kc.button(scn.res.food >= 2000 ? tr("Vốn: Death Match") : tr("Vốn: Chuẩn"), {ImGui::GetContentRegionAvail().x, rowh})) {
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
					char v[96];
					snprintf(v, sizeof v, "%s (%ux%u)", mname, scn.width, scn.height);
					k.kv(tr("Bản đồ"), v);
					k.kv(tr("Sương mù"), scn.fog_of_war ? tr("Có") : tr("Tắt"));
					k.kv(tr("Mở map"), scn.explored ? tr("Có") : tr("Tắt"));
					k.kv(tr("Sáng toàn phần"), scn.full_light ? tr("Có") : tr("Tắt"));
					snprintf(v, sizeof v, "%d / %d / %d / %d", scn.res.wood, scn.res.food, scn.res.gold, scn.res.stone);
					k.kv(tr("Vốn ban đầu"), v);
					k.kv(tr("Cheat"), tr("Tắt"));
				}
			}
			ImGui::EndChild();

			// ---- Footer: chat sheet, notice, ready / start
			static size_t chat_seen = 0;
			if (chat_seen > chat.size()) chat_seen = chat.size();
			const size_t unread = chat.size() - chat_seen;
			char chat_label[48];
			if (unread) snprintf(chat_label, sizeof chat_label, tr("Trò chuyện (%zu)"), unread);
			else snprintf(chat_label, sizeof chat_label, "%s", tr("Trò chuyện"));
			const float ready_w = k.C * 3.6f, start_w = k.C * 3.8f, chat_w = k.C * 3.6f;
			const float x0 = ImGui::GetCursorPosX(), full = ImGui::GetContentRegionAvail().x;
			const float fh = footer_h;
			if (k.button(chat_label, {chat_w, fh}, unread ? Kit::On : Kit::Normal)) {
				sfx.play_sfx(SfxId::ui_click);
				ImGui::OpenPopup("###lobby-chat");
			}
			if (!mp_notice.empty()) {
				ImGui::SameLine();
				const ImVec2 np = ImGui::GetCursorScreenPos();
				ImGui::Dummy({std::max(10.0f, full - chat_w - ready_w - (is_host ? start_w : 0) - 40), fh});
				k.fit_text(mp_notice.c_str(), np, {np.x + std::max(10.0f, full - chat_w - ready_w - (is_host ? start_w : 0) - 40), np.y + fh}, k.T * 0.85f, c_amber, true, 4);
			}
			ImGui::SameLine(0, 0);
			ImGui::SetCursorPosX(x0 + full - ready_w - (is_host ? start_w + gap : 0));
			if (k.button(multiplayer_ready ? tr("ĐÃ SẴN SÀNG") : tr("Sẵn sàng"), {ready_w, fh}, multiplayer_ready ? Kit::Good : Kit::Normal, bool(client)) && client) {
				multiplayer_ready = !multiplayer_ready;
				client->send_ready(multiplayer_ready);
			}
			if (is_host) {
				ImGui::SameLine(0, gap);
				if (k.button(tr("BẮT ĐẦU TRẬN"), {start_w, fh}, Kit::Primary, bool(client)) && client) {
					if (!multiplayer_ready) {
						multiplayer_ready = true;
						client->send_ready(true);
					}
					client->send_start_game();
				}
			}

			ImGui::SetNextWindowPos(mid, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
			ImGui::SetNextWindowSize(ImVec2(std::min(W * 0.78f, 640.0f), std::min(H * 0.8f, 420.0f)));
			if (ImGui::BeginPopupModal((std::string(tr("Trò chuyện")) + "###lobby-chat").c_str(), nullptr, ImGuiWindowFlags_NoSavedSettings)) {
				k.fit_window_font();
				chat_seen = chat.size();
				const float input_h = k.C + gap;
				if (ImGui::BeginChild("##lobby-chat-log", ImVec2(0, -(input_h + k.C + gap)), true)) {
					k.fit_window_font();
					k.swipe_scroll();
					if (chat.empty()) ImGui::TextDisabled("%s", tr("Chưa có tin nhắn."));
					for (const std::string &line : chat) ImGui::TextWrapped("%s", line.c_str());
					if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20.0f) ImGui::SetScrollHereY(1.0f);
				}
				ImGui::EndChild();
				static char lchat[160]{};
				const float sw = k.C * 2.2f;
				ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - sw - 8);
				const bool enter = ImGui::InputTextWithHint("##lchat", tr("Nhắn tin..."), lchat, sizeof lchat, ImGuiInputTextFlags_EnterReturnsTrue);
				ImGui::SameLine();
				if ((k.button(tr("Gửi"), {sw, k.C}, Kit::Primary) || enter) && lchat[0] && client) {
					client->send_chat_text(lchat);
					lchat[0] = '\0';
				}
				if (k.button(tr("Đóng"), {ImGui::GetContentRegionAvail().x, k.C})) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
		}
	}
	ImGui::End();
	ImGui::PopFont();
	ImGui::PopStyleVar(vars);
	ImGui::PopStyleColor(colors);
}

} // namespace aoe
