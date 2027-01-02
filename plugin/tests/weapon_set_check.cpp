// The weapon swap after Recreate Game (#4105): D2R's client flips its "set II is worn" flag when it joins a game on set II, so the
// flag has to be off by then. The real install on a small image that holds D2R 3.4.0's bytes; the two sides of a swap are a model.
#include "../core-ui/weapon_set/weapon_set.cpp"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace {

int failures = 0;

void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	failures += ok ? 0 : 1;
}

// 3.4.0 0x1edcd8-0x1edcfd, where a finished trade puts the flag back; the two calls are sent to FlagsAt and SetAt below
constexpr uint8_t TradeCode[] = {
	0x48, 0x89, 0x1d, 0xc1, 0x8d, 0x8a, 0x02, 0xe8, 0x00, 0x00, 0x00, 0x00, 0x4c, 0x8d, 0x05, 0x61, 0x8e, 0x8a, 0x02,
	0x48, 0xba, 0x12, 0x82, 0xc0, 0x9c, 0x8e, 0xcf, 0xd7, 0xf2, 0x48, 0x8b, 0xc8, 0xe8, 0x00, 0x00, 0x00, 0x00,
};
constexpr size_t TradeAt = 16, FlagsAt = 96, SetAt = 112;

struct TestImage {
	IMAGE_DOS_HEADER dos {};
	IMAGE_NT_HEADERS64 nt {};
	IMAGE_SECTION_HEADER section {};
	uint8_t code[256] {};
};
TestImage image;

void SendCallAt(size_t at, size_t target) {
	const auto distance = static_cast<int32_t>(target) - static_cast<int32_t>(at + 5);
	std::memcpy(image.code + at + 1, &distance, sizeof distance);
}

void InitImage() {
	image.dos.e_magic = IMAGE_DOS_SIGNATURE;
	image.dos.e_lfanew = offsetof(TestImage, nt);
	image.nt.Signature = IMAGE_NT_SIGNATURE;
	image.nt.FileHeader.NumberOfSections = 1;
	image.nt.FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
	image.nt.OptionalHeader.SizeOfImage = sizeof(TestImage);
	image.section.VirtualAddress = offsetof(TestImage, code);
	image.section.Misc.VirtualSize = sizeof(image.code);
	image.section.Characteristics = IMAGE_SCN_MEM_EXECUTE;
	std::copy(std::begin(TradeCode), std::end(TradeCode), image.code + TradeAt);
	SendCallAt(TradeAt + 7, FlagsAt);
	SendCallAt(TradeAt + 32, SetAt);
}

namespace net = D2RL::Network;
net::ServerCommandObserverRegistration observer {};
D2RL::NetworkService network {.serviceSize = D2RL::NetworkServiceSize, .serviceVersion = D2RL::NetworkService::AbiVersion};

auto Observe(const D2RL::PluginContext*, const net::ServerCommandObserverRegistration* registration,
             net::ServerCommandObserverHandle* handle) noexcept -> net::Result {
	observer = *registration;
	*handle = 1;
	return net::Result::Success;
}

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	if (id != D2RL::NetworkService::Id) return D2RL::ServiceQueryResult::Unavailable;
	*service = &network;
	return D2RL::ServiceQueryResult::Success;
}

bool clientSetTwo = false;  // the client's flag: outlives a game: D2R clears it on the way to and from the menu only
bool hostSetTwo = false;    // saved with the character

auto Flags() noexcept -> void* { return &clientSetTwo; }
void SetFlag(void* flags, uint64_t name, const bool* value) noexcept {
	Check(name == 0xf2d7cf8e9cc08212, "only the weapon set's flag is written");
	*static_cast<bool*>(flags) = *value;
}

void Message(uint8_t opcode) {
	if (opcode == 0x97) clientSetTwo = !clientSetTwo;  // the swap message flips it, whatever it was
	if (observer.callback == nullptr || !D2RL::ServerCommands::HasOpcode(observer.opcodes, opcode)) return;
	const net::ServerCommandEvent event {.structSize = net::ServerCommandEventSize, .opcode = opcode, .size = 1, .bytes = &opcode};
	observer.callback(nullptr, &event, observer.userData);
}

// What the host sends to a client that joins
void Join() {
	Message(0x01);
	if (hostSetTwo) Message(0x97);
}

// W or a click on the I/II tabs: the host refuses a request that names the wrong set
auto Swap() -> bool {
	if (clientSetTwo != hostSetTwo) return false;
	hostSetTwo = !hostSetTwo;
	Message(0x97);
	return true;
}

}  // namespace

int main() {
	InitImage();
	network.observeServerCommands = Observe;
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .queryService = Query};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api, .exeBase = reinterpret_cast<uintptr_t>(&image)};
	char report[256] = "";
	weapon_set::Install(&context, report, sizeof report);
	std::printf("%s\n", report);
	Check(std::strstr(report, "FAILED") == nullptr, "the install works on D2R 3.4.0's bytes");
	Check(weapon_set::UiFlags.address == reinterpret_cast<uintptr_t>(image.code + FlagsAt) &&
	      weapon_set::SetUiFlag.address == reinterpret_cast<uintptr_t>(image.code + SetAt), "both engine functions are the calls' targets");
	weapon_set::g_flags = Flags;
	weapon_set::g_set = SetFlag;

	Join();
	Check(Swap() && hostSetTwo, "the first game: swap to set II");
	Join();  // Recreate Game: no menu in between
	Check(clientSetTwo, "after Recreate Game the client shows set II, which the host has");
	Check(Swap() && !hostSetTwo && !clientSetTwo, "and swaps to set I");
	Check(Swap() && Swap(), "and on");
	Join();
	Check(!clientSetTwo && Swap(), "Recreate Game on set I: the swap works as before");
	clientSetTwo = false;  // Save and Exit: the menu
	Join();
	Check(clientSetTwo && Swap(), "Save and Exit on set II: the swap works as before");
	return failures;
}
