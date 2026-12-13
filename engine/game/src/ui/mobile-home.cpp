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
	if (menu_button("##play", bb_quick_stage ? "Đang vào trận..." : "CHƠI NGAY", 0, true, assets_good && !busy)) {
		sp_player_ui_count = cfg.opponents + 1; sp_player_count = sp_player_ui_count + 1;
		sfx.play_sfx(SfxId::ui_click);
		bb_quick_game();
	}
	bool has_save = bb::has_save_game();
	if (menu_button("##continue", "TIẾP TỤC TRẬN", 1, false, assets_good && !busy && has_save, has_save ? "Đã lưu" : "Chưa lưu")) {
		sfx.play_sfx(SfxId::ui_click);
		bb_load_game();
	}
	if (menu_button("##settings", "CÀI ĐẶT", 2, false, true)) ImGui::OpenPopup("Cài đặt##home");

	std::string error;
	{ std::lock_guard<std::mutex> lk(m_async); error = bb_data_error; }
	const char *status = busy ? (bb_quick_stage ? "Đang vào trận..." : "Đang chuẩn bị dữ liệu...") : nullptr;
	if (!error.empty()) status = "Không nạp được dữ liệu · Mở Cài đặt để thử lại";
	if (status) {
		ImVec2 ts = font->CalcTextSizeA(15 * u, 1e6f, 0, status);
		text(status, 15, ImVec2(origin.x + (W - ts.x) / 2, y + 3 * (bh + gap) + 7 * u), IM_COL32(255, 224, 175, 255));
	}
	ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.10f, 0.075f, 0.055f, 0.99f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24 * u, 12 * u));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8 * u, 5 * u));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6 * u);
	ImGui::SetNextWindowPos(ImVec2(origin.x + W / 2, origin.y + H / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(std::min(742 * u, W - 50), 0));
	ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(W - 50, H - 40 * u));
	ImGui::PushFont(fnt.copper.fnt);
	if (ImGui::BeginPopupModal("Cài đặt##home", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
		auto save = [&]() { cfg.game_dir = game_dir; cfg.autostart = assets_good; cfg.save("config.ini"); };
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
		const char *resources[] = {"Tiêu chuẩn", "Dồi dào", "Death Match"};
		const char *teams[] = {"Tự do", "2 phe", "Ngẫu nhiên"};
		const char *levels[] = {"Dễ", "Vừa", "Khó"};
		const char *map_modes[] = {"Địa hình (64)", "Random (10)", "Chiến dịch (64)"};
		const char *rmap_sizes[] = {"72×72", "120×120", "168×168", "250×250"};
		int mode = choices("Kiểu bản đồ", map_modes, 3, cfg.map_mode);
		int rmap = cfg.random_map;
		int rsize = cfg.random_size;
		int size = cfg.map_size;
		float half_w = !old_lang.civ_names.empty() ? (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f : -1.0f;
		if (mode == 1) {
			const auto &rm = pc_random_maps[unsigned(rmap) % pc_random_map_count];
			std::string rtitle = std::string(rm.title) + "  ·  " + rmap_sizes[unsigned(rsize) % 4];
			if (ImGui::Button(rtitle.c_str(), ImVec2(half_w, 42 * u))) ImGui::OpenPopup("Random Map PC");
			ImGui::SetNextWindowSize(ImVec2(std::min(W - 40, 730 * u), 0));
			if (ImGui::BeginPopupModal("Random Map PC", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
				for (int i = 0; i < pc_random_map_count; ++i) {
					if (i % 2) ImGui::SameLine();
					if (ImGui::Button(pc_random_maps[i].title, ImVec2(320 * u, 44 * u))) {
						rmap = i; ImGui::CloseCurrentPopup();
					}
				}
				if (ImGui::Button("Đóng", ImVec2(-1, 48 * u))) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
		} else {
			const auto &map = pc_maps[size];
			std::string title = std::string(map.title)+"  ·  "+std::to_string(map.size)+"×"+std::to_string(map.size);
			if (ImGui::Button(title.c_str(),ImVec2(half_w,42*u))) {
				page = size/8;
				ImGui::OpenPopup("Bản đồ PC");
			}
			ImGui::SetNextWindowSize(ImVec2(std::min(W-40,730*u),0));
			if (ImGui::BeginPopupModal("Bản đồ PC",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
				for (int i=page*8; i<std::min(pc_map_count,page*8+8); ++i) {
					auto &m = pc_maps[i];
					std::string name = std::string(m.title)+"   ·   "+std::to_string(m.size)+"   ·   Nước "+std::to_string(m.water_percent)+"%   Rừng "+std::to_string(m.forest_percent)+"%";
					if (ImGui::Button(name.c_str(),ImVec2(-1,42*u))) {size=i; ImGui::CloseCurrentPopup();}
				}
				float width=(ImGui::GetContentRegionAvail().x-2*ImGui::GetStyle().ItemSpacing.x)/3;
				int pages=(pc_map_count+7)/8;
				if (ImGui::Button("Trang trước",ImVec2(width,48*u))) page=(page+pages-1)%pages;
				ImGui::SameLine();
				if (ImGui::Button(("Đóng   "+std::to_string(page+1)+"/"+std::to_string(pages)).c_str(),ImVec2(width,48*u))) ImGui::CloseCurrentPopup();
				ImGui::SameLine();
				if (ImGui::Button("Trang sau",ImVec2(width,48*u))) page=(page+1)%pages;
				ImGui::EndPopup();
			}
		}
		if (!old_lang.civ_names.empty()) {
			ImGui::SameLine();
			const auto &names = old_lang.civ_names;
			cfg.civilization %= (int)names.size();
			if (ImGui::Button(("Văn minh  ·  "+names[cfg.civilization]).c_str(),ImVec2(-1,42*u))) ImGui::OpenPopup("Nền văn minh");
			if (ImGui::BeginPopupModal("Nền văn minh",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
				for (unsigned i=0; i<names.size(); ++i) {
					if (i%4) ImGui::SameLine();
					if (ImGui::Button(names[i].c_str(),ImVec2(158*u,58*u))) {
						cfg.civilization = i; save(); ImGui::CloseCurrentPopup();
					}
				}
				if (ImGui::Button("Đóng",ImVec2(-1,48*u))) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
		}
		if (mode == 1) rsize = choices("Kích thước", rmap_sizes, 4, rsize);
		const char *speeds[] = {"Chậm 0,75×","Chuẩn 1×","Nhanh 1,5×"};
		int pace = choices("Tốc độ", speeds, 3, cfg.pace);
		int level = choices("Độ khó AI", levels, 3, cfg.difficulty);
		int count = 1 + choices("Đối thủ", rivals, 7, cfg.opponents - 1);
		int tmode = choices("Chia đội", teams, 3, cfg.team_mode);
		int rmode = choices("Tài nguyên", resources, 3, cfg.death_match ? 2 : (cfg.rich_start ? 1 : 0));
		bool rich = rmode == 1, dm = rmode == 2;
		if (pace != cfg.pace || level != cfg.difficulty || size != cfg.map_size || count != cfg.opponents ||
		    rich != cfg.rich_start || dm != cfg.death_match || tmode != cfg.team_mode ||
		    mode != cfg.map_mode || rmap != cfg.random_map || rsize != cfg.random_size) {
			cfg.pace = pace; cfg.difficulty = level; cfg.map_size = size; cfg.opponents = count;
			cfg.rich_start = rich; cfg.death_match = dm; cfg.team_mode = tmode;
			cfg.map_mode = mode; cfg.random_map = rmap; cfg.random_size = rsize;
			save();
		}
		bool revealed = cfg.reveal_map;
		if (ImGui::Checkbox("Mở sẵn bản đồ (tắt sương mù)", &revealed)) { cfg.reveal_map = revealed; save(); }
		ImGui::SameLine();
		bool enabled = sfx.is_enabled_sound();
		if (ImGui::Checkbox("Hiệu ứng âm thanh", &enabled)) { sfx.set_enable_sound(enabled); save(); }
		float volume = sfx.get_sound_volume();
		ImGui::SetNextItemWidth(-1);
		if (ImGui::SliderFloat("##volume", &volume, 0, 1, "Âm lượng %.1f")) sfx.set_sound_volume(volume);
		if (ImGui::IsItemDeactivatedAfterEdit()) save();
		if (!error.empty()) {
			ImGui::TextWrapped("%s", error.c_str());
			ImGui::BeginDisabled(busy);
			if (ImGui::Button("Thử lại dữ liệu", ImVec2(-1, 52 * u))) {
				bb::import_game_data(true);
				std::string dir = bb::find_game_dir();
				if (!dir.empty()) verify_game_data(dir);
			}
			ImGui::EndDisabled();
		}
		if (ImGui::Button("Đóng", ImVec2(-1, 48 * u))) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::PopFont();
	ImGui::PopStyleVar(3);
	ImGui::PopStyleColor();
	ImGui::End();
	ImGui::PopStyleVar(2);
}

} // namespace aoe
