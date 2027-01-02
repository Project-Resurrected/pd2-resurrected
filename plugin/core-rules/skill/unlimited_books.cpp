// Navigator/Almanac skill picker (#2124). D2R's item-skill resolvers reject the books' ubru type before consulting
// books.txt. Adding a scroll/book type changes the item save layout and hides existing characters, so leave the
// data alone. The SDK has no inventory-item skill grant/use service: extend the two native resolvers by item code.
// Server 93847 0x475840 feeds 0x475e00 (inventory add/remove/load, one level for a non-book with zero quantity).
// Client 0x36edd0 feeds packet 0x3f's inventory search (0x1c7a30), which sends the existing pSpell use message.
// All other items retain D2R's resolvers; existing spells 17/18 keep the unlimited books after use.
// Controller: D2R's Town Portal button is one slot for scroll and tome (#4127, SlotSkill).
#include "common.h"
#include "registry.h"

#include "sig_hook.h"

#include <D2RLPlugin/item.h>

#include <cstdio>

namespace {

using ResolveFn = uint64_t (*)(d2r::Unit*) noexcept;
ResolveFn g_server = nullptr, g_client = nullptr;

constexpr auto UnlimitedSkill(uint32_t code) noexcept -> int32_t {
	return code == D2RL::Items::MakeItemCode("rtp") ? 583 :
	       code == D2RL::Items::MakeItemCode("rid") ? 582 : -1;
}
static_assert(UnlimitedSkill(D2RL::Items::MakeItemCode("rtp")) == 583);
static_assert(UnlimitedSkill(D2RL::Items::MakeItemCode("rid")) == 582);
static_assert(UnlimitedSkill(D2RL::Items::MakeItemCode("tbk")) == -1);
static_assert(UnlimitedSkill(D2RL::Items::MakeItemCode("isc")) == -1 && UnlimitedSkill(0) == -1);

auto ItemSkill(d2r::Unit* item) noexcept -> int32_t {
	return item ? UnlimitedSkill(d2r::Engine<uint32_t (*)(d2r::Unit*) noexcept>(d2r::sig::ItemCode)(item)) : -1;
}

auto ServerSkill(d2r::Unit* item) noexcept -> uint64_t {
	const int32_t skill = ItemSkill(item);
	return skill >= 0 ? skill : g_server(item);
}

auto ClientSkill(d2r::Unit* item) noexcept -> uint64_t {
	const int32_t skill = ItemSkill(item);
	return skill >= 0 ? skill : g_client(item);
}

// A controller's skill slot holds 359 for Town Portal, and D2R's slot resolver answers with the scroll (219) if the player
// has one, else the tome (220), whether they have it or not. With only a Navigator the button was grey and did nothing.
// A skill from an item in the inventory has owner -1 and the charges at +0x48; the unlimited books have 1 (0x475e00).
// The press, its checks and the picture on the button all ask this resolver. No SDK service covers a controller's slots.
constexpr int32_t Tome = 220, NoOwner = -1, SkillCharges = 0x48;
using SlotFn = int32_t (*)(int32_t slot) noexcept;
using ControllerFn = bool (*)() noexcept;
using OwnedSkillFn = uint8_t* (*)(d2r::Unit*, int32_t skill, int32_t owner) noexcept;
SlotFn g_slot = nullptr;
ControllerFn g_controller = nullptr;
OwnedSkillFn g_ownedSkill = nullptr;

constexpr auto PortalSkill(int32_t skill, int32_t tome, int32_t navigator) noexcept -> int32_t {
	return skill == Tome && tome <= 0 && navigator > 0 ? 583 : skill;
}
static_assert(PortalSkill(Tome, 0, 1) == 583);    // only a Navigator, or an empty tome beside it
static_assert(PortalSkill(Tome, 20, 1) == Tome);  // a tome with charges stays first, as in D2R
static_assert(PortalSkill(Tome, 0, 0) == Tome && PortalSkill(219, 0, 1) == 219 && PortalSkill(54, 0, 1) == 54);

auto Charges(d2r::Unit* player, int32_t skill) noexcept -> int32_t {
	const uint8_t* owned = g_ownedSkill(player, skill, NoOwner);
	return owned != nullptr ? d2r::At<int32_t>(owned, SkillCharges) : 0;
}

auto SlotSkill(int32_t slot) noexcept -> int32_t {
	const int32_t skill = g_slot(slot);
	if (skill != Tome || !g_controller()) {
		return skill;
	}
	auto* player = d2r::Engine<d2r::Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(
	    d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	return player != nullptr ? PortalSkill(skill, Charges(player, Tome), Charges(player, 583)) : skill;
}

constexpr const char* SlotPattern =
    "40 53 48 83 ec 20 48 63 d9 83 fb 0f 76 14 48 8d 4c 24 30 c6 44 24 30 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc e8 ?? ?? ?? "
    "?? 84 c0 74 16 e8 ?? ?? ?? ?? 03 c3 48 98 48 6b c8 1c 48 8d 05 ?? ?? ?? ?? eb 0b 48 6b cb 1c 48 8d 05 ?? ?? ?? ?? "
    "48 03 c8 8b 19 e8 ?? ?? ?? ?? 84 c0 74 53 e8 ?? ?? ?? ?? 8b c8 e8 ?? ?? ?? ?? 48 85 c0 74 42 81 fb 67 01 00 00 75 "
    "3a ba db 00 00 00 41 b8 ff ff ff ff 48 8b c8 e8 ?? ?? ?? ??";
constexpr uint8_t SlotEntry[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x63, 0xd9};
// Two of its own calls: whether a controller is in use, and the player's skill by id and owner
sigscan::Entry Controller {"UnlimitedBookController", "skills", sigscan::Kind::Rip, 0x23, 0x27, SlotPattern};
sigscan::Entry OwnedSkill {"UnlimitedBookOwnedSkill", "skills", sigscan::Kind::Rip, 0x82, 0x86, SlotPattern};

constexpr const char* ServerPattern =
    "40 57 48 83 ec 20 48 8b f9 48 85 c9 75 13 88 4c 24 30 48 8d 4c 24 30 e8 ?? ?? ?? ?? 84 c0 74 01 cc ba 16 00 00 00";
constexpr uint8_t ServerEntry[] = {0x40, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xf9, 0x48, 0x85, 0xc9};
constexpr const char* ClientPattern =
    "48 89 5c 24 08 57 48 83 ec 20 ba 12 00 00 00 48 8b d9 e8 ?? ?? ?? ?? 85 c0 0f 84 ?? ?? ?? ?? 48 85 db";
constexpr uint8_t ClientEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x20,
                                    0xba, 0x12, 0x00, 0x00, 0x00};

}  // namespace

