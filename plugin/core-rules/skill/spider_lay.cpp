// A wounded spider no longer asserts on every step (#3708).
//
// PD2's SpiderLay (skills.txt 173) has no srvmissilea or cltmissilea, where D2R's leaves `spidergoolay` behind the
// spider. The skill still puts the spider in state 22 (`spiderlay`), and each step in that state reads the missile: the
// server (3.4 0x578680, SkillMonst.cpp:2684) and the client (0x221650, SkillsMon.cpp:1900) both assert that it is one
// (BC_ASSERT: nMissile), then return because it is not. With PD2's blank cells there is nothing to lay, so a missing
// missile now goes straight to that return. No SDK service reaches it: two byte patches, found by signature.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

constexpr const char* ServerMissile = "44 0f bf 78 68 45 85 ff 78 12";  // movsx r15d,[rax+0x68]; test r15d,r15d; js
constexpr int ServerMissileAt = 9;  // the js distance
constexpr const char* ClientMissile = "44 0f bf b0 40 01 00 00 45 85 f6 78 0e 40 0f b6 cf";  // movsx r14d,[rax+0x140]; ...
constexpr int ClientMissileAt = 12;

}  // namespace

auto InstallSpiderLay(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	static constexpr uint8_t ServerStock[] = {0x12}, ServerSkip[] = {0x21};  // to the second test, past the assertion
	static constexpr uint8_t ClientStock[] = {0x0e}, ClientSkip[] = {0x1d};
	uint64_t server = 0;
	uint64_t client = 0;
	const bool on = sigscan::ScanUnique(context->exeBase, ServerMissile, ServerMissileAt, &server) == 1 &&
	                sigscan::ScanUnique(context->exeBase, ClientMissile, ClientMissileAt, &client) == 1 &&
	                context->PatchBytes(server, ServerStock, sizeof(ServerStock), ServerSkip, sizeof(ServerSkip)) &&
	                context->PatchBytes(client, ClientStock, sizeof(ClientStock), ClientSkip, sizeof(ClientSkip));
	plog::Info("spider-lay: a spider without a trail missile lays nothing %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; spider-lay: a spider without a trail missile lays nothing %s",
		              on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallSpiderLay, 760)
