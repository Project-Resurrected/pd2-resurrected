// Run the production startup path with a synthetic image and MutationService double.
// Replace only the warning dialog and process termination so all cases can run in one executable.
// Then the Iron Wolf's class gear (#3903): the relay the class tests call, and the class it answers with.
// Keep the Windows min/max macros out of the SDK headers.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {
int ShowMercGearWarning(HWND, LPCSTR, LPCSTR, UINT);
BOOL StopMercGearStartup(HANDLE, UINT);
}

#define MessageBoxA ShowMercGearWarning
#define TerminateProcess StopMercGearStartup
#include "../core-rules/merc_rules.cpp"
#undef TerminateProcess
#undef MessageBoxA

// core-rules' relay page (item/crushing_blow.cpp): any page a rel32 call from the image reaches
namespace itemrules {
auto AllocateRelay(uint64_t image) noexcept -> uint8_t* {
	for (uint64_t at = (image & ~0xffffull) - 0x10000; at > image - 0x70000000; at -= 0x10000) {
		if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
			return static_cast<uint8_t*>(p);
		}
	}
	return nullptr;
}
}  // namespace itemrules

namespace {

using namespace D2RL::Mutations;

const sigscan::Entry* const Sites[] = {&ServerArmorTest, &ClientArmorTest, &ServerClassTest, &ClientClassTest, &WearClassTest};
uint64_t g_calls[5] {};  // where each site's new call goes

struct Probe {
	Result call;
	Result transaction;
	bool writeResult = true;
	int staged = 0;
	int commits = 0;
	int cancels = 0;
	bool warned = false;
	bool stopped = false;
	bool installed = false;
};

Probe g_probe {};
int g_failures = 0;

void Check(bool ok, const char* what) {
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		++g_failures;
	}
}

int ShowMercGearWarning(HWND, LPCSTR message, LPCSTR, UINT) {
	Check(std::strstr(message, "will close") != nullptr, "warn about closing the game");
	g_probe.warned = true;
	return IDOK;
}

BOOL StopMercGearStartup(HANDLE process, UINT exitCode) {
	Check(process == GetCurrentProcess() && exitCode == 1 && g_probe.warned,
	      "terminate the current process with exit code 1 after warning");
	g_probe.stopped = true;
	return TRUE;
}

void LogInfo(const D2RL::PluginContext*, const char* line) noexcept {
	if (std::strstr(line, "merc gear installed") != nullptr) {
		g_probe.installed = true;
	}
}

constexpr TransactionHandle Transaction = 7;

Result Begin(const D2RL::PluginContext*, TransactionHandle* transaction) noexcept {
	*transaction = Transaction;
	return Result::Success;
}

Result Stage(const D2RL::PluginContext*, TransactionHandle transaction, const BytePatchRequest* patch,
             OperationHandle* operation) noexcept {
	Check(transaction == Transaction, "stage in the save protection transaction");
	Check(g_probe.staged < 5 && patch->rva == Sites[g_probe.staged]->rva, "stage the armor and class tests in order");
	Check(std::memcmp(patch->expected, reinterpret_cast<const void*>(Sites[g_probe.staged]->address), patch->size) == 0,
	      "expect the bytes the game has");
	g_calls[g_probe.staged] = Sites[g_probe.staged]->address + 5 + At<int32_t>(patch->bytes, 1);
	*operation = ++g_probe.staged;
	return Result::Success;
}

Result Commit(const D2RL::PluginContext*, TransactionHandle transaction, CommitResult* result) noexcept {
	Check(transaction == Transaction && g_probe.staged == 5, "commit every staged patch together");
	Check(result->structSize == CommitResultSize, "pass the SDK commit result size");
	++g_probe.commits;
	if (g_probe.writeResult) {
		result->result = g_probe.transaction;
	}
	return g_probe.call;
}

Result Cancel(const D2RL::PluginContext*, TransactionHandle transaction) noexcept {
	Check(transaction == Transaction, "cancel the save protection transaction");
	++g_probe.cancels;
	return Result::Success;
}

D2RL::ServiceQueryResult Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t version,
                               const void** service) noexcept {
	static constexpr D2RL::MutationService Mutations {
		.serviceSize = D2RL::MutationServiceSize,
		.serviceVersion = D2RL::MutationService::AbiVersion,
		.beginTransaction = Begin,
		.stageBytePatch = Stage,
		.commit = Commit,
		.cancelTransaction = Cancel,
	};
	Check(id == D2RL::MutationService::Id && version == D2RL::MutationService::AbiVersion,
	      "query the pinned MutationService contract");
	*service = &Mutations;
	return D2RL::ServiceQueryResult::Success;
}

struct TestImage {
	IMAGE_DOS_HEADER dos {};
	IMAGE_NT_HEADERS64 nt {};
	IMAGE_SECTION_HEADER section {};
	uint8_t code[5][sigscan::MaxPattern] {};
	uint8_t functions[3] {};  // HirelingClass, the item's class, ItemIsType: only call targets here
};

void SetCall(uint8_t* call, const uint8_t* target) {
	const auto rel = static_cast<int32_t>(target - (call + 5));
	std::memcpy(call + 1, &rel, sizeof(rel));
}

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
	bool fixed[sigscan::MaxPattern];
	for (int i = 0; i < 5; ++i) {
		Check(sigscan::Parse(Sites[i]->pattern, image.code[i], fixed) > 0, "prepare signature");
	}
	SetCall(image.code[0] + 18, image.functions + 2);
	SetCall(image.code[2] + 3, image.functions);
	SetCall(image.code[2] + 13, image.functions + 1);
	SetCall(image.code[3] + 3, image.functions);
	SetCall(image.code[4] + 3, image.functions);
}

