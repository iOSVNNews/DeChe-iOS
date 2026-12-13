#include "../../server.hpp"

#include <except.hpp>

namespace aoe {

void NetPkg::set_scn_vars(const ScenarioSettings &scn) {
	PkgWriter out(*this, NetPkgType::set_scn_vars);

	uint8_t flags = 0, flags2 = 0;

	if (scn.fixed_start     ) flags |= 1 << 0;
	if (scn.explored        ) flags |= 1 << 1;
	if (scn.all_technologies) flags |= 1 << 2;
	if (scn.cheating        ) flags |= 1 << 3;
	if (scn.square          ) flags |= 1 << 4;
	if (scn.wrap            ) flags |= 1 << 5;
	if (scn.restricted      ) flags |= 1 << 6;
	if (scn.fog_of_war      ) flags |= 1 << 7;
	if (scn.full_light      ) flags2 |= 1 << 0;
	flags2 |= uint8_t((unsigned(scn.type) & 3u) << 1);

	clear();
	writef("3Ii2I", scn.width, scn.height, scn.popcap, scn.age, scn.seed, scn.villagers);
	writef("4i2B", scn.res.food, scn.res.wood, scn.res.gold, scn.res.stone, flags, flags2);
}

ScenarioSettings NetPkg::get_scn_vars() {
	read(NetPkgType::set_scn_vars, "6I4I2B");

	ScenarioSettings scn;
	uint8_t flags, flags2;

	scn.width = u32(0); scn.height = u32(1);
	scn.popcap = u32(2); scn.age = u32(3); scn.seed = u32(4); scn.villagers = u32(5);
	scn.res.food = u32(6); scn.res.wood = u32(7); scn.res.gold = u32(8); scn.res.stone = u32(9);

	flags = u8(10);
	flags2 = u8(11);

	scn.fixed_start      = !!(flags & (1 << 0));
	scn.explored         = !!(flags & (1 << 1));
	scn.all_technologies = !!(flags & (1 << 2));
	scn.cheating         = !!(flags & (1 << 3));
	scn.square           = !!(flags & (1 << 4));
	scn.wrap             = !!(flags & (1 << 5));
	scn.restricted       = !!(flags & (1 << 6));
	scn.fog_of_war       = !!(flags & (1 << 7));
	scn.full_light       = !!(flags2 & (1 << 0));
	scn.type             = (TerrainType)((flags2 >> 1) & 3u);

	return scn;
}

}
