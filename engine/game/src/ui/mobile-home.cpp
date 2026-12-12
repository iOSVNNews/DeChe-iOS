#include "../engine.hpp"
#include "bb_ios.h"

namespace aoe {

bool Engine::mobile_home_active() const {
	return menu_state == MenuState::init || menu_state == MenuState::start ||
		menu_state == MenuState::singleplayer_menu || menu_state == MenuState::singleplayer_host ||
		menu_state == MenuState::multiplayer_menu || menu_state == MenuState::multiplayer_host ||
		menu_state == MenuState::editor_menu;
}

void Engine::show_mobile_home() {
	ImGuiIO &io = ImGui::GetIO();
	ImGuiViewport *vp = ImGui::GetMainViewport();
	const float pad = 36, gap = 26;
	const float width = vp->WorkSize.x, height = vp->WorkSize.y;
	const ImVec4 navy(0.035f, 0.055f, 0.09f, 1), card(0.065f, 0.095f, 0.145f, 1);
	const ImVec4 gold(0.94f, 0.69f, 0.30f, 1), white(0.94f, 0.96f, 0.99f, 1);
	const ImVec4 muted(0.58f, 0.65f, 0.75f, 1);
	ImGui::SetNextWindowPos(vp->WorkPos);
	ImGui::SetNextWindowSize(vp->WorkSize);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, navy);
	ImGui::PushStyleColor(ImGuiCol_Text, white);
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.11f, 0.15f, 0.21f, 1));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.17f, 0.23f, 0.31f, 1));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.23f, 0.30f, 0.38f, 1));
	ImGui::PushStyleColor(ImGuiCol_FrameBg, card);
	ImGui::PushStyleColor(ImGuiCol_SliderGrab, gold);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 14);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(20, 14));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(14, 16));
	ImGui::Begin("##mobile-home", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
	ImGui::SetWindowFontScale(1.25f);
	ImGui::TextColored(gold, "ĐẾ CHẾ REBUILD");
	ImGui::SameLine();
	ImGui::TextColored(muted, "  /  CHƠI ĐƠN");
	float content = width - 2 * pad;
	float left = content * 0.53f;
	float right = content - left - gap;
	float y = pad + 80;
	ImGui::SetCursorPos(ImVec2(pad, y));
	ImGui::BeginGroup();
	ImGui::PushTextWrapPos(pad + left);
	ImGui::SetWindowFontScale(2.25f);
	ImGui::TextUnformatted("Xây đế chế.\nChinh phục đối thủ.");
	ImGui::SetWindowFontScale(1.20f);
	ImGui::Dummy(ImVec2(0, 4));
	ImGui::TextColored(muted, "Một trận đấu với máy, ngay trên iPhone.");
	ImGui::TextColored(muted, "Không tài khoản. Không cần Internet.");
	ImGui::Dummy(ImVec2(0, 18));
	bool busy = bb_loading_data || bb_quick_stage != 0;
	ImGui::PushStyleColor(ImGuiCol_Button, gold);
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 0.79f, 0.43f, 1));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.83f, 0.57f, 0.20f, 1));
	ImGui::PushStyleColor(ImGuiCol_Text, navy);
	ImGui::BeginDisabled(!assets_good || busy);
	if (ImGui::Button(bb_quick_stage ? "Đang vào trận..." : "CHƠI NGAY", ImVec2(left - 12, 72))) {
		sp_player_ui_count = 2;
		sp_player_count = 3;
		bb_quick_game();
	}
	ImGui::EndDisabled();
	ImGui::PopStyleColor(4);
	ImGui::SetWindowFontScale(1.0f);
	if (busy) ImGui::TextColored(muted, bb_quick_stage ? "Đang chuẩn bị trận đấu..." : "Đang chuẩn bị hình ảnh và âm thanh...");
	else if (assets_good) ImGui::TextColored(ImVec4(0.38f, 0.80f, 0.64f, 1), "Dữ liệu sẵn sàng  ·  Chơi ngoại tuyến");
	else ImGui::TextColored(muted, "Đang kiểm tra dữ liệu game.");
	ImGui::PopTextWrapPos();
	ImGui::EndGroup();
	ImGui::SetCursorPos(ImVec2(pad + left + gap, y));
	ImGui::PushStyleColor(ImGuiCol_ChildBg, card);
	ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 22);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24, 24));
	ImGui::BeginChild("##help-card", ImVec2(right, height - y - 112), true);
	ImGui::SetWindowFontScale(1.25f);
	if (bb_home_panel == 1) {
		auto save_audio = [&]() { cfg.game_dir = game_dir; cfg.autostart = assets_good; cfg.save("config.ini"); };
		ImGui::TextUnformatted("Âm thanh");
		ImGui::SetWindowFontScale(1.0f);
		bool enabled = sfx.is_enabled_sound();
		if (ImGui::Checkbox("Bật hiệu ứng âm thanh", &enabled)) { sfx.set_enable_sound(enabled); save_audio(); }
		float volume = sfx.get_sound_volume();
		ImGui::SetNextItemWidth(-1);
		if (ImGui::SliderFloat("##volume", &volume, 0, 1, "Âm lượng %.1f")) sfx.set_sound_volume(volume);
		if (ImGui::IsItemDeactivatedAfterEdit()) save_audio();
		ImGui::TextColored(muted, "Thiết lập được lưu trên thiết bị.");
	} else {
		ImGui::TextUnformatted("Chạm là chơi");
		ImGui::SetWindowFontScale(1.0f);
		ImGui::Spacing();
		ImGui::TextWrapped("01  Chạm quân để chọn, chạm mục tiêu để ra lệnh.");
		ImGui::Spacing();
		ImGui::TextWrapped("02  Kéo để cuộn bản đồ. Chụm hai ngón để thu phóng.");
		ImGui::Spacing();
		ImGui::TextWrapped("03  Dùng nút Dân, Quân, Nhà ở để phát triển căn cứ.");
		ImGui::Spacing();
		ImGui::TextColored(muted, "Giữ rồi kéo để chọn nhiều quân.");
	}
	ImGui::EndChild();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor();
	ImGui::SetCursorPos(ImVec2(pad, height - 86));
	if (ImGui::Button("Cách chơi", ImVec2(150, 52))) bb_home_panel = 0;
	ImGui::SameLine();
	if (ImGui::Button("Cài đặt", ImVec2(150, 52))) bb_home_panel = 1;
	std::string error;
	{ std::lock_guard<std::mutex> lk(m_async); error = bb_data_error; }
	if (!error.empty()) {
		ImGui::SameLine();
		ImGui::BeginDisabled(busy);
		if (ImGui::Button("Thử lại dữ liệu", ImVec2(210, 52))) {
			bb::import_game_data(true);
			std::string dir = bb::find_game_dir();
			if (!dir.empty()) verify_game_data(dir);
		}
		ImGui::EndDisabled();
		ImGui::SetCursorPos(ImVec2(pad, height - 115));
		ImGui::TextColored(ImVec4(1, 0.55f, 0.49f, 1), "%s", error.c_str());
	}
	ImGui::SetWindowFontScale(1.0f);
	ImGui::End();
	ImGui::PopStyleVar(4);
	ImGui::PopStyleColor(7);
	(void)io;
}

} // namespace aoe
