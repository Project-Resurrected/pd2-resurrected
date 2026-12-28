// Attract and Confuse go through PD2's curse slots and gate (#3974): their two calls of D2R's NewStateList land on
// CurseList (curses.cpp). A call redirect, as NewStateList's entry is D2RCore's and serves every other state too; no SDK
// service puts a state on a unit through a rule.
#include "shared.h"

namespace itemrules {
namespace {

// Confuse's area callback, 93847 0x55ac40: mov [rsp+0x5c],-1 / call / mov r12,rax / test rax,rax / je
constexpr const char* ConfuseCall = "c7 44 24 5c ff ff ff ff e8 ?? ?? ?? ?? 4c 8b e0 48 85 c0 0f 84";
constexpr uint32_t ConfuseCallAt = 8;
// Attract's srvdo, 0x55ccb0: mov [rsp+0x90],rcx / lea rcx,[rsp+0x68] / call / mov r15,[rsp+0xe0] / mov eax,1
constexpr const char* AttractCall =
    "48 89 8c 24 90 00 00 00 48 8d 4c 24 68 e8 ?? ?? ?? ?? 4c 8b bc 24 e0 00 00 00 b8 01 00 00 00";
constexpr uint32_t AttractCallAt = 13;

}  // namespace
}  // namespace itemrules

static void InstallItemListCurses(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	using namespace itemrules;
	const auto entry = reinterpret_cast<uint64_t>(&CurseList);
	uint64_t stock = 0;
	const bool on = d2r::sig::NewStateList.state == sigscan::State::Ok &&
	                RedirectCall(context, ConfuseCall, ConfuseCallAt, entry, &stock) &&
	                RedirectCall(context, AttractCall, AttractCallAt, entry, &stock);
	rule(on, "attract and confuse", " FAILED (signature or bytes differ)");
}
PD2R_ITEM_RULE(InstallItemListCurses, 300)