void Run(const D2RL::PluginContext& context, Probe probe, bool expectSuccess, const char* name) {
	std::printf("%s\n", name);
	g_probe = probe;
	InstallMercGear(&context);
	Check(g_probe.commits == 1, "commit once");
	Check(g_probe.cancels == (expectSuccess ? 0 : 1), "cancel on failure only");
	Check(g_probe.warned == !expectSuccess && g_probe.stopped == !expectSuccess,
	      "warn and stop startup unless both statuses succeed");
	Check(g_probe.installed == expectSuccess, "report protection only after both statuses succeed");
}

// Three D2R functions over fake units: a merc is {type, monstats id, EquivalentCharClass}, an item {type, itemtypes row, class}.
struct FakeUnit {
	int32_t type, id, charClass;
};
static_assert(d2r::rva::UnitClassId == offsetof(FakeUnit, id));
auto Fake(d2r::Unit* unit) noexcept -> const FakeUnit& { return *reinterpret_cast<const FakeUnit*>(unit); }
auto FakeClass(d2r::Unit* unit) noexcept -> int32_t { return Fake(unit).charClass; }
auto FakeIsType(d2r::Unit* item, int32_t type) noexcept -> int32_t { return Fake(item).id == type; }

using SiteFn = int32_t (*)(d2r::Unit* merc, d2r::Unit* item, uint64_t target) noexcept;

// D2R's class test as the three checks do it: the item in rdi, the merc in rcx, `call target`, the answer against the item's class
auto Fits(SiteFn site, uint64_t target, FakeUnit merc, FakeUnit item) -> bool {
	return site(reinterpret_cast<d2r::Unit*>(&merc), reinterpret_cast<d2r::Unit*>(&item), target) == item.charClass;
}

void CheckClassGear() {
	std::printf("class gear\n");
	Check(g_calls[2] != 0 && g_calls[2] == g_calls[3] && g_calls[2] == g_calls[4], "the three class tests call one relay");
	g_hirelingClass = &FakeClass;
	g_itemClass = &FakeClass;
	g_itemIsType = &FakeIsType;
	// push rdi / mov rdi,rdx / sub rsp,20h / xor edx,edx / call r8 / add rsp,20h / pop rdi / ret
	static constexpr uint8_t Code[] = {0x57, 0x48, 0x8b, 0xfa, 0x48, 0x83, 0xec, 0x20, 0x33, 0xd2, 0x41, 0xff, 0xd0,
	                                   0x48, 0x83, 0xc4, 0x20, 0x5f, 0xc3};
	void* page = VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	std::memcpy(page, Code, sizeof(Code));
	DWORD old = 0;
	Check(VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old) != 0, "prepare the call site");
	const auto site = reinterpret_cast<SiteFn>(page);
	const uint64_t stock = reinterpret_cast<uint64_t>(&FakeClass), relay = g_calls[2];

	constexpr int32_t Amazon = 0, Sorceress = 1, Necromancer = 2, Paladin = 3, Barbarian = 4, NoClass = 8;
	constexpr FakeUnit Rogue {1, 271, Amazon}, Desert {1, 338, NoClass}, IronWolf {1, 359, NoClass}, Barb {1, 561, Barbarian};
	constexpr FakeUnit Orb {4, 69, Sorceress}, AuricShield {4, 71, Paladin}, Head {4, 70, Necromancer}, Bow {4, 86, Amazon},
		Helm {4, 72, Barbarian};
	Check(!Fits(site, stock, IronWolf, Orb) && !Fits(site, stock, IronWolf, AuricShield), "D2R refuses the Iron Wolf's class gear (the bug)");
	Check(Fits(site, relay, IronWolf, Orb), "an Iron Wolf wears an orb");
	Check(Fits(site, relay, IronWolf, AuricShield), "an Iron Wolf wears a Paladin shield");
	Check(!Fits(site, relay, IronWolf, Head) && !Fits(site, relay, IronWolf, Helm), "an Iron Wolf wears no other class gear");
	for (const FakeUnit& merc : {Rogue, Desert, Barb}) {
		for (const FakeUnit& item : {Orb, AuricShield, Head, Bow, Helm}) {
			Check(Fits(site, relay, merc, item) == Fits(site, stock, merc, item), "every other mercenary keeps D2R's answer");
		}
	}
}

}  // namespace

int main() {
	static TestImage image;
	InitImage(image);
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .logInfo = LogInfo, .queryService = Query};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api,
	                                   .exeBase = reinterpret_cast<uintptr_t>(&image)};
	plog::Init(&context, "merc gear check");

	Run(context, {Result::Success, Result::Success}, true, "both statuses succeed");
	CheckClassGear();
	Run(context, {Result::Success, Result::CommitFailed}, false, "transaction fails");
	Run(context, {Result::CommitFailed, Result::Success}, false, "commit call fails");
	Run(context, {Result::CommitFailed, Result::CommitFailed}, false, "both statuses fail");
	Run(context, {Result::Success, Result::Success, false}, false, "commit call leaves transaction status unset");
	return g_failures == 0 ? 0 : 1;
}
