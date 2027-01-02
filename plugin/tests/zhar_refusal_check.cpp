// A seal or portal of Zhar's sanctum that does nothing has the player say "I can't" (#4079), by D2R's message id
// and, as in PD2, to every client that gets the player (no target).
#include "../core-events/maps/native_zhar.cpp"

#include <array>

namespace {
constexpr int32_t Impossible = 0x14;  // D2R's client table (0x106b70): `<class>_impossible_1`; 0x13 has no player's line
native_unique::Map map = native_unique::Map::Zhar;
int said = 0, other = 0, failures = 0;
}  // namespace

// What the seals need from other files; a refusal reaches none of it
auto PlayLevelSound(Game*, int32_t, int32_t) noexcept -> void {}
auto OpenCounter(Game*, uint32_t) noexcept -> int32_t* { return nullptr; }
auto LevelRoomAt(Game*, void*, int32_t, int32_t, int32_t) noexcept -> void* { return nullptr; }
auto RathmaPlaceAt(Game*, Unit*, const int32_t*) noexcept -> void {}
namespace native_open {
auto LevelBuilt(int32_t) noexcept -> bool { return false; }
}
namespace native_unique {
auto OpenMap(Game*) noexcept -> Map { return map; }
}

int main() {
	alignas(8) static std::array<uint8_t, 0x400> game {}, player {}, seal {};
	d2r::sig::ClientMessage.address = reinterpret_cast<uint64_t>(+[](Unit* unit, int32_t message, Unit* to) noexcept {
		++(message == Impossible && to == nullptr && unit == reinterpret_cast<Unit*>(player.data()) ? said : other);
	});
	d2r::sig::ClientMessage.state = sigscan::State::Ok;
	ObjectOperate args {};
	args.game = reinterpret_cast<Game*>(game.data());
	args.player = reinterpret_cast<Unit*>(player.data());
	args.object = reinterpret_cast<Unit*>(seal.data());
	const auto use = [&](const char* name, int32_t row, native_unique::Map open) {
		*reinterpret_cast<int32_t*>(seal.data() + d2r::rva::UnitClassId) = row;
		map = open;
		said = other = 0;
		const bool ok = OperateZhar(&args) == 0 && said == 1 && other == 0;
		std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
		failures += ok ? 0 : 1;
	};
	use("a closed seal", Closed, native_unique::Map::Zhar);
	use("a blue portal that is not open yet", BluePortal, native_unique::Map::Zhar);
	use("a tome outside Zhar's map", Tome, native_unique::Map::None);
	return failures == 0 ? 0 : 1;
}
