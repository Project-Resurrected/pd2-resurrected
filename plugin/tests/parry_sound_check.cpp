// Holy Sword's parry sound (#4027): one packet to the defender's client, no mark for D2R to send it again, and a message
// that waits on the player stays.
#include "../core-rules/skill/holy_sword_parry.cpp"

#include <array>

auto HandStatSum(Unit*, uint32_t) noexcept -> int32_t { return 0; }
namespace pd2r::skills {
auto ChargeUpQueueHit(Game*, Unit*, Unit*, uint8_t*, uint8_t, uint64_t) noexcept -> bool { return false; }
std::atomic<uint32_t> g_smiteEvents {0};
}  // namespace pd2r::skills

namespace {

constexpr int Marks = 0x124;  // bit 0x400: the next update sends the unit's message
alignas(8) std::array<uint8_t, 0x400> bytes {};
Unit* const player = reinterpret_cast<Unit*>(bytes.data());
char client;
int sent = 0, marked = 0;
bool right = true;

template <class T>
auto Field(int at) noexcept -> T& {
	return *reinterpret_cast<T*>(bytes.data() + at);
}
void Packet(Unit* unit, void* to) noexcept {
	++sent;
	right = right && unit == player && to == &client && Field<uint16_t>(pd2::UnitMessage) == SoundParry &&
	        Field<Unit*>(pd2::UnitMessageTo) == player;
}
void Message(Unit*, int32_t, Unit*) noexcept {
	++marked;
	Field<uint32_t>(Marks) |= 0x400;
}
auto Client(Unit*) noexcept -> void* { return &client; }
template <class Fn>
void Bind(sigscan::Entry& entry, Fn fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

}  // namespace

int main() {
	Bind(d2r::sig::SoundPacket, &Packet);
	Bind(d2r::sig::ClientMessage, &Message);
	Bind(d2r::sig::PlayerClient, &Client);
	int failed = 0;
	const auto check = [&](const char* name, bool ok) {
		std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
		failed += ok ? 0 : 1;
	};
	Field<uint16_t>(pd2::UnitMessage) = 0x66;  // a pickup's message waits, marked
	Field<uint32_t>(Marks) = 0x400;
	const auto before = bytes;
	PlayParrySound(player);
	check("one packet with the parry's sound to the defender", sent == 1 && right);
	check("the waiting message is left as it was", bytes == before);
	bytes = {};
	PlayParrySound(player);
	check("no mark for the next update", sent == 2 && marked == 0 && Field<uint32_t>(Marks) == 0);
	Field<int32_t>(d2r::rva::UnitType) = 1;
	PlayParrySound(player);
	check("a monster has no client", sent == 2);
	return failed == 0 ? 0 : 1;
}
