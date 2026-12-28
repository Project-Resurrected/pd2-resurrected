// A Paladin has an aura's own passive bonus exactly once (#3997): aura on, off, passive rebuild, another Paladin's aura.
// The image holds D2R's instructions around the two jumps that decide it. The model below reads those jumps after the
// install and moves the bonus between the two lists as D2R does.
#include "../core-rules/skill/aura_own_bonus.cpp"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <iterator>

namespace {

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}

// 3.4 0x563e8d-0x563eaf: the passivestate goes to params +0x90, then the mana test
constexpr uint8_t ParamCode[] = {
	0x41, 0x0f, 0xbf, 0x86, 0xb4, 0x00, 0x00, 0x00, 0x66, 0x85, 0xc0, 0x7e, 0x03, 0x89, 0x45, 0x10, 0x49, 0x8b,
	0xcd, 0xe8, 0x2b, 0x7b, 0xde, 0xff, 0x33, 0xc9, 0x85, 0xc0, 0x75, 0x05, 0x41, 0x3b, 0xf7, 0x7c, 0x60,
};
// 3.4 0x563fe4-0x56400f: the mana test, the passivestate test and its jump past the copy, the set-up of the copy loop
constexpr uint8_t CopyCode[] = {
	0x41, 0x3b, 0xf7, 0x0f, 0x8e, 0xc5, 0x00, 0x00, 0x00, 0x66, 0x41, 0x83, 0xbe, 0xb4, 0x00, 0x00,
	0x00, 0x00, 0x0f, 0x8f, 0xb6, 0x00, 0x00, 0x00, 0x4d, 0x8d, 0xbe, 0xd8, 0x00, 0x00, 0x00, 0x4d,
	0x8d, 0xa6, 0xba, 0x00, 0x00, 0x00, 0x41, 0xbe, 0x0e, 0x00, 0x00, 0x00,
};
// 3.4 0x564401-0x564413: the other aura function starts the same way and must stay as it is
constexpr uint8_t OtherAuraCode[] = {
	0x41, 0x0f, 0xbf, 0x86, 0xb4, 0x00, 0x00, 0x00, 0x66, 0x85, 0xc0, 0x7e, 0x03, 0x89, 0x45, 0x10, 0x33, 0xdb,
};
constexpr size_t ParamAt = 16;
constexpr size_t CopyAt = 96;
constexpr size_t OtherAt = 176;
constexpr size_t ParamJump = 11;
constexpr size_t CopyJump = 18;

struct TestImage {
	IMAGE_DOS_HEADER dos {};
	IMAGE_NT_HEADERS64 nt {};
	IMAGE_SECTION_HEADER section {};
	uint8_t code[256] {};
};

void InitImage(TestImage& image) {
	image.dos.e_magic = IMAGE_DOS_SIGNATURE;
	image.dos.e_lfanew = offsetof(TestImage, nt);
	image.nt.Signature = IMAGE_NT_SIGNATURE;
	image.nt.FileHeader.NumberOfSections = 1;
	image.nt.FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
	image.nt.OptionalHeader.SizeOfImage = sizeof(TestImage);
	image.section.VirtualAddress = offsetof(TestImage, code);
	image.section.Misc.VirtualSize = sizeof(image.code);
	image.section.Characteristics = IMAGE_SCN_MEM_EXECUTE;
	std::copy(std::begin(ParamCode), std::end(ParamCode), image.code + ParamAt);
	std::copy(std::begin(CopyCode), std::end(CopyCode), image.code + CopyAt);
	std::copy(std::begin(OtherAuraCode), std::end(OtherAuraCode), image.code + OtherAt);
}

auto Patch(const D2RL::PluginContext* context, uint64_t rva, const void* expected, uint32_t expectedSize,
           const void* bytes, uint32_t size) noexcept -> bool {
	auto* at = reinterpret_cast<uint8_t*>(context->exeBase + rva);
	if (std::memcmp(at, expected, expectedSize) != 0) {
		return false;
	}
	std::memcpy(at, bytes, size);
	return true;
}

auto Install(TestImage& image) noexcept -> bool {
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .patchBytes = Patch};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api,
	                                   .exeBase = reinterpret_cast<uint64_t>(&image)};
	char report[256] {};
	const bool on = InstallAuraOwnBonus(&context, report, sizeof(report));
	Check(std::strstr(report, on ? " on" : " FAILED") != nullptr, "the report says what happened");
	return on;
}

// Whether the jump at `at` is taken after a compare of the skill's passivestate with 0
auto Jumps(const uint8_t* at, int passiveState) -> bool {
	switch (at[0]) {
	case 0x7e: return passiveState <= 0;                     // jle
	case 0xeb: return true;                                  // jmp
	case 0x0f: return passiveState > 0;                      // jg
	case 0x90: return false;                                 // nop
	default: Check(false, "a known jump"); return false;
	}
}

