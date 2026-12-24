// #3542. The SDK wraps the command but has no event for the individual entry or recycled list item.
// WidgetService handles are paths, so every row's MessageText would have the same handle. Use the
// game's direct child lookup and native setters only during the actual HUD fill.
#include "chat_rows.h"
#include "presentation_glue.h"
#include "part_registry.h"

#include <D2RLPlugin/core_exports.h>
#include <Windows.h>
#include <intrin.h>
#include <ctime>

namespace pd2::chat {
namespace {

namespace net = D2RL::Network;
Rows g_rows;
thread_local Scope g_scope;
thread_local bool g_ours = false;  // inside Badged
uint64_t g_directReturn {};

// 95032. Whole instructions before the cookie loads. Constructor includes its inline string setup
// in the signature because the nonvolatile saves alone also match unrelated functions.
using sigscan::Kind;
sigscan::Entry PushSite {"ChatPush", "chatrows", Kind::Code, 0, 0,
    "4c 8b dc 45 88 4b 20 45 89 43 18 55 53 56 57 41 55 41 57 49 8d ab 08 fd ff ff 48 81 ec c8 03 00 00"};
sigscan::Entry BuildSite {"ChatBuild", "chatrows", Kind::Code, 0, 0,
    "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 48 89 7c 24 20 41 56 48 83 ec 30 48 c7 41 08 00 00 00 00 48 8d 41 18 48 89 01 49 ba 0f 00 00 00 00 00 00 80 4c 89 51 10"};
sigscan::Entry FillSite {"ChatFill", "chatrows", Kind::Code, 0, 0,
    "40 55 53 56 41 56 41 57 48 8d ac 24 50 f2 ff ff 48 81 ec b0 0e 00 00"};
sigscan::Entry EntryAt {"ChatEntry", "chatrows", Kind::Code, 0, 0,
    "48 89 5c 24 10 48 89 6c 24 18 48 89 74 24 20 57 48 83 ec 20 48 63 fa 8b 91 00 03 00 00"};
sigscan::Entry Measure {"ChatMeasure", "chatrows", Kind::Code, 0, 0,
    "40 55 53 41 55 41 57 48 8d ac 24 38 ff ff ff 48 81 ec c8 01 00 00"};
sigscan::Entry TextBounds {"ChatTextBounds", "chatrows", Kind::Code, 0, 0,
    "48 8b c4 48 89 58 18 55 56 57 41 56 41 57 48 81 ec 20 01 00 00 0f 29 70 c8 0f 29 78 b8 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 84 24 f0 00 00 00"};
sigscan::Entry Scale {"ChatScale", "chatrows", Kind::Code, 0, 0,
    "40 53 48 83 ec 20 48 8b d9 48 8b 49 30 48 85 c9 74 13 e8 e9 ff ff ff f3 0f 59 83 80 00 00 00 48 83 c4 20 5b c3"};
sigscan::Entry Child {"ChatChild", "chatrows", Kind::Code, 0, 0,
    "48 89 5c 24 10 48 89 74 24 18 57 48 83 ec 20 48 8b 59 58 48 8b f2 48 8b 41 60"};
sigscan::Entry Bounds {"ChatBounds", "chatrows", Kind::Code, 0, 0,
    "40 53 48 83 ec 30 80 79 52 00 48 8b da 74 2a 48 8b 49 30 48 8d 54 24 20"};
sigscan::Entry Place {"ChatPlace", "chatrows", Kind::Code, -42, 0,
    "8b 07 8b 4f 04 89 43 70 89 4b 74 8b 47 08 8b 4f 0c 89 43 78 89 4b 7c"};
sigscan::Entry LinkedDraw {"ChatLinkedDraw", "chatrows", Kind::Code, 0, 0,
    "40 53 48 83 ec 20 48 8b d9 48 81 c1 70 05 00 00 48 8b 01 ff 50 18 48 8b cb 48 83 c4 20 5b e9"};
sigscan::Entry* const Sigs[] = {&PushSite, &BuildSite, &FillSite, &EntryAt, &Measure, &TextBounds, &Scale, &Child, &Bounds, &Place, &LinkedDraw};

// D2RCore's direct player line: load ChatEntryPushed, forward the reporting arguments, clear R9D,
// call RDI. Check the caller as well as the command scope so an unrelated local push cannot claim it.
constexpr char Direct[] =
    "48 8b 3d ?? ?? ?? ?? 88 5c 24 48 4c 89 5c 24 40 4c 89 54 24 38 48 89 54 24 30 48 89 44 24 28 4c 89 4c 24 20 48 89 f2 45 31 c9 ff d7 90 48 85 f6";

auto Command(const D2RL::PluginContext*, const net::ServerCommandRequest* request, void*) noexcept -> net::ServerCommandOutcome {
	if (request && request->structSize >= net::ServerCommandRequestRequiredSize && request->callNext) {
		Line line {};
		const auto session = g_rows.Session();
		std::string_view name;
		const auto sender = request->opcode == 0x26 && request->bytes ? Sender({request->bytes, request->size}, &name) : 0;
		if (sender) line = {session, presentation::link::ForChat(sender, name, static_cast<uint32_t>(session), std::time(nullptr))};
		g_scope.Dispatch(line, [&] { request->callNext(request); });
	}
	return net::ServerCommandOutcome::PassThrough;
}

using PushFn = uint64_t (*)(void*, const void*, uint32_t, uint8_t, int*, void*, void*, void*, void*, uint8_t) noexcept;
using BuildFn = void* (*)(void*, const void*, uint32_t, void*, uint8_t, int*, void*, void*, void*, void*, uint8_t) noexcept;
using FillFn = void (*)(void*, void*, int) noexcept;
PushFn g_push {};
BuildFn g_build {};
FillFn g_fill {};

auto Push(void* data, const void* text, uint32_t colour, uint8_t quick, int* channel,
          void* account, void* character, void* epoch, void* report, uint8_t flag) noexcept -> uint64_t {
	const bool direct = (g_ours || reinterpret_cast<uint64_t>(_ReturnAddress()) == g_directReturn) && !quick && channel && *channel == 4;
	return g_scope.Push(direct, text, [&] {
		return g_push(data, text, colour, quick, channel, account, character, epoch, report, flag);
	});
}

// One push constructs up to three entries from the same string object. Each ring reuses its own
// addresses. Erase on every construction, including command replies and lines without cosmetics.
auto Build(void* entry, const void* text, uint32_t colour, void* expiry, uint8_t quick, int* channel,
           void* account, void* character, void* epoch, void* report, uint8_t flag) noexcept -> void* {
	g_rows.Assign(entry, {});
	void* result = g_build(entry, text, colour, expiry, quick, channel, account, character, epoch, report, flag);
	const auto line = g_scope.Copy(text);
	if (line.session && result == entry && !quick && channel && *channel == 4) g_rows.Assign(entry, line);
	return result;
}

using Rect = D2RL::Widgets::Rect;
auto Find(void* parent, const char* name) noexcept -> void* {
	return reinterpret_cast<void* (*)(void*, const char*) noexcept>(Child.address)(parent, name);
}
auto Get(void* widget) noexcept -> Rect {
	Rect r {};
	reinterpret_cast<Rect* (*)(void*, Rect*) noexcept>(Bounds.address)(widget, &r);
	return r;
}
void Set(void* widget, Rect r) noexcept {
	reinterpret_cast<void (*)(void*, const Rect*) noexcept>(Place.address)(widget, &r);
}
void Show(void* widget, bool show) noexcept {
	// The list uses these virtuals when recycling. Drawing checks visibility, input checks enabled.
	using Toggle = void (*)(void*, bool) noexcept;
	auto** vtable = *static_cast<void***>(widget);
	reinterpret_cast<Toggle>(vtable[0x48 / sizeof(void*)])(widget, show);
	reinterpret_cast<Toggle>(vtable[0x50 / sizeof(void*)])(widget, show);
}
auto Explicit(void* widget) noexcept -> bool {
	// SetRect asserts on fitToParent. Only move the explicit containers, never the linked text.
	return widget && !static_cast<const uint8_t*>(widget)[0x52];
}
auto Linked(void* widget) noexcept -> bool {
	// Check TextBoxWithLinksWidget's draw method before reading its link count.
	return widget && (*static_cast<uint64_t**>(widget))[0x18 / sizeof(void*)] == LinkedDraw.address;
}

void Fill(void* list, void* row, int index) noexcept {
	void* group = Find(row, "PD2RChatPrefix");
	if (!group) return g_fill(list, row, index);
	Show(group, false);
	void* stock = Find(row, "MessageText");
	if (!Linked(stock)) return g_fill(list, row, index);
	Show(stock, true);
	const auto revision = g_rows.Revision();
	g_fill(list, row, index);
	if (index < 0 || !Explicit(row) || revision != g_rows.Revision()) return;
	const auto entryAt = reinterpret_cast<void* (*)(void*, int) noexcept>(EntryAt.address);
	void* entry = entryAt(list, index);
	const Line line = g_rows.Lookup(entry);
	const Prefix prefix = Select(line.prefix);
	if (!prefix.Inset()) return;

	// HD can keep the full template width even for one word. Use Fill's own text bounds and
	// list scale instead of treating the row width as the width of the message.
	Rect measured {};
	reinterpret_cast<Rect* (*)(void*, Rect*, int) noexcept>(Measure.address)(list, &measured, index);
	auto rect = Get(row);
	const int available = Width - prefix.Inset();
	if (measured.width != Width || rect.width <= 0 || (rect.width != Width && rect.width > available) ||
	    *reinterpret_cast<const size_t*>(static_cast<const uint8_t*>(stock) + 0x560)) return;
	Rect text {};
	reinterpret_cast<void (*)(void*, Rect*) noexcept>(TextBounds.address)(static_cast<uint8_t*>(stock) + 0x570, &text);
	const float scale = reinterpret_cast<float (*)(void*) noexcept>(Scale.address)(list);
	if (!prefix.Fits(text.width, scale, measured.height)) return;
	void* body = Find(group, "PrefixBody");
	void* title = Find(group, "PrefixTitle");
	void* badges[] = {Find(group, "Badge1"), Find(group, "Badge2"), Find(group, "Badge3")};
	if (!Explicit(body) || !Explicit(title) || !Linked(Find(body, "MessageText")) || !badges[0] || !badges[1] || !badges[2]) return;
	if (prefix.badge) {
		void* badge = badges[prefix.badge - 1];
		if (!Explicit(badge)) return;
		auto icon = Get(badge);
		icon.y = (measured.height - BadgeSize) / 2;
		Set(badge, icon);
	}
	for (int i = 0; i < 3; ++i) Show(badges[i], prefix.badge == i + 1);
	Show(title, prefix.title);
	Set(title, {prefix.badge ? BadgeSpace : 0, 0, TitleSpace, measured.height});
	Set(body, {prefix.Inset(), 0, available, measured.height});
	// Native fill uses its second argument only as the parent of MessageText and to size that
	// parent. Keep the original row ready for fallback, including all native link processing.
	g_fill(list, body, index);
	const int filled = Get(body).width;
	if (filled != (rect.width == Width ? available : rect.width) || entryAt(list, index) != entry ||
	    revision != g_rows.Revision() || line.session != g_rows.Session()) return;
	if (rect.width != Width) {
		rect.width += prefix.Inset();
		Set(row, rect);
	}
	Show(stock, false);
	Show(group, true);
}

template <class Fn>
auto Hook(const D2RL::PluginContext* context, const sigscan::Entry& site, int length, Fn hook, Fn* original) noexcept -> bool {
	uint8_t bytes[sigscan::MaxPattern];
	bool mask[sigscan::MaxPattern];
	if (sigscan::Parse(site.pattern, bytes, mask) < length) return false;
	for (int i = 0; i < length; ++i)
		if (!mask[i]) return false;
	return context->InstallInlineHook(site.rva, bytes, static_cast<uint32_t>(length), hook, original);
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const D2RL::NetworkService* network {};
	if (context->QueryService(&network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceWrapServerCommandFieldEnd) || !network->wrapServerCommand) {
		std::snprintf(report, size, "off: no server command wrapper");
		return;
	}
	sigscan::Resolve(Sigs, std::size(Sigs), context->exeBase, nullptr, 0);
	for (auto* site : Sigs) {
		if (site->state != sigscan::State::Ok) {
			std::snprintf(report, size, "off: %s %s", site->name, sigscan::StateText(site->state));
			return;
		}
	}
	const auto core = reinterpret_cast<uint64_t>(GetModuleHandleA(D2RL::CoreExports::CoreDllName));
	uint64_t offset {};
	if (!core || sigscan::ScanUnique(core, Direct, 44, &offset) != 1) {
		std::snprintf(report, size, "off: direct chat caller unavailable");
		return;
	}
	g_directReturn = core + offset;
	const net::ServerCommandWrapperRegistration wrapper {net::ServerCommandWrapperRegistrationSize, 0x26, Command, nullptr};
	net::ServerCommandWrapperHandle handle {};
	// Register last. Until the wrapper is active the hooks simply pass through with no sender.
	const bool ok = Hook(context, BuildSite, 20, Build, &g_build) && Hook(context, PushSite, 19, Push, &g_push) &&
	                Hook(context, FillSite, 23, Fill, &g_fill) && network->wrapServerCommand(context, &wrapper, &handle) == net::Result::Success;
	std::snprintf(report, size, "%s", ok ? "on" : "off: hook or wrapper refused");
}

parts::PartReg g_part(167, "chatrows", Install);
}  // namespace

void Reset(uint32_t local) noexcept { g_rows.Reset(local); }

void Badged(const char* badge, void (*show)(void*) noexcept, void* arg) noexcept {
	g_ours = true;
	g_scope.Dispatch({g_rows.Session(), presentation::PrefixOf({}, badge)}, [&] { show(arg); });
	g_ours = false;
}
}  // namespace pd2::chat