auto InstallUnlimitedBooks(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool code = d2r::sig::ItemCode.state == sigscan::State::Ok;
	const bool client = code && sigscan::HookBySignature(context, "UnlimitedBookClientSkill", ClientPattern, 0,
	    ClientEntry, sizeof(ClientEntry), &ClientSkill, &g_client);
	// Enable grants only after skill-bar use is ready.
	const bool server = client && sigscan::HookBySignature(context, "UnlimitedBookServerSkill", ServerPattern, 0,
	    ServerEntry, sizeof(ServerEntry), &ServerSkill, &g_server);
	sigscan::Entry* entries[] = {&Controller, &OwnedSkill};
	sigscan::Resolve(entries, 2, context->exeBase, nullptr, 0);
	bool slot = server && Controller.state == sigscan::State::Ok && OwnedSkill.state == sigscan::State::Ok &&
	            d2r::sig::ClientPlayer.state == sigscan::State::Ok && d2r::sig::LocalPlayerSlot.state == sigscan::State::Ok;
	if (slot) {
		g_controller = reinterpret_cast<ControllerFn>(Controller.address);
		g_ownedSkill = reinterpret_cast<OwnedSkillFn>(OwnedSkill.address);
		slot = sigscan::HookBySignature(context, "UnlimitedBookSlotSkill", SlotPattern, 0, SlotEntry, sizeof(SlotEntry),
		    &SlotSkill, &g_slot);
	}
	plog::Info("unlimited-books: inventory skill grant %s, skill-bar use %s, controller Town Portal %s", server ? "on" : "FAILED",
	           client ? "on" : "FAILED", slot ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; unlimited-books %s", server && client && slot ? "on" : "FAILED");
	}
	return server && client && slot;
}

PD2R_RULE(InstallUnlimitedBooks, 290)
