// Stash affinity's retry lines (#2631): a stuck set bigger than the log cache must not log every item every pass. Route runs
// as shipped; the stash moves around it are doubles that always fail.
#include "../core-ui/stash_affinity_parts/routing.cpp"

#include <cstdio>
#include <cstring>

namespace {

int g_lines = 0, g_summaries = 0;

void LogInfo(const D2RL::PluginContext*, const char* line) noexcept {
	g_lines += std::strstr(line, "could not go to page") != nullptr ? 1 : 0;
	g_summaries += std::strstr(line, "no more such lines") != nullptr ? 1 : 0;
}

// One retry pass over `items` stuck map materials
void Pass(uint32_t items) {
	for (uint32_t id = 1; id <= items; ++id) {
		stash_affinity::detail::Route(1, {.structSize = D2RL::Items::ItemInfoSize, .handle = id,
		                                  .code = pd2::affinity::Code("imma"), .runtimeId = id});
	}
}

}  // namespace

namespace stash_tabs {
auto HasPage(uint32_t) noexcept -> bool { return true; }
}  // namespace stash_tabs

namespace stash_affinity::detail {
auto SplitHeld(D2RL::PlayerHandle, const items::ItemInfo&, int32_t, bool&) noexcept -> items::Result { return items::Result::Conflict; }
auto CutToStorage(D2RL::PlayerHandle, const items::ItemInfo&, int32_t, int32_t, C) noexcept -> items::Result { return items::Result::Conflict; }
int32_t g_cell = 0;  // the home cell holds another item, so every route fails
auto InCell(int32_t, int32_t) noexcept -> bool { return true; }
auto At(uint32_t, int32_t, int32_t) noexcept -> int32_t& { return g_cell = 0; }
auto MoveTo(D2RL::PlayerHandle, items::ItemInfo&, uint32_t, int32_t, int32_t) noexcept -> items::Result { return items::Result::Conflict; }
auto FreeMapCell() noexcept -> aff::Cell { return {}; }
auto ToStorage(D2RL::PlayerHandle, items::ItemInfo&) noexcept -> items::Result { return items::Result::Conflict; }
auto TryQuantity(D2RL::ItemHandle, int32_t& count) noexcept -> bool { count = 1; return true; }
auto Quantity(D2RL::ItemHandle) noexcept -> int32_t { return 1; }
auto SetQuantity(D2RL::PlayerHandle, D2RL::ItemHandle, int32_t) noexcept -> items::Result { return items::Result::Conflict; }
auto MapRefusal(const items::ItemInfo&, const items::ItemInfo&, uint32_t, bool, bool) noexcept -> const char* { return "no"; }
auto Merge(D2RL::PlayerHandle, items::ItemInfo&, items::ItemInfo&, bool) noexcept -> items::Result { return items::Result::Conflict; }
auto Move(D2RL::PlayerHandle, D2RL::ItemHandle, const items::ItemDestination&) noexcept -> items::Result { return items::Result::Success; }
void ResendCursor(D2RL::PlayerHandle, uint32_t) noexcept {}
void SyncReserved(const items::ItemInfo&) noexcept {}
}  // namespace stash_affinity::detail

int main() {
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .logInfo = LogInfo};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	plog::Init(&context, "affinity log check");
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	Pass(1);
	Pass(1);
	check("one stuck item logs once", g_lines == 1 && g_summaries == 0);

	stash_affinity::detail::g_failLogged = {};
	g_lines = 0;
	for (int i = 0; i < 20; ++i) {
		Pass(65);  // one more than the cache keeps
	}
	check("65 stuck items over 20 passes log 65 lines", g_lines == 65);
	check("the last of them says the rest are quiet", g_summaries == 1);
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
