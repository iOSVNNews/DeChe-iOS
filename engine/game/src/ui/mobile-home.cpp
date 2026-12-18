#include "../localization.hpp"
#include "../engine/gfx.hpp"
#include "../engine.hpp"
#include "../world/pc_random_maps.hpp"
#include "bb_ios.h"
#include "bb_save_files.hpp"
#include "bb_diagnostics.hpp"
#include <optional>
#include <algorithm>
#include <cstdint>

namespace aoe {

namespace {

// Settings use physical row/column IDs, never translated text. Switching locale
// must not dismiss the popup, reset the active tab, or break a pending tap.
constexpr char settings_popup[] = "###deche-home-settings";
constexpr char new_game_popup[] = "###deche-new-game";
constexpr ImU32 ivory = IM_COL32(248, 241, 227, 255);
constexpr ImU32 muted = IM_COL32(202, 198, 190, 255);
constexpr ImU32 amber = IM_COL32(237, 194, 128, 255);
constexpr ImU32 mint = IM_COL32(180, 241, 218, 255);
constexpr ImU32 selected = IM_COL32(40, 84, 76, 255);
constexpr ImU32 field = IM_COL32(52, 51, 51, 255);
constexpr ImU32 clear = IM_COL32(0, 0, 0, 0);

struct OfflineSaveMenu {
	bb::ImportedSave pending;
	std::optional<bb::SaveTarget> target;
	std::string target_label;
	bb::SaveResult status = bb::SaveResult::cancelled;
	unsigned request = 0;
	bool reading = false;

	void cancel() {
		++request; // Ignore a late iCloud response after cancellation.
		reading = false;
		pending = {};
		target.reset();
		status = bb::SaveResult::cancelled;
	}
	void pick() {
		cancel();
		reading = true;
		bb::choose_offline_save([this, id = request](bb::ImportedSave file) {
			if (id != request) return;
			reading = false;
			status = file.result;
			pending = std::move(file);
		});
	}
	bool importing() const { return pending.result == bb::SaveResult::ready; }
	const char *notice() const {
		using Result = bb::SaveResult;
		if (reading) return tr("Đang đọc bản lưu…");
		switch (status) {
		case Result::ready: return tr("Chọn ô đích để nhập bản lưu");
		case Result::imported: return tr("Đã nhập bản lưu. Chọn ô để chơi tiếp.");
		case Result::deleted: return tr("Đã xóa bản lưu.");
		case Result::invalid: return tr("Tệp .deche không hợp lệ hoặc bị thiếu dữ liệu.");
		case Result::online: return tr("Không thể dùng bản lưu online ở đây.");
		case Result::too_large: return tr("Tệp vượt quá 16 MB.");
		case Result::read_error: return tr("Không đọc được tệp. Hãy chọn lại.");
		case Result::write_error: return tr("Không thể cập nhật ô lưu. Hãy thử lại.");
		case Result::same_file: return tr("Đây là tệp gốc. Hãy chọn ô khác.");
		case Result::changed: return tr("Ô lưu đã thay đổi. Hãy chọn lại.");
		default: return tr("CHỌN Ô LƯU ĐỂ CHƠI TIẾP (12 Ô LƯU)");
		}
	}
};

struct SettingsPanel {
	float u;
	ImFont *font;

	// Fit native language names, translated labels and map names in their cells.
	void label(const char *text, ImVec2 p, float width, float height, float size,
	           ImU32 color, bool left = false) const {
		float fs = size * u;
		float tw = font->CalcTextSizeA(fs, 1e6f, 0, text).x;
		if (tw > width && tw > 0) {
			fs *= width / tw;
			tw = width;
		}
		p.x += left ? 0 : (width - tw) / 2;
		p.y += (height - fs) / 2;
		ImGui::GetWindowDrawList()->AddText(font, fs, p, color, text);
	}

	void paragraph(const char *text, ImU32 color = muted, float size = 19) const {
		const float w = ImGui::GetContentRegionAvail().x;
		const float fs = size*u;
		const auto p = ImGui::GetCursorScreenPos();
		ImGui::GetWindowDrawList()->AddText(font, fs, p, color, text, nullptr, w);
		ImGui::Dummy({w, font->CalcTextSizeA(fs, 1e6f, w, text).y});
	}

	bool button(const char *id, const char *title, float w, float h, ImU32 bg = field,
	            ImU32 fg = ivory, bool more = false) const {
		const auto p = ImGui::GetCursorScreenPos();
		ImGui::PushStyleColor(ImGuiCol_Button, bg);
		// SDL leaves the pointer on the most recent touch after a tap. Keep
		// that hover subtle, and never obscure the current selection.
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bg == selected ? selected :
			bg == clear ? IM_COL32(255, 255, 255, 12) : IM_COL32(65, 64, 63, 255));
		bool hit = ImGui::Button(id, ImVec2(w, h));
		ImGui::PopStyleColor(2);
		if (ImGui::IsItemVisible()) {
			const float pad = more ? 22 * u : 6 * u;
			label(title, {p.x + pad, p.y}, w - 2 * pad, h, 19, fg);
			if (more) {
				float x = p.x + w - 17 * u, y = p.y + h * .5f;
				auto *draw = ImGui::GetWindowDrawList();
				draw->AddLine({x - 5*u, y - 2*u}, {x, y + 3*u}, amber, 2*u);
				draw->AddLine({x, y + 3*u}, {x + 5*u, y - 2*u}, amber, 2*u);
			}
		}
		// A vertical swipe through a button should scroll, not toggle it.
		return hit && (!ImGui::IsMouseReleased(0) || ImGui::GetIO().MouseDragMaxDistanceSqr[0] < 100*u*u);
	}