// One Paladin's share of the aura skill: the list under `passivestate` and the list of the aura itself
struct Paladin {
	const TestImage& image;
	int bonus;             // what the passive part is worth by the hard points
	int passiveList = 0;   // on the passivestate list, 0 = no list
	int auraLevel = 0;     // the aura's list on this unit, 0 = no list
	int auraPassive = 0;   // the passive part on the aura's list
	static constexpr int PassiveState = 1;

	[[nodiscard]] auto Total() const -> int { return passiveList + auraPassive; }
	void Rebuild() { passiveList = bonus; }  // 0x337890 finds or makes the one list and sets its stats
	void AuraEnds() {                        // 0x566170 -> 0x4388b0 -> 0x337890
		auraLevel = auraPassive = 0;
		Rebuild();
	}
	// 0x433d20 for the aura's state: true when this pass gets the list
	auto TakesList(int level) -> bool {
		if (level < auraLevel) {
			return false;  // 0x434076
		}
		if (level > auraLevel) {
			auraLevel = level;  // 0x43407c: a new list
			auraPassive = 0;
		}
		return true;  // the same level: the same list, whoever casts (0x434034)
	}
	void OwnPulse(int level) {  // 0x563d90
		const int param = Jumps(image.code + ParamAt + ParamJump, PassiveState) ? 0 : PassiveState;
		if (!TakesList(level)) {
			return;
		}
		if (param > 0) {
			passiveList = 0;  // 0x561d5f-0x561db4
		}
		if (!Jumps(image.code + CopyAt + CopyJump, PassiveState)) {
			auraPassive = bonus;  // 0x563ffc-0x5640a2
		}
	}
	void OtherPulse(int level) { TakesList(level); }  // the area pass: another caster, no passive part
};

int wrong = 0;

void Once(const Paladin& paladin, const char* name) {
	const bool ok = paladin.Total() == paladin.bonus;
	std::printf("%s %s (%d of %d)\n", ok ? "PASS" : "FAIL", name, paladin.Total(), paladin.bonus);
	wrong += ok ? 0 : 1;
}

void CheckRefresh(const TestImage& image) {
	Paladin paladin {.image = image, .bonus = 10};
	paladin.Rebuild();
	Once(paladin, "aura off: once");
	paladin.OwnPulse(20);
	Once(paladin, "aura on: once");
	paladin.OwnPulse(20);
	Once(paladin, "the next pulse: once");
	paladin.Rebuild();
	Once(paladin, "a passive rebuild while the aura is on: once, before the next pulse");
	paladin.OwnPulse(20);
	Once(paladin, "and after it");
	paladin.bonus = 11;
	paladin.Rebuild();
	Once(paladin, "a point spent while the aura is on: the new bonus, once");
	paladin.AuraEnds();
	Once(paladin, "aura off again: once, at once");
}

void CheckHandoff(const TestImage& image) {
	Paladin paladin {.image = image, .bonus = 10};
	paladin.Rebuild();
	paladin.OwnPulse(20);
	paladin.OtherPulse(20);
	Once(paladin, "another Paladin's equal aura: once");
	paladin.Rebuild();
	paladin.OtherPulse(20);
	Once(paladin, "a passive rebuild, then the other one's pulse: once");
	// Our Paladin's aura goes off. The other one's pulses keep the shared list, so it does not end.
	paladin.OtherPulse(20);
	paladin.Rebuild();
	paladin.OtherPulse(20);
	Once(paladin, "our aura off, the other one's still on: once");
	paladin.AuraEnds();
	Once(paladin, "the other one leaves: once");
	paladin.OwnPulse(20);
	paladin.OtherPulse(25);
	Once(paladin, "a stronger aura takes the list over: once");
	paladin.OwnPulse(20);
	Once(paladin, "our weaker pulse is refused: once");
	paladin.AuraEnds();
	paladin.OwnPulse(20);
	Once(paladin, "the stronger one leaves and ours is back: once");
}

}  // namespace

int main() {
	static TestImage stock;
	InitImage(stock);
	Paladin lost {.image = stock, .bonus = 10};
	lost.Rebuild();
	lost.OwnPulse(20);
	Check(lost.Total() == 0, "D2R as it is: the active aura loses the bonus");

	static TestImage image;
	InitImage(image);
	Check(Install(image), "the patch goes in");
	Check(std::equal(std::begin(OtherAuraCode), std::end(OtherAuraCode), image.code + OtherAt),
	      "the other aura function stays");
	CheckRefresh(image);
	CheckHandoff(image);
	Check(wrong == 0, "one bonus at every step");

	uint8_t want[std::size(ParamCode)];
	std::copy(std::begin(ParamCode), std::end(ParamCode), want);
	want[ParamJump] = 0xeb;
	Check(std::memcmp(image.code + ParamAt, want, sizeof(want)) == 0, "one byte changes: the state is not handed over");
	Check(std::equal(std::begin(CopyCode), std::end(CopyCode), image.code + CopyAt), "D2R's jump past the copy stays");

	static TestImage other;
	InitImage(other);
	other.code[ParamAt + ParamJump + 1] = 0x04;  // another build's jump
	Check(!Install(other), "other code is left alone");
	Check(other.code[ParamAt + ParamJump] == 0x7e, "and keeps its jump");
}
