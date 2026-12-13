#pragma once
#include <algorithm>

namespace aoe::ui {
struct CheatChoice { const char *code; const char *label; };
inline constexpr CheatChoice cheat_choices[] = {
    {"pepperoni pizza", "+1000 Thực"}, {"woodstock", "+1000 Gỗ"}, {"coinage", "+1000 Vàng"},
    {"quarry", "+1000 Đá"}, {"all res", "+10k Tất cả"}, {"reveal map", "Mở bản đồ"},
    {"no fog", "Tắt sương mù"}, {"steroids", "Xây/Luyện 1s"}, {"full tech", "Lên Đời IV + Thần"},
    {"bigdaddy", "Big Daddy (Đen)"}, {"big momma", "Big Momma (Trắng)"}, {"pow", "Baby POW"},
    {"photon man", "Photon Man (Laser)"}, {"stormbilly", "Robot Stormbilly"}, {"e=mc2 trooper", "Pháo E=MC2"},
    {"medusa", "Medusa"}, {"convert this!", "Phù thủy Sét"}, {"king arthur", "King Arthur"},
    {"flying dutchman", "Thuyền ma"}, {"hoyohoyo", "Phù thủy 600HP"}, {"dark rain", "Cung R siêu cấp"},
    {"icbm", "Pháo bẹt +100 tầm"}, {"jack be nimble", "Cẩu đá +150 công"}, {"upsidflintmobile", "Ngựa R siêu tốc"},
    {"black rider", "Black Rider"}, {"grantlinkspence", "Thú cuồng nộ"}, {"gaia", "Thu phục thú"},
    {"diediedie", "Diệt toàn bộ AI"}, {"home run", "Thắng ngay"}, {"resign", "Tự đầu hàng"},
};
inline constexpr int cheat_choice_count = sizeof(cheat_choices) / sizeof(*cheat_choices);

struct CheatGrid {
    int cols, rows;
    float width;
};
inline CheatGrid cheat_grid(float width, float height, float unit, float touch, float gap) {
    const int cols = std::clamp(int((width+gap) / (std::max(152.f*unit, touch)+gap)), 1, 3);
    const int rows = std::max(1, int((height+gap) / (touch+gap)));
    return {cols, rows, (width-(cols-1)*gap)/cols};
}
}