	void row(const char *title) const {
		const bool stacked = ImGui::GetContentRegionAvail().x < 610*u;
		float w = stacked ? ImGui::GetContentRegionAvail().x : 148*u;
		float h = (stacked ? 24 : 44)*u;
		label(title, ImGui::GetCursorScreenPos(), w, h, 18, muted, true);
		ImGui::Dummy({w, h});
		if (!stacked) ImGui::SameLine();
	}

	int choices(const char *id, const char *title, const char **labels, int n, int value, bool *picked = nullptr) const {
		ImGui::PushID(id);
		row(title);
		float available = ImGui::GetContentRegionAvail().x;
		const float indent = ImGui::GetCursorPosX();
		// Group options on a single track instead of outlining every button.
		// Wrap the long team and map labels on narrower screens.
		float longest = 0;
		for (int i = 0; i < n; ++i)
			longest = std::max(longest, font->CalcTextSizeA(16*u, 1e6f, 0, labels[i]).x);
		int cols = n;
		if (available / n < longest + 10*u && n != 7)
			cols = n == 6 || n == 5 ? 3 : n == 4 ? 2 : 1;
		for (int i = 0; i < n; ++i) {
			if (i % cols) ImGui::SameLine(0, 0);
			else {
				if (i) ImGui::SetCursorPosX(indent);
				auto p = ImGui::GetCursorScreenPos();
				ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + available, p.y + 44*u},
					IM_COL32(21, 22, 23, 255), 10*u);
			}
			ImGui::PushID(i);
			if (button("##choice", labels[i], available / cols, 44*u,
			           i == value ? selected : clear, i == value ? mint : muted)) {
				value = i;
				if (picked) *picked = true;
			}
			ImGui::PopID();
		}
		ImGui::PopID();
		return value;
	}

	// iOS translates a finger drag into mouse motion. ImGui scroll bars already
	// handle this; also accept swipes beginning in a scrollable content area.
	void scroll_body(bool sliding) const {
		if (sliding || ImGui::GetScrollMaxY() <= 0 || !ImGui::IsMouseDragging(0, 10*u) ||
		    !ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) return;
		const auto &io = ImGui::GetIO();
		const auto start = io.MouseClickedPos[0], origin = ImGui::GetWindowPos();
		if (start.x >= origin.x && start.x < origin.x + ImGui::GetWindowWidth() - ImGui::GetStyle().ScrollbarSize &&
		    start.y >= origin.y && start.y < origin.y + ImGui::GetWindowHeight())
			ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
	}
};

} // namespace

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
	if (menu_button("##play", bb_quick_stage ? tr("Đang vào trận...") : tr("CHƠI MỚI"), 0, true, assets_good && !busy)) {
		sfx.play_sfx(SfxId::ui_click);
		bb_quick_cheats = false; // Always opt in for each new match.
		ImGui::OpenPopup(new_game_popup);
	}
	const bool in_lobby = menu_state == MenuState::multiplayer_menu || menu_state == MenuState::multiplayer_host;
	int save_count = 0;
	if (!in_lobby) {
		for (int s = 1; s <= bb::max_save_slots; ++s) if (bb::has_save_game(s)) ++save_count;
	}
	bool has_save = save_count != 0;
	static OfflineSaveMenu saves;
	std::string save_tag = has_save ? (std::to_string(save_count) + tr("/12 ô")) : tr("Nhập .deche");
	if (menu_button("##continue", tr("TIẾP TỤC TRẬN"), 1, false, assets_good && !busy && !in_lobby, save_tag.c_str())) {
		saves.cancel();
		sfx.play_sfx(SfxId::ui_click);
		ImGui::OpenPopup(tr("Chọn ô lưu trận##home"));
	}
	if (menu_button("##settings", tr("CÀI ĐẶT"), 2, false, true)) ImGui::OpenPopup(settings_popup);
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
	if (bb_load_failed && !busy) status = tr("Không mở được trận. Bản lưu vẫn còn. Hãy thử lại hoặc chọn ô khác.");
	if (!error.empty()) status = tr("Không nạp được dữ liệu · Mở Cài đặt để thử lại");
	if (status) {
		ImVec2 ts = font->CalcTextSizeA(15 * u, 1e6f, 0, status);
		text(status, 15, ImVec2(origin.x + (W - ts.x) / 2, y - 24 * u), IM_COL32(255, 224, 175, 255));
	}

	// Online / LAN hub and lobby live in mobile-online.cpp.
	show_mobile_online(origin, W, H, u, font);
	ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.10f, 0.075f, 0.055f, 0.99f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24 * u, 12 * u));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8 * u, 5 * u));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6 * u);
	ImGui::SetNextWindowPos(ImVec2(origin.x + W / 2, origin.y + H / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(std::min(760 * u, W - 40), 0));
	ImGui::PushFont(fnt.copper.fnt);
	if (ImGui::BeginPopupModal(tr("Chọn ô lưu trận##home"), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
		using Result = bb::SaveResult;
		const SettingsPanel list{u, font};
		const float width = ImGui::GetContentRegionAvail().x;
		const float spacing = ImGui::GetStyle().ItemSpacing.x;
		const bool importing = saves.importing();
		list.label(saves.notice(), ImGui::GetCursorScreenPos(), width, 20*u, 17, amber, true);
		ImGui::Dummy({width, 20*u});
		ImGui::Separator();
		for (int s = 1; s <= bb::max_save_slots; ++s) {
			ImGui::PushID(s);
			const auto meta = World::peek_save(bb::save_game_path(s, true));
			const bool occupied = bb::has_save_game(s);
			std::string label;
			if (meta.exists) {
				const char *mtitle = meta.map_mode == 1
					? tr(pc_random_maps[meta.random_map % pc_random_map_count].title)
					: pc_maps[meta.map_index % pc_map_count].title;
				std::string cname = !old_lang.civ_names.empty() ? old_lang.civ_names[unsigned(meta.civ) % old_lang.civ_names.size()] : "";
				char lbl[192];
				snprintf(lbl, sizeof lbl, tr("Ô #%2d  ·  %s (%ux%u)  ·  %s  ·  %u người"), s, mtitle, meta.width, meta.height, cname.c_str(), meta.player_count);
				label = lbl;
			} else {
				label = std::string(tr("Ô #")) + std::to_string(s) +
				        (occupied ? tr("  ·  [Không đọc được]") : tr("  ·  [Trống]"));
			}
			const bool deletable = occupied && !importing && !saves.reading;
			ImGui::BeginDisabled(saves.reading || (!importing && !meta.exists));
			const bool tap = list.button("##slot", label.c_str(), width - (deletable ? 94*u + spacing : 0),
			                             32*u, importing && !occupied ? selected : field);
			ImGui::EndDisabled();
			if (tap && importing) {
				bb::SaveTarget slot(s);
				saves.status = saves.pending.install(slot);
				if (saves.status == Result::confirm) {
					saves.target = slot;
					saves.target_label = label;
				} else if (saves.status == Result::imported) saves.pending = {};
			} else if (tap) {
				sfx.play_sfx(SfxId::ui_click);
				ImGui::CloseCurrentPopup();
				bb_load_game(s);
			}
			if (deletable) {
				ImGui::SameLine();
				if (list.button("##delete", tr("Xóa"), 94*u, 32*u, field, amber)) {
					saves.target.emplace(s);
					saves.target_label = label;
				}
			}
			ImGui::PopID();
		}
		const float half = (width - spacing) / 2;
		if (importing || saves.reading) {
			if (list.button("##cancel-import", tr("Hủy nhập"), half, 44*u)) saves.cancel();
		} else if (list.button("##import", tr("Nhập .deche"), half, 44*u, selected, mint)) saves.pick();
		ImGui::SameLine();
		if (list.button("##close", tr("Đóng"), half, 44*u)) {
			saves.cancel();
			ImGui::CloseCurrentPopup();
		}
		if (saves.target) {
			constexpr auto dialog = "###deche-confirm-offline-slot";
			ImGui::OpenPopup(dialog);
			ImGui::SetNextWindowPos(ImVec2(origin.x+W/2, origin.y+H/2), ImGuiCond_Always, ImVec2(.5f,.5f));
			ImGui::SetNextWindowSize(ImVec2(std::min(W-60*u, 600*u), 0));
			if (ImGui::BeginPopupModal(dialog, nullptr, ImGuiWindowFlags_AlwaysAutoResize |
			                           ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings)) {
				const float w = ImGui::GetContentRegionAvail().x;
				auto line = [&](const char *label, ImU32 color) {
					list.label(label, ImGui::GetCursorScreenPos(), w, 34*u, 19, color);
					ImGui::Dummy({w, 34*u});
				};
				line(importing ? tr("Ghi đè bản lưu này?") : tr("Xóa bản lưu này?"), amber);
				line(saves.target_label.c_str(), ivory);
				line(tr("Không thể hoàn tác."), muted);
				const float button = (w - spacing) / 2;
				if (list.button("##keep", tr("Hủy"), button, 44*u)) {
					saves.target.reset();
					saves.status = importing ? Result::ready : Result::cancelled;
					ImGui::CloseCurrentPopup();
				}
				ImGui::SameLine();
				if (list.button("##confirm", importing ? tr("Ghi đè") : tr("Xóa"), button, 44*u, IM_COL32(124,48,40,255))) {
					saves.status = importing ? saves.pending.install(*saves.target, true) : saves.target->remove(true);
					if (saves.status == Result::imported) saves.pending = {};
					saves.target.reset();
					ImGui::CloseCurrentPopup();
				}
				ImGui::EndPopup();
			}
		}
		ImGui::EndPopup();
	}
	// Keep the art visible around a fixed shell. Only the active page scrolls.
	const SettingsPanel panel{u, font};
	const ImVec2 center(origin.x + W/2, origin.y + H/2);
	const float panel_w = std::min(864*u, W - 40*u);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 18*u);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1*u);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20*u, 16*u));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10*u);
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10*u, 8*u));
	ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(34, 33, 33, 254));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(246, 212, 162, 68));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(77, 77, 73, 255));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(66, 106, 95, 255));
	ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(255, 240, 217, 35));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(131, 128, 121, 255));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, clear);
	ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(.5f, .5f));
	ImGui::SetNextWindowSize(ImVec2(panel_w, H - 32*u));
	const auto modal_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
	// Distinct modal IDs keep the skirmish flow and the app preferences independent.
	const bool setup = ImGui::IsPopupOpen(new_game_popup);
	if (ImGui::BeginPopupModal(setup ? new_game_popup : settings_popup, nullptr, modal_flags)) {
		auto save = [&]() { cfg.game_dir = game_dir; cfg.autostart = assets_good; cfg.save(cfg.path.empty() ? "config.ini" : cfg.path); };
		auto *state = ImGui::GetStateStorage();
		auto tab_id = ImGui::GetID("current-page");
		const int tab_count = setup ? 2 : 4;
		int tab = ImGui::IsWindowAppearing() ? 0 : std::clamp(state->GetInt(tab_id), 0, tab_count-1);
		auto *draw = ImGui::GetWindowDrawList();
		const float content_w = ImGui::GetContentRegionAvail().x;
		const bool compact = content_w < 650*u;
		const float heading_w = compact ? content_w : 188*u;
		const auto start = ImGui::GetCursorScreenPos();
		const float heading_h = (compact ? 32 : 52)*u;
		for (int i = 0; i < 3; ++i) {
			float x = start.x, y = start.y + heading_h/2 + (i-1)*8*u;
			draw->AddLine({x, y}, {x+24*u, y}, amber, 2*u);
			draw->AddCircleFilled({x + (i == 1 ? 17 : 7)*u, y}, 3.5f*u, amber);
		}
		panel.label(setup ? tr("Trận mới") : tr("Cài đặt"), {start.x + 38*u, start.y}, heading_w - 46*u, heading_h, 27, ivory, true);
		ImGui::Dummy({heading_w, heading_h});
		if (!compact) ImGui::SameLine(0, 0);
		const auto tabs_start = ImGui::GetCursorScreenPos();
		const float tw = ImGui::GetContentRegionAvail().x / tab_count;
		const char *setup_tabs[] = {tr("Bản đồ & người chơi"), tr("Luật chơi & đời khởi đầu")};
		const char *settings_tabs[] = {tr("Hình & âm thanh"), tr("Ngôn ngữ"), tr("Giới thiệu"), tr("Ghi công")};
		const auto tabs = setup ? setup_tabs : settings_tabs;
		for (int i = 0; i < tab_count; ++i) {
			if (i) ImGui::SameLine(0, 0);
			ImGui::PushID(i);
			if (panel.button("##page", tabs[i], tw, 52*u, clear, i == tab ? amber : muted)) tab = i;
			ImGui::PopID();
		}
		state->SetInt(tab_id, tab);
		const auto line_id = ImGui::GetID("tab-line");
		float line = ImGui::IsWindowAppearing() ? float(tab) : state->GetFloat(line_id);
		line += (tab-line) * std::min(1.f, ImGui::GetIO().DeltaTime * 18);
		state->SetFloat(line_id, line);
		float x0 = tabs_start.x + tw*line;
		draw->AddRectFilled({x0 + tw*.12f, tabs_start.y + 49*u}, {x0 + tw*.88f, tabs_start.y + 52*u}, amber, 2*u);

		bool sliding = false;
		const char *setup_pages[] = {"##match-body", "##rules-body"};
		const char *settings_pages[] = {"##display-body", "##language-body", "##about-body", "##credits-body"};
		const float body_h = ImGui::GetContentRegionAvail().y - 64*u;
		if (ImGui::BeginChild(setup ? setup_pages[tab] : settings_pages[tab], ImVec2(0, body_h))) {
			if (!error.empty()) {
				ImGui::TextWrapped("%s", error.c_str());
				ImGui::BeginDisabled(busy);
				if (ImGui::Button(tr("Thử lại dữ liệu"), ImVec2(-1, 52*u))) {
					bb::import_game_data(true);
					std::string dir = bb::find_game_dir();
					if (!dir.empty()) verify_game_data(dir);
				}
				ImGui::EndDisabled();
			}
			auto toggle = [&](const char *id, const char *title, bool &value) {
				const float w = ImGui::GetContentRegionAvail().x;
				const auto p = ImGui::GetCursorScreenPos();
				bool hit = panel.button(id, "", w, 60*u);
				if (hit) value = !value;
				panel.label(title, {p.x+18*u, p.y}, w - 108*u, 60*u, 20, ivory, true);
				auto *body = ImGui::GetWindowDrawList();
				float right = p.x + w - 18*u;
				body->AddRectFilled({right-54*u, p.y+15*u}, {right, p.y+45*u},
					value ? IM_COL32(59, 146, 124, 255) : IM_COL32(97, 95, 92, 255), 15*u);
				body->AddCircleFilled({right - (value ? 15 : 39)*u, p.y + 30*u}, 11*u, ivory);
				return hit;
			};
			if (setup && tab == 0) {
				const char *rivals[] = {"1", "2", "3", "4", "5", "6", "7"};
				const char *teams[] = {tr("Tự do"), tr("2 Đội"), tr("3 Đội"), tr("4 Đội"), tr("Ngẫu nhiên"), tr("Tùy chỉnh")};
				const char *levels[] = {tr("Dễ"), tr("Vừa"), tr("Khó")};
				const char *map_modes[] = {tr("Địa hình PC"), tr("Ngẫu nhiên"), tr("Chiến dịch")};
				const char *rmap_sizes[] = {"72×72", "120×120", "168×168", "250×250"};
				bool open_maps = false;
				int mode = panel.choices("mode", tr("Kiểu bản đồ"), map_modes, 3, cfg.map_mode, &open_maps);
				const char *map_action = mode == 1 ? tr("Chọn mẫu bản đồ") :
					mode == 2 ? tr("Chọn màn chiến dịch") : tr("Chọn bản đồ");
				int rmap = cfg.random_map, rsize = cfg.random_size, size = cfg.map_size;
				const auto &names = old_lang.civ_names;
				const float available = ImGui::GetContentRegionAvail().x;
				const bool paired = !names.empty() && available >= 530*u;
				const float map_w = paired ? (available - 10*u) * .5f : available;
				const auto &map = pc_maps[size];
				const auto &rm = pc_random_maps[unsigned(rmap) % pc_random_map_count];
				std::string title = mode == 1
					? std::string(tr(rm.title)) + "  ·  " + rmap_sizes[unsigned(rsize) % 4]
					: std::string(map.title) + "  ·  " + std::to_string(map.size) + "×" + std::to_string(map.size);
				static int page = 0;
				// A mode is not a map. Tapping even the active mode opens its named
				// choices. The selected name and size remain visible after closing.
				const auto map_pos = ImGui::GetCursorScreenPos();
				const float map_h = 62*u;
				const bool pick = panel.button("##pick-map", "", map_w, map_h, field, ivory, true);
				panel.label(map_action, {map_pos.x+16*u, map_pos.y+5*u}, map_w-50*u, 22*u, 16, amber, true);
				panel.label(title.c_str(), {map_pos.x+16*u, map_pos.y+26*u}, map_w-50*u, 30*u, 20, ivory, true);
				if (pick || open_maps) {
					page = size / 8;
					ImGui::OpenPopup("###maps");
				}
				if (!names.empty()) {
					if (paired) ImGui::SameLine();
					cfg.civilization %= int(names.size());
					std::string civ = tr("Văn minh  ·  ") + names[cfg.civilization];
					if (panel.button("##pick-civ", civ.c_str(), map_w, paired ? map_h : 44*u, field, ivory, true))
						ImGui::OpenPopup("###civilizations");
				}
				// Nested selectors share a bounded list and a reachable close action.
				auto picker = [&](const char *id, const char *heading, int columns, int count, int current,
				                  auto text_for, auto choose, bool paged) {
					const float w = std::min(panel_w, 730*u);
					ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(.5f, .5f));
					ImGui::SetNextWindowSize({w, std::min(552*u, (144 + ((count+columns-1)/columns)*54)*u)});
					if (!ImGui::BeginPopupModal(id, nullptr, modal_flags)) return;
					panel.label(heading, ImGui::GetCursorScreenPos(), ImGui::GetContentRegionAvail().x, 38*u, 23, amber, true);
					ImGui::Dummy({1, 38*u});
					if (ImGui::BeginChild("##list", {0, -56*u})) {
						const float cell = (ImGui::GetContentRegionAvail().x - (columns-1)*10*u) / columns;
						for (int i = 0; i < count; ++i) {
							if (i % columns) ImGui::SameLine();
							ImGui::PushID(i);
							const std::string name = text_for(i);
							if (panel.button("##item", name.c_str(), cell, 46*u, i == current ? selected : field,
							                 i == current ? mint : ivory)) {
								choose(i);
								ImGui::CloseCurrentPopup();
							}
							ImGui::PopID();
						}
						panel.scroll_body(false);
					}
					ImGui::EndChild();
					const int total = (pc_map_count+7)/8;
					float width = ImGui::GetContentRegionAvail().x;
					std::string close = tr("Đóng");
					if (paged) {
						width = (width - 20*u) / 3;
						close += "   " + std::to_string(page+1) + "/" + std::to_string(total);
						if (panel.button("##prev", tr("Trang trước"), width, 48*u)) page = (page+total-1)%total;
						ImGui::SameLine();
					}
					if (panel.button("##close", close.c_str(), width, 48*u, selected, mint)) ImGui::CloseCurrentPopup();
					if (paged) {
						ImGui::SameLine();
						if (panel.button("##next", tr("Trang sau"), width, 48*u)) page = (page+1)%total;
					}
					ImGui::EndPopup();
				};
				if (mode == 1) {
					picker("###maps", map_action, compact ? 1 : 2, pc_random_map_count, rmap,
						[](int i) { return tr(pc_random_maps[i].title); }, [&](int i) { rmap = i; }, false);
					rsize = panel.choices("size", tr("Kích thước"), rmap_sizes, 4, rsize);
				} else {
					picker("###maps", map_action, 1, std::min(8, pc_map_count - page*8), size - page*8,
						[](int i) {
							const auto &m = pc_maps[page*8+i];
							return std::string(m.title) + "   ·   " + std::to_string(m.size) + "×" + std::to_string(m.size) + tr("   ·   Nước ") +
								std::to_string(m.water_percent) + tr("%   Rừng ") + std::to_string(m.forest_percent) + "%";
						}, [&](int i) { size = page*8+i; }, true);
				}
				if (!names.empty()) {
					picker("###civilizations", tr("Nền văn minh"), compact ? 2 : 4, int(names.size()), cfg.civilization,
						[&](int i) { return names[i]; }, [&](int i) { cfg.civilization = i; save(); }, false);
				}

				panel.row(tr("Màu quân"));
				// Swatches preserve all eight recognizable colors without filling the row with bright tiles.
				const ImU32 colors[] = {
					IM_COL32(100,194,255,255), IM_COL32(255,94,71,255), IM_COL32(255,230,71,255),
					IM_COL32(196,135,255,255), IM_COL32(255,158,66,255), IM_COL32(69,235,179,255),
					IM_COL32(255,156,201,255), IM_COL32(245,245,245,255)
				};
				float sw = ImGui::GetContentRegionAvail().x;
				const float auto_w = std::min(sw*.24f, 116*u);
				const bool wrap = sw - auto_w < 8*44*u;
				if (panel.button("##auto", tr("Tự động"), wrap ? sw : auto_w, 44*u,
				                 cfg.player_color == 0 ? selected : field, cfg.player_color == 0 ? mint : ivory)) {
					cfg.player_color = 0;
					save();
				}
				for (int i = 0; i < 8; ++i) {
					if (i || !wrap) ImGui::SameLine(0, 0);
					ImGui::PushID(i);
					float cw = (wrap ? sw : sw-auto_w) / 8;
					auto a = ImGui::GetCursorScreenPos();
					if (panel.button("##color", "", cw, 44*u, clear)) {
						cfg.player_color = i+1;
						save();
					}
					const ImVec2 mid(a.x + cw/2, a.y + 22*u);
					auto *body = ImGui::GetWindowDrawList();
					if (i+1 == cfg.player_color) body->AddCircle(mid, 20*u, ivory, 0, 2*u);
					body->AddCircleFilled(mid, 15*u, colors[i]);
					panel.label(std::to_string(i+1).c_str(), a, cw, 44*u, 16, IM_COL32(26, 24, 20, 255));
					ImGui::PopID();
				}
				int level = panel.choices("level", tr("Độ khó AI"), levels, 3, cfg.difficulty);
				int count = cfg.opponents, tmode = cfg.team_mode;
				if (mode == 2) {
					panel.paragraph(tr("Số phe và liên minh do màn chiến dịch quy định."), amber);
				} else {
					count = 1 + panel.choices("rivals", tr("Đối thủ"), rivals, 7, count-1);
					tmode = panel.choices("teams", tr("Chia đội"), teams, 6, tmode);
				}
				if (mode != 2 && tmode == 5) {
					panel.row(tr("Chạm đổi đội:"));
					const int slots = std::min(count+1, 8);
					float total = ImGui::GetContentRegionAvail().x;
					const float indent = ImGui::GetCursorPosX();
					int columns = std::max(1, std::min(slots, int(total/(90*u))));
					for (int i = 0; i < slots; ++i) {
						if (i%columns) ImGui::SameLine();
						else if (i) ImGui::SetCursorPosX(indent);
						ImGui::PushID(i);
						char label[64];
						snprintf(label, sizeof label, tr("%s:Đ%d"), i == 0 ? tr("Bạn") : ("A"+std::to_string(i)).c_str(), cfg.custom_teams[i]);
						if (panel.button("##team", label, (total - (columns-1)*10*u)/columns, 44*u)) {
							cfg.custom_teams[i] = (cfg.custom_teams[i] % 8)+1;
							save();
						}
						ImGui::PopID();
					}
				}
				if (level != cfg.difficulty || size != cfg.map_size || count != cfg.opponents || tmode != cfg.team_mode ||
				    mode != cfg.map_mode || rmap != cfg.random_map || rsize != cfg.random_size) {
					cfg.difficulty = level; cfg.map_size = size; cfg.opponents = count;
					cfg.team_mode = tmode; cfg.map_mode = mode; cfg.random_map = rmap; cfg.random_size = rsize;
					save();
				}
			} else if (setup) {
				const char *speeds[] = {tr("Chậm 0,75×"), tr("Chuẩn 1×"), tr("Nhanh 1,5×")};
				const char *resources[] = {tr("Tiêu chuẩn"), tr("Dồi dào"), tr("Đấu sinh tử")};
				int player_age = cfg.player_start_age, ai_age = cfg.ai_start_age;
				if (cfg.map_mode == 2) {
					panel.paragraph(tr("Chiến dịch quy định đời khởi đầu và tài nguyên."), amber);
				} else {
					const char *ages[] = {tr("Du mục"), tr("I · Đá"), tr("II · Công cụ"), tr("III · Đồng"), tr("IV · Sắt"), tr("Hậu Sắt")};
					player_age = panel.choices("player-age", tr("Đời của bạn"), ages, 6, player_age);
					if (player_age != 0) {
						ai_age = 1 + panel.choices("ai-age", tr("Đời của AI"), ages+1, 5, ai_age-1);
						if (player_age == 5 || ai_age == 5)
							panel.paragraph(tr("Hậu Sắt: hoàn tất các công nghệ của văn minh đó."), amber);
					} else {
						panel.paragraph(tr("Du mục: mọi phe bắt đầu ở đời Đá, chưa có nhà chính."), amber);
					}
				}
				if (cfg.map_mode != 2) {
					ImGui::Separator();
					const char *rules[] = {tr("Tiêu chuẩn"), tr("Tính điểm"), tr("Giới hạn thời gian")};
					const int rule = panel.choices("victory", tr("Điều kiện thắng"), rules, 3, cfg.victory_mode);
					if (rule != cfg.victory_mode) { cfg.victory_mode = rule; save(); }
					if (rule == int(ScoreMode::score)) {
						panel.row(tr("Mốc điểm"));
						const float width = ImGui::GetContentRegionAvail().x;
						const float step = width * .16f;
						int points = cfg.score_target;
						if (panel.button("##minus100", "-100", step, 44*u)) points -= 100;
						ImGui::SameLine(0, 0);
						if (panel.button("##minus1", "-1", step, 44*u)) --points;
						ImGui::SameLine(0, 0);
						ImGui::SetNextItemWidth(width - 4*step);
						ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8*u, std::max(0.f, (44*u-ImGui::GetFontSize())/2)));
						ImGui::InputInt("##score-target", &points, 0, 0, ImGuiInputTextFlags_CharsDecimal);
						ImGui::PopStyleVar();
						ImGui::SameLine(0, 0);
						if (panel.button("##plus1", "+1", step, 44*u)) ++points;
						ImGui::SameLine(0, 0);
						if (panel.button("##plus100", "+100", step, 44*u)) points += 100;
						points = std::clamp(points, 1, int(ScoreGoal::max_points));
						if (points != cfg.score_target) { cfg.score_target = points; save(); }
						panel.paragraph(tr("Đạt điểm trung bình đội đã chọn hoặc chinh phục. Cùng đạt mốc và bằng điểm: hòa."), amber);
					} else if (rule == int(ScoreMode::time)) {
						const char *years[] = {"3000", "5000", "7000", "9000", "11000", "13000", "15000"};
						const int index = panel.choices("years", tr("Thời hạn (năm)"), years, 7, (cfg.time_years-3000)/2000);
						const int duration = 3000 + 2000*index;
						if (duration != cfg.time_years) { cfg.time_years = duration; save(); }
						panel.paragraph(tr("Hết giờ, đội có điểm trung bình cao nhất thắng. Bằng điểm: hòa."), amber);
					}
				}
				const int pace = panel.choices("speed", tr("Tốc độ"), speeds, 3, cfg.pace);
				int rmode = cfg.death_match ? 2 : (cfg.rich_start ? 1 : 0);
				if (cfg.map_mode != 2) rmode = panel.choices("resources", tr("Tài nguyên"), resources, 3, rmode);
				if (player_age != cfg.player_start_age || ai_age != cfg.ai_start_age || pace != cfg.pace ||
				    (rmode == 1) != cfg.rich_start || (rmode == 2) != cfg.death_match) {
					cfg.player_start_age = player_age; cfg.ai_start_age = ai_age;
					cfg.pace = pace; cfg.rich_start = rmode == 1; cfg.death_match = rmode == 2;
					save();
				}
				ImGui::Separator();
				if (toggle("##fog", tr("Có sương mù"), cfg.fog_of_war)) save();
				if (toggle("##revealed", tr("Mở sẵn bản đồ"), cfg.reveal_map)) save();
				if (toggle("##light", tr("Sáng toàn phần"), cfg.full_light)) save();
				toggle("##cheats", tr("Cho phép mã cheat"), bb_quick_cheats);
			} else if (tab == 0) {
				const char *levels[] = {tr("Dịu"), tr("Chuẩn"), tr("Sáng")};
				int light = panel.choices("brightness", tr("Ánh sáng"), levels, 3, cfg.brightness);
				if (light != cfg.brightness) { cfg.brightness = light; save(); }
				ImGui::Spacing();
				ImGui::Separator();
				ImGui::Spacing();
				auto audio_row = [&](bool music) {
					ImGui::PushID(music ? "music" : "sfx");
					bool enabled = music ? sfx.is_enabled_music() : sfx.is_enabled_sound();
					if (toggle("##enabled", music ? tr("Nhạc nền") : tr("Hiệu ứng âm thanh"), enabled)) {
						if (music) sfx.set_enable_music(enabled);
						else sfx.set_enable_sound(enabled);
						save();
					}
					float volume = music ? sfx.get_music_volume() : sfx.get_sound_volume();
					char readout[80];
					snprintf(readout, sizeof readout, tr("Âm lượng %.1f"), volume);
					panel.row(readout);
					ImGui::PushStyleColor(ImGuiCol_FrameBg, field);
					ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(63, 62, 61, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgActive, selected);
					ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10*u, 12*u));
					ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 32*u);
					ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 12*u);
					ImGui::SetNextItemWidth(-1);
					if (ImGui::SliderFloat("##volume", &volume, 0.f, 1.f, "", ImGuiSliderFlags_NoInput | ImGuiSliderFlags_NoRoundToFormat)) {
						if (music) sfx.set_music_volume(volume);
						else sfx.set_sound_volume(volume);
					}
					sliding |= ImGui::IsItemActive();
					if (ImGui::IsItemDeactivatedAfterEdit()) save();
					ImGui::PopStyleVar(3);
					ImGui::PopStyleColor(3);
					ImGui::PopID();
				};
				audio_row(true);
				audio_row(false);
			} else if (tab == 1) {
				struct Language { UiLanguage value; const char *native; };
				static constexpr Language languages[] = {
					{UiLanguage::Vietnamese, "Tiếng Việt"}, {UiLanguage::English, "English"},
					{UiLanguage::Spanish, "Español"}, {UiLanguage::French, "Français"},
					{UiLanguage::Portuguese, "Português (Brasil)"}, {UiLanguage::Indonesian, "Bahasa Indonesia"},
				};
				const float width = ImGui::GetContentRegionAvail().x;
				const int columns = width >= 520*u ? 2 : 1;
				const float card_w = (width - (columns-1)*10*u) / columns;
				panel.label(tr("Chọn ngôn ngữ"), ImGui::GetCursorScreenPos(), width, 40*u, 21, ivory, true);
				ImGui::Dummy({1, 40*u});
				int index = 0;
				for (auto &language : languages) {
					if (index++ % columns) ImGui::SameLine();
					ImGui::PushID(int(language.value));
					const auto p = ImGui::GetCursorScreenPos();
					const bool active = cfg.language == language.value;
					if (panel.button("##language", "", card_w, 78*u, active ? selected : field) && !active) {
						cfg.language = language.value;
						set_ui_language(cfg.language);
						save();
					}
					panel.label(language.native, {p.x+18*u, p.y}, card_w - 74*u, 78*u, 21, active ? mint : ivory, true);
					auto *body = ImGui::GetWindowDrawList();
					ImVec2 radio(p.x + card_w - 30*u, p.y + 39*u);
					body->AddCircle(radio, 11*u, active ? mint : IM_COL32(145,143,138,255), 0, 2*u);
					if (active) body->AddCircleFilled(radio, 6*u, mint);
					ImGui::PopID();
				}
				if (cfg.language == UiLanguage::Portuguese || cfg.language == UiLanguage::Indonesian) {
					ImGui::Spacing();
					ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(muted));
					ImGui::TextWrapped("%s", tr("Một số màn có thể dùng tiếng Anh"));
					ImGui::PopStyleColor();
				}
			} else if (tab == 2) {
				ImGui::Spacing();
				panel.paragraph("Đế Chế Rebuild 1", amber, 31);
				panel.paragraph("© iOSVN", ivory, 21);
				ImGui::Spacing();
				ImGui::Separator();
				ImGui::Spacing();
				panel.paragraph(tr("Bản dựng lại dành cho iPhone và iPad do cộng đồng phát triển."));
				panel.paragraph(tr("Chơi đơn với tối đa 7 đối thủ AI hoặc tạo phòng để chơi cùng bạn bè."));
				ImGui::Spacing();
				panel.paragraph(tr("Dự án độc lập, không được Microsoft tài trợ hay xác nhận."));
				panel.paragraph("github.com/iOSVNNews/DeChe-iOS", mint);
				ImGui::Separator();
				const auto log_id = ImGui::GetID("export-result");
				if (ImGui::IsWindowAppearing()) state->SetInt(log_id, 0);
				if (panel.button("##export-log", tr("Xuất log"), ImGui::GetContentRegionAvail().x, 46*u, selected, mint))
					state->SetInt(log_id, bb::diag::export_log() ? 1 : -1);
				const int result = state->GetInt(log_id);
				if (result > 0)
					panel.paragraph(tr("Đã lưu: Tệp > Trên iPhone/iPad > Đế Chế Rebuild 1 > DeChe-diagnostics.txt"), mint, 17);
				else if (result < 0)
					panel.paragraph(tr("Không lưu được log. Hãy kiểm tra dung lượng trống rồi thử lại."), amber, 17);
				panel.paragraph(tr("Chỉ ghi thời gian, nền tảng, bản dựng, chế độ, ô lưu và mã sự kiện. Không tự gửi log."), muted, 17);
			} else {
				panel.paragraph(tr("Bản iOS"), amber, 21);
				panel.paragraph("© 2026 iOSVN  ·  GPL-3.0-or-later", ivory);
				panel.paragraph(tr("Engine gốc"), amber, 21);
				panel.paragraph("Folkert van Verseveld  ·  aoe (8894335d)  ·  Apache-2.0", ivory);
				panel.paragraph(tr("Thư viện & phông chữ"), amber, 21);
				panel.paragraph("Dear ImGui · MIT     /     Tracy · BSD-3-Clause     /     SDL2, SDL2_mixer · zlib");
				panel.paragraph("miniz 1.09 · Rich Geldreich (public domain)     /     Open Sans · SIL OFL");
				panel.paragraph(tr("Tài nguyên gốc"), amber, 21);
				panel.paragraph("Age of Empires · Rise of Rome  /  Microsoft, Ensemble Studios", ivory);
				panel.paragraph(tr("Giấy phép mã nguồn không cấp quyền sử dụng tài nguyên game."));
			}
			panel.scroll_body(sliding);
		}
		ImGui::EndChild();
		ImGui::Separator();
		if (setup) {
			const float back_w = std::min(220*u, content_w*.36f);
			if (panel.button("##back", tr("Quay lại"), back_w, 46*u)) ImGui::CloseCurrentPopup();
			ImGui::SameLine();
			ImGui::BeginDisabled(!assets_good || busy || in_lobby);
			if (panel.button("##launch", tr("BẮT ĐẦU TRẬN"), ImGui::GetContentRegionAvail().x, 46*u, selected, mint)) {
				ImGui::CloseCurrentPopup();
				sfx.play_sfx(SfxId::ui_click);
				bb_quick_game();
			}
			ImGui::EndDisabled();
		} else {
			const auto footer = ImGui::GetCursorScreenPos();
			const float close_w = std::min(content_w*.38f, 200*u);
			if (tab <= 1) panel.label(tr("Áp dụng ngay khi chọn"), footer, content_w - close_w - 14*u, 46*u, 17, muted, true);
			ImGui::SetCursorScreenPos({footer.x + content_w - close_w, footer.y});
			if (panel.button("##close", tr("Đóng"), close_w, 46*u, selected, mint)) ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	ImGui::PopStyleColor(7);
	ImGui::PopStyleVar(6);
	ImGui::PopFont();
	ImGui::PopStyleVar(3);
	ImGui::PopStyleColor();
	ImGui::End();
	ImGui::PopStyleVar(2);
}

} // namespace aoe
