// The passivestate jump in the aura function goes, and only that (#3997), on a made-up image with D2R's instructions.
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

// 3.4 0x563fe4-0x56400f: the mana test and its jump, the passivestate test and its jump, the set-up of the loop
constexpr uint8_t AuraCode[] = {
	0x41, 0x3b, 0xf7, 0x0f, 0x8e, 0xc5, 0x00, 0x00, 0x00, 0x66, 0x41, 0x83, 0xbe, 0xb4, 0x00, 0x00,
	0x00, 0x00, 0x0f, 0x8f, 0xb6, 0x00, 0x00, 0x00, 0x4d, 0x8d, 0xbe, 0xd8, 0x00, 0x00, 0x00, 0x4d,
	0x8d, 0xa6, 0xba, 0x00, 0x00, 0x00, 0x41, 0xbe, 0x0e, 0x00, 0x00, 0x00,
};
constexpr size_t JumpAt = 18;

struct TestImage {
	IMAGE_DOS_HEADER dos {};
	IMAGE_NT_HEADERS64 nt {};
	IMAGE_SECTION_HEADER section {};
	uint8_t code[128] {};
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
	std::copy(std::begin(AuraCode), std::end(AuraCode), image.code + 16);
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

}  // namespace

int main() {
	static TestImage image;
	InitImage(image);
	Check(Install(image), "the patch goes in");
	uint8_t want[std::size(AuraCode)];
	std::copy(std::begin(AuraCode), std::end(AuraCode), want);
	std::fill_n(want + JumpAt, 6, uint8_t {0x90});
	Check(std::memcmp(image.code + 16, want, sizeof(want)) == 0,
	      "an aura with a passivestate runs on into the passive stats, and the mana test stays");

	static TestImage other;
	InitImage(other);
	other.code[16 + JumpAt + 2] = 0xb7;  // another build's jump
	Check(!Install(other), "other code is left alone");
	Check(other.code[16 + JumpAt] == 0x0f, "and keeps its jump");
}
