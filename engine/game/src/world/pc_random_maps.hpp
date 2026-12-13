#pragma once
#include <algorithm>
#include <array>
#include <random>

namespace aoe {

// Both terrain generation and town placement must use the same sectors,
// including when there are fewer than eight islands.
inline constexpr int map_sectors[8][2]={{0,0},{2,2},{2,0},{0,2},{1,0},{1,2},{0,1},{2,1}};
inline std::array<unsigned,8> starting_sectors(unsigned seed, unsigned count) {
	std::array<unsigned,8> order{0,1,2,3,4,5,6,7};
	std::swap(order[0],order[seed%8]);
	std::mt19937 rng(seed);
	std::shuffle(order.begin()+1,order.end(),rng);
	if (count==2)
		std::iter_swap(order.begin()+1,std::find(order.begin()+1,order.end(),order[0]^1u));
	return order;
}

struct PcRandomMap {
	unsigned id;
	const char *title;
	unsigned land_pct;
	unsigned water_shape;
	unsigned border_usage;
	bool by_player;
	bool water_base;
	bool has_hills;
	bool rivers;
	bool central_sea;
};

// Extracted from Rise of Rome data2/empires.dat (10 random map scripts).
inline constexpr PcRandomMap pc_random_maps[] = {
	{0, "Quần đảo nhỏ", 50, 10, 33, true,  true,  false, false, false},
	{1, "Quần đảo lớn", 45, 30, 30, true,  true,  false, false, false},
	{2, "Duyên hải",    70, 10,  0, false, true,  false, false, false},
	{3, "Nội địa",     100, 10, 33, false, false, false, false, false},
	{4, "Cao nguyên",   45, 10, 25, false, true,  true,  false, false},
	{5, "Lục địa",      80, 10, 33, false, true,  false, false, false},
	{6, "Địa Trung Hải",60, 10, 50, false, true,  false, false, true },
	{7, "Đồi núi",     100, 10,  0, false, false, true,  false, false},
	{8, "Eo biển",      45, 30, 30, false, true,  false, false, false},
	{9, "Sông ngòi",   100, 10,  0, false, false, false, true,  false},
};
inline constexpr int pc_random_map_count = sizeof(pc_random_maps) / sizeof(pc_random_maps[0]);

} // namespace aoe
