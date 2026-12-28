// The roll of a charge-up hit adds the unit's progressive_tohit to the skill's to-hit, as PD2's srvdo 170 does (#3972),
// and the character screen's attack rating counts it for the charge-up attacks too (#4007).
#include "../core-rules/skill/charge_up.cpp"

#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdlib>

namespace {
constexpr int32_t TigerStrikeId = 254, Level = 20, SkillToHitPercent = 310;
std::array<uint8_t, 0x100> assassinBytes {};
Unit* assassin = reinterpret_cast<Unit*>(assassinBytes.data());
int32_t progressive = 0;
int32_t charges = 0;
uint64_t redirected = 0;  // what the call in srvdo 34 lands on after the install
uint64_t sheetStat = 0;   // what the character screen's progressive_tohit read lands on

constexpr int32_t TigerState = 1, ProgressiveDamage = 318;  // any state; Tiger Strike's aurastat1
constexpr int32_t Progressive = 4, Finishing = 8;           // skills.txt's flags at +0x24

// The character screen's code (0x28d243) from the skill's flags to the blue colour, in an image the scanner accepts
struct TestImage {
	IMAGE_DOS_HEADER dos {};
	IMAGE_NT_HEADERS64 nt {};
	IMAGE_SECTION_HEADER section {};
	uint8_t code[0x40] = {0x41, 0x0f, 0xb6, 0x4f, 0x24, 0x03, 0xf0, 0x84, 0x0d, 0x8c, 0xc4, 0xb0, 0x01, 0x74, 0x1c,
	                      0x45, 0x33, 0xc0, 0xba, 0x45, 0x01, 0x00, 0x00, 0x48, 0x8b, 0xcb, 0xe8, 0xbe, 0x7d, 0x06,
	                      0x00, 0x85, 0xc0, 0x74, 0x08, 0x03, 0xf0, 0xc7, 0x07, 0x03, 0x00, 0x00, 0x00};
};
TestImage image;
std::array<uint8_t, 0x430> tables {};
std::array<uint8_t, 0x400> tigerStrike {};

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto StockToHit(Unit* unit, int32_t skillId, int32_t level) noexcept -> int32_t {
	return unit == assassin && skillId == TigerStrikeId && level == Level ? SkillToHitPercent : -1;
}
auto Stat(Unit* unit, int32_t stat, int32_t layer) noexcept -> int32_t {
	return unit == assassin && stat == 325 && layer == 0 ? progressive : 0;
}
auto Tables(uint32_t) noexcept -> const uint8_t* {
	return tables.data();
}
auto StateList(Unit* unit, int32_t state) noexcept -> void* {
	return unit == assassin && state == TigerState && charges > 0 ? &charges : nullptr;
}
auto ListValue(uint32_t, void* list, int32_t stat, int32_t) noexcept -> int32_t {
	return list != &charges ? 0 : stat == d2r::rva::StatListSkill ? TigerStrikeId : stat == ProgressiveDamage ? charges : 0;
}
auto Patch(const D2RL::PluginContext*, uint64_t rva, const void* expected, uint32_t expectedSize, const void* bytes,
           uint32_t size) noexcept -> bool {
	uint8_t* at = reinterpret_cast<uint8_t*>(&image) + rva;
	Check(expectedSize == size && std::memcmp(at, expected, size) == 0, "the patch expects the bytes that are there");
	std::memcpy(at, bytes, size);
	return true;
}
void Charge(int32_t count) {
	charges = count;
	progressive = 50 * count;
}
template <typename F>
void Bind(sigscan::Entry& entry, F fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}
}  // namespace

// The parts of core-rules the to-hit does not reach
namespace pd2r::skills {
QueueHitFn g_queueHitOriginal = nullptr;
auto ClampCount(int32_t count) noexcept -> int32_t { return count; }
auto DropStateList(uint32_t, Unit*, int32_t) noexcept -> void {}
auto SkillPoison(Unit*, int32_t, int32_t) noexcept -> int32_t { return 0; }
auto AddMissilePoison(Unit*, int32_t) noexcept -> void {}
}  // namespace pd2r::skills

