// D2R's test of a loaded Valkyrie Wing (#3889): its code runs here as it stands in the item check at load (93847
// 0x422d15..0x422d5c), first with D2R's own stat call, then with the rule in its place.
#include "../core-rules/item/load_check.cpp"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct FakeItem {
	int32_t type, allSkills, corrupted;
};

auto FakeIsType(const FakeItem* item, int32_t type) noexcept -> int32_t { return item->type == type ? 1 : 0; }
auto FakeStat(int32_t version, const void* list, int32_t stat, int32_t layer) noexcept -> int32_t {
	const auto* const item = static_cast<const FakeItem*>(list);
	return version != 3 || layer != 0 ? 0 : stat == 127 ? item->allSkills : stat == 413 ? item->corrupted : 0;
}

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}

// D2R's bytes. r13 is the item, r14d its row in uniqueitems, r15 the game, rdi the item's stats, esi 1; ebx is the answer.
// The calls and the jumps to "good" are filled in below.
const std::vector<uint8_t> Body = {
    0xba, 0x25, 0x00, 0x00, 0x00,                    // mov edx,37
    0x49, 0x8b, 0xcd,                                // mov rcx,r13
    0xe8, 0,    0,    0,    0,                       // call ItemIsType
    0x85, 0xc0,                                      // test eax,eax
    0x0f, 0x84, 0,    0,    0,    0,                 // je good
    0x41, 0x81, 0xfe, 0xcd, 0x00, 0x00, 0x00,        // cmp r14d,205
    0x0f, 0x85, 0,    0,    0,    0,                 // jne good
    0x41, 0x0f, 0xb6, 0x8f, 0x06, 0x01, 0x00, 0x00,  // movzx ecx,byte [r15+0x106]
    0x45, 0x8d, 0x46, 0xb2,                          // lea r8d,[r14-78]
    0x45, 0x33, 0xc9,                                // xor r9d,r9d
    0x48, 0x8b, 0xd7,                                // mov rdx,rdi
    0xe8, 0,    0,    0,    0,                       // call GetStat
    0x85, 0xc0,                                      // test eax,eax
    0x0f, 0x8e, 0,    0,    0,    0,                 // jle good
    0x8b, 0xde};                                     // mov ebx,esi: bad

constexpr size_t StatCallAt = 53;  // the operand of the GetStat call

using BadFn = int32_t (*)(const FakeItem* item, int32_t row, const uint8_t* game) noexcept;

auto Matches(const std::vector<uint8_t>& code, const std::string& p, size_t at) -> bool {
	for (size_t i = 0; i * 3 < p.size(); ++i) {
		const std::string b = p.substr(i * 3, 2);
		if (at + i >= code.size() || (b != "??" && code[at + i] != std::stoi(b, nullptr, 16))) {
			return false;
		}
	}
	return true;
}

// The bytes above in a function whose stat call goes to `getStat`: bad(item, row, game)
auto Build(uint64_t getStat) -> BadFn {
	// push rbx, rsi, rdi, r13, r14, r15; sub rsp,0x28; r13 = rdi = rcx; r14d = edx; r15 = r8; ebx = 0; esi = 1
	std::vector<uint8_t> code = {0x53, 0x56, 0x57, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xec, 0x28,
	                             0x4c, 0x8b, 0xe9, 0x48, 0x8b, 0xf9, 0x44, 0x8b, 0xf2, 0x4d, 0x8b, 0xf8,
	                             0x33, 0xdb, 0xbe, 0x01, 0x00, 0x00, 0x00};
	const size_t start = code.size();
	code.insert(code.end(), Body.begin(), Body.end());
	const size_t good = code.size();
	const uint8_t tail[] = {0x8b, 0xc3, 0x48, 0x83, 0xc4, 0x28, 0x41, 0x5f, 0x41, 0x5e, 0x41, 0x5d, 0x5f, 0x5e, 0x5b, 0xc3};
	code.insert(code.end(), std::begin(tail), std::end(tail));
	const auto relative = [&code](size_t at, size_t target) {  // the 4 bytes at `at` end the instruction
		const auto rel = static_cast<int32_t>(target) - static_cast<int32_t>(at + 4);
		std::memcpy(code.data() + at, &rel, sizeof(rel));
	};
	const auto thunk = [&code](uint64_t target) {  // mov rax,target; jmp rax
		const size_t at = code.size();
		code.insert(code.end(), {0x48, 0xb8});
		code.insert(code.end(), reinterpret_cast<const uint8_t*>(&target), reinterpret_cast<const uint8_t*>(&target) + 8);
		code.insert(code.end(), {0xff, 0xe0});
		return at;
	};
	const size_t isType = thunk(reinterpret_cast<uint64_t>(&FakeIsType)), stat = thunk(getStat);
	relative(start + 9, isType);
	relative(start + 17, good);
	relative(start + 30, good);
	relative(start + StatCallAt, stat);
	relative(start + 61, good);
	void* page = VirtualAlloc(nullptr, code.size(), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	Check(page != nullptr, "a page for the code");
	std::memcpy(page, code.data(), code.size());
	return reinterpret_cast<BadFn>(page);
}

uint64_t g_entry = 0;  // where the rule sends the call

}  // namespace

// The plugin's helper: the pattern has to match once and the call has to sit at callAt
auto RedirectCall(const D2RL::PluginContext*, const char* pattern, uint32_t callAt, uint64_t entry, uint64_t* original) noexcept
	-> bool {
	size_t at = 0;
	int found = 0;
	for (size_t i = 0; i < Body.size(); ++i) {
		if (Matches(Body, pattern, i)) {
			at = i + callAt;
			++found;
		}
	}
	if (found != 1 || Body[at] != 0xe8 || at + 1 != StatCallAt) {
		return false;
	}
	*original = reinterpret_cast<uint64_t>(&FakeStat);
	g_entry = entry;
	return true;
}

int main() {
	uint8_t game[0x110] {};
	game[0x106] = 3;
	const FakeItem wing {37, 0, 0}, corrupted {37, 1, 50}, otherOutcome {37, 0, 49}, armor {3, 1, 50};
	const FakeItem plainSkills {37, 1, 0}, threeSkills {37, 3, 0}, corruptedThree {37, 3, 50}, wrongOutcome {37, 1, 49};

	const BadFn stock = Build(reinterpret_cast<uint64_t>(&FakeStat));
	Check(stock(&wing, 205, game) == 0, "D2R keeps a Valkyrie Wing");
	Check(stock(&corrupted, 205, game) == 1, "but deletes one with +1 to all skills");
	Check(stock(&corrupted, 204, game) == 0 && stock(&armor, 205, game) == 0, "and no other item");

	char report[200] {};
	pd2r::ItemReport items {report, sizeof(report)};
	InstallItemLoadCheck(nullptr, items);
	Check(items.installed == 1 && g_entry != 0, "the signature finds D2R's code once, with the stat call where the rule expects it");
	const BadFn rule = Build(g_entry);
	Check(rule(&corrupted, 205, game) == 0, "the Valkyrie Wing corrupted with +1 loads");
	Check(rule(&wing, 205, game) == 0 && rule(&otherOutcome, 205, game) == 0, "and so do a plain one and one with another corruption");
	Check(rule(&plainSkills, 205, game) == 1 && rule(&threeSkills, 205, game) == 1, "all skills without a corruption is still a bad item");
	Check(rule(&wrongOutcome, 205, game) == 1, "also with the code of another corruption");
	Check(rule(&corruptedThree, 205, game) == 1, "and so is more than the corruption's +1");
	Check(rule(&corrupted, 204, game) == 0 && rule(&armor, 205, game) == 0, "no other item changes");
	return 0;
}