// Stands in for the byte patch: srvdo 34's to-hit call and the character screen's read of the stat
auto RedirectCall(const D2RL::PluginContext*, const char* pattern, uint32_t callAt, uint64_t entry, uint64_t* original) noexcept
	-> bool {
	Check(std::strncmp(pattern + callAt * 3, "e8 ", 3) == 0, "the redirect starts at a call");
	const bool sheet = std::strncmp(pattern, "41 0f b6 4f 24", 14) == 0;
	*original = sheet ? reinterpret_cast<uint64_t>(&Stat) : reinterpret_cast<uint64_t>(&StockToHit);
	(sheet ? sheetStat : redirected) = entry;
	return true;
}

int main() {
	Bind(d2r::sig::UnitStat, &Stat);
	Bind(d2r::sig::DataTables, &Tables);
	Bind(d2r::sig::UnitStateList, &StateList);
	Bind(d2r::sig::ListStatValue, &ListValue);
	const int16_t states[] = {TigerState};
	const int16_t* list = states;
	const int64_t count = 1;
	const int16_t chargeStat = ProgressiveDamage;
	std::memcpy(tables.data() + d2r::rva::TablesProgressiveStates, &list, sizeof(list));
	std::memcpy(tables.data() + d2r::rva::TablesProgressiveCount, &count, sizeof(count));
	std::memcpy(tigerStrike.data() + d2r::rva::SkAuraStat1, &chargeStat, sizeof(chargeStat));
	d2r::api.unitDataFlag = [](Unit*) noexcept -> uint8_t { return 0; };
	d2r::api.getSkillRecord = [](uint32_t, int32_t id) noexcept -> uint8_t* {
		return id == TigerStrikeId ? tigerStrike.data() : nullptr;
	};
	image.dos.e_magic = IMAGE_DOS_SIGNATURE;
	image.dos.e_lfanew = offsetof(TestImage, nt);
	image.nt.Signature = IMAGE_NT_SIGNATURE;
	image.nt.FileHeader.NumberOfSections = 1;
	image.nt.FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
	image.nt.OptionalHeader.SizeOfImage = sizeof(TestImage);
	image.section.VirtualAddress = offsetof(TestImage, code);
	image.section.Misc.VirtualSize = sizeof(image.code);
	image.section.Characteristics = IMAGE_SCN_MEM_EXECUTE;
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .patchBytes = Patch};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api,
	                                   .exeBase = reinterpret_cast<uintptr_t>(&image)};
	char report[256] = "";
	InstallChargeHit(&context, report, sizeof(report));
	Check(redirected != 0, "the install takes srvdo 34's to-hit call");
	const auto toHit = reinterpret_cast<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(redirected);
	Check(toHit(assassin, TigerStrikeId, Level) == SkillToHitPercent, "no charges: the skill's to-hit alone");
	progressive = 100;  // two charges of Tiger Strike
	Check(toHit(assassin, TigerStrikeId, Level) == SkillToHitPercent + 100, "charges raise it");

	// The character screen: test cl,imm8 for both flags, je to the same place (0x28d26e), the flags in r8d
	const uint8_t* code = image.code + 7;
	Check(sheetStat != 0, "the install takes the character screen's read of the stat");
	Check(code[0] == 0xf6 && code[1] == 0xc1 && code[2] == (Progressive | Finishing), "charge-up attacks and finishing moves");
	Check(code[3] == 0x74 && 7 + 5 + code[4] == 0x2b, "other skills skip it as before");
	Check(code[5] == 0x44 && code[6] == 0x8b && code[7] == 0xc1, "the skill's flags are the third argument");
	Check(image.code[26] == 0xe8, "the call stays where it was");
	const auto rating = reinterpret_cast<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(sheetStat);
	Charge(0);
	Check(rating(assassin, 325, Progressive) == 0, "no charges: nothing to add");
	Charge(2);
	Check(rating(assassin, 325, Progressive) == 100 && rating(assassin, 325, Finishing) == 100, "two charges: 100% for both");
	Charge(3);
	Check(rating(assassin, 325, Finishing) == 150, "a finishing move uses three charges");
	Check(rating(assassin, 325, Progressive) == 0, "after three charges a charge-up attack starts over");
	Check(rating(assassin, 325, 0) == 150, "without the byte patch it is D2R's read");
}
