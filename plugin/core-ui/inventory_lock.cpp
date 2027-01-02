// Lock Inventory (#1578). The padlock is two ButtonWidgets at one spot in the HD and legacy inventory layouts, InventoryLock
// (unlocked art) and InventoryLockOn (locked); a frame watch shows only the one matching the lock, because this loader's
// widget service cannot set a toggle button's state (the controller layout keeps one button, for the pad focus, under a
// locked-art image the watch shows, #1675). Their click message (PanelManager:OpenPanel:core-ui/InventoryLock,
// caught and consumed like the altar's confirm) flips the lock. The lock stays across games and is saved per character
// (config/inventory-lock-<name>.locked exists while locked; inventory-lock.locked holds the last lock, which the
// padlock shows on entry until the character is read), as PD2 keeps it in its settings and sends it
// to the server (ProjectDiablo.dll 0x102d15c0, packet 0x5c), whose wrappers of the body-slot handlers refuse while it is
// on (0x10394bd0 and others) and send the player their class's "it's locked" line (0x1037f3b0).
//
// Native: no SDK service sees a body-slot change. ItemInteractionService skips equipment and cursor paths, the
// inventory item policies apply to custom pages only, and InputService sees bindings, not slot clicks. So wrappers of the
// server's client commands (NetworkService; loader 1.4 owns the dispatch) drop the messages that change a body slot
// (ChangesEquipment) from each locked player; clicks, Ctrl/Shift clicks and the pad all send those. The
// client marks the item pending and its timer clears it, as for any refused move.
//
// A TCP/IP guest sends its lock preference to the host over a private SDK channel.
// The charm rows (#1727) are locked by the 0x19 take and 0x18 put messages.
#include "inventory_lock.h"
#include "binds/stock_exchange.h"
#include "stash_tabs.h"
#include "part_registry.h"

#include "image_gate.h"
#include "log.h"
#include "host_game.h"
#include "set_home.h"
#include "stash_affinity.h"
#include "stash_home.h"
#include "sig_hook.h"
#include "unit_message.h"

#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include <windows.h>

namespace inventory_lock {

namespace {

using d2r::Game;
using d2r::Unit;
namespace net = D2RL::Network;

constexpr uint8_t Equip[] = {0x1a, 0, 0, 0, 0, 4, 0, 0, 0};
constexpr uint8_t ShiftUnequip[] = {0x58, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
constexpr uint8_t MercSwap[] = {0x51, 1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0};
constexpr uint8_t MercToGrid[] = {0x5b, 1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
constexpr uint8_t DropWorn[] = {0x5c, 1, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0, 0, 0, 1, 0, 0, 0};
constexpr uint8_t DropFromGrid[] = {0x5c, 1, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0, 7, 0, 0, 0};
constexpr uint8_t GridList[] = {0x22, 0xff, 0xff, 0xff, 0xff, 7, 0, 0, 0, 0};
constexpr uint8_t BodyList[] = {0x22, 7, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0};
constexpr auto ListOf(uint8_t mode) noexcept {
	struct { uint8_t b[0x20] {}; } p;
	p.b[0] = 0x60;
	p.b[0x15] = mode;
	return p;
}
constexpr uint8_t UseItem[] = {0x26, 0, 0, 0, 0};
constexpr uint8_t Insert[] = {0x18, 0, 0, 0, 0};
static_assert(ChangesEquipment(Equip, sizeof Equip));
static_assert(ChangesEquipment(ShiftUnequip, sizeof ShiftUnequip));
static_assert(ChangesEquipment(MercSwap, sizeof MercSwap) && ChangesEquipment(MercToGrid, sizeof MercToGrid));
static_assert(ChangesEquipment(DropWorn, sizeof DropWorn));
static_assert(!ChangesEquipment(DropFromGrid, sizeof DropFromGrid));  // a drop from a page is not a body slot
static_assert(!ChangesEquipment(DropWorn, 0x0c));  // too short to hold the page
static_assert(!ChangesEquipment(GridList, sizeof GridList));  // a grid's list move: not a body slot
static_assert(ChangesEquipment(BodyList, sizeof BodyList));
static_assert(ChangesEquipment(ListOf(1).b, 0x20) && ChangesEquipment(ListOf(2).b, 0x20));
static_assert(!ChangesEquipment(ListOf(0).b, 0x20) && !ChangesEquipment(ListOf(3).b, 0x20));
static_assert(!ChangesEquipment(ListOf(1).b, 0x15));  // too short to hold the mode
static_assert(!ChangesEquipment(UseItem, sizeof UseItem) && !ChangesEquipment(Insert, sizeof Insert));
constexpr uint8_t TakeIt[] = {0x19, 7, 0, 0, 0};
constexpr uint8_t PutLow[] = {0x18, 7, 0, 0, 0, 3, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0};
constexpr uint8_t PutHigh[] = {0x18, 7, 0, 0, 0, 3, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0};
constexpr uint8_t PutStash[] = {0x18, 7, 0, 0, 0, 3, 0, 0, 0, 5, 0, 0, 0, 4, 0, 0, 0};
constexpr auto RowIs3 = [](uint32_t) { return 3; };
constexpr auto RowIs4 = [](uint32_t) { return 4; };
constexpr auto NoRow = [](uint32_t) { return -1; };
constexpr auto AllCharms = [](uint32_t) { return true; };
constexpr auto NoCharms = [](uint32_t) { return false; };
constexpr uint8_t SwapIn[] = {0x1f, 9, 0, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0};
constexpr uint8_t CtrlDrop[] = {0x5c, 7, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0, 9, 0, 4, 0};
constexpr auto OnlyId7Row4 = [](uint32_t id) { return id == 7 ? 4 : -1; };
static_assert(TouchesCharmRows(SwapIn, sizeof SwapIn, OnlyId7Row4, AllCharms) && !TouchesCharmRows(SwapIn, sizeof SwapIn, NoRow, AllCharms));
constexpr auto GridMove = [] { auto p = ListOf(0); p.b[1] = 7; for (int i = 5; i < 9; ++i) p.b[i] = 0xff; p.b[0x0d] = 7; return p; }();
constexpr auto PlayerIdOnly = [] { auto p = ListOf(0); p.b[1] = 7; return p; }();
static_assert(TouchesCharmRows(GridMove.b, 0x20, OnlyId7Row4, AllCharms));  // 0x60 mode 0: the item at +0x0d
static_assert(!TouchesCharmRows(PlayerIdOnly.b, 0x20, OnlyId7Row4, AllCharms));  // 0x60 +1 is a player id, never asked
static_assert(TouchesCharmRows(CtrlDrop, sizeof CtrlDrop, OnlyId7Row4, AllCharms) && !TouchesCharmRows(CtrlDrop, 4, OnlyId7Row4, AllCharms));
static_assert(TouchesCharmRows(TakeIt, sizeof TakeIt, RowIs4, AllCharms) && !TouchesCharmRows(TakeIt, sizeof TakeIt, RowIs3, AllCharms));
static_assert(!TouchesCharmRows(TakeIt, sizeof TakeIt, NoRow, AllCharms) && !TouchesCharmRows(TakeIt, 4, RowIs4, AllCharms));
static_assert(TouchesCharmRows(PutLow, sizeof PutLow, NoRow, AllCharms) && !TouchesCharmRows(PutHigh, sizeof PutHigh, NoRow, AllCharms));
static_assert(!TouchesCharmRows(PutLow, sizeof PutLow, NoRow, NoCharms));  // a non-charm put stays allowed (#2181)
constexpr auto CursorIs9 = [](uint32_t id) { return id == 9; };  // SwapIn: cursor id 9, stored id 7
static_assert(TouchesCharmRows(SwapIn, sizeof SwapIn, OnlyId7Row4, CursorIs9));  // a charm swapped onto a non-charm in the rows (#2181)
static_assert(!TouchesCharmRows(SwapIn, sizeof SwapIn, OnlyId7Row4, NoCharms));  // non-charms both ways: allowed
static_assert(!TouchesCharmRows(TakeIt, sizeof TakeIt, RowIs4, NoCharms));  // a non-charm take stays allowed
static_assert(!TouchesCharmRows(PutStash, sizeof PutStash, NoRow, AllCharms) && !TouchesCharmRows(PutLow, 16, NoRow, AllCharms));
namespace aff = pd2::affinity;
// the Maps and Bossing tabs refuse a drop that is not the item's own cell (#1726)
constexpr auto Own = [](uint32_t code, uint32_t shown, uint32_t page, int32_t x, int32_t y) {
	return aff::AtHome(aff::HomeOf(code), code, shown, true, page, x, y);
};
// the one rule of the server filter and the client's cell test (#1745): the item (code; 0 unknown) may stand at (x, y) of page
constexpr auto HomeCell(uint32_t code, uint32_t shown, uint32_t page, int32_t x, int32_t y) noexcept -> bool {
	return code != 0 && Own(code, shown, page, x, y);
}
// the client's cell test (#1745) refuses the cursor item (mode 4) on a stash cell (grid 4) of the open tab's page that is not its own
constexpr uint8_t StashGrid = 4;
constexpr auto CellRefused(uint8_t grid, uint32_t page, int32_t mode, uint32_t code, uint32_t shown, int32_t x, int32_t y) noexcept
	-> bool {
	return grid == StashGrid && page != 0 && mode == 4 && !HomeCell(code, shown, page, x, y);
}
static_assert(CellRefused(StashGrid, aff::MapsPage, 4, aff::Code("gcv"), 0, 3, 2));                   // a gem over a map cell: red
static_assert(!CellRefused(StashGrid, aff::MapsPage, 4, aff::Code("m04"), aff::Code("m04"), 3, 2));   // the shown base's map
static_assert(!CellRefused(StashGrid, aff::BossingPage, 4, aff::Code("dcma"), 0, 0, 0));              // a boss item on its cell
static_assert(!CellRefused(StashGrid, aff::MapsPage, 4, aff::Code("imma"), 0, 0, 4));                 // a map currency on its own cell
static_assert(!CellRefused(StashGrid, aff::MapsPage, 4, aff::Code("rrra"), aff::Code("m01"), 1, 7));  // with a base shown too
static_assert(CellRefused(StashGrid, aff::MapsPage, 4, aff::Code("imma"), 0, 1, 7));                  // in another currency's cell
static_assert(CellRefused(StashGrid, aff::BossingPage, 4, aff::Code("dcbl"), 0, 0, 0));               // dcbl on dcma's cell
static_assert(!CellRefused(StashGrid, 0, 4, aff::Code("gcv"), 0, 3, 2));                               // no tab open
static_assert(!CellRefused(0, aff::MapsPage, 4, aff::Code("gcv"), 0, 3, 2));                          // the inventory grid
static_assert(!CellRefused(StashGrid, aff::MapsPage, 0, aff::Code("gcv"), 0, 3, 2));                  // not the cursor item
static_assert(CellRefused(StashGrid, aff::MapsPage, 4, 0, 0, 3, 2));                                   // unknown code, as PutOk
constexpr auto Nop = [](uint32_t, uint32_t, int32_t, int32_t) { return true; };
constexpr auto Never = [](uint32_t, uint32_t, int32_t, int32_t) { return false; };
constexpr uint8_t SwapStash[] = {0x1f, 9, 0, 0, 0, 7, 0, 0, 0, 4, 0, 0, 0, 2, 0, 2, 0, 2, 0, 2, 0};  // a stash swap at cell 2,2
constexpr uint8_t PutGem[] = {0x18, 7, 0, 0, 0, 3, 0, 0, 0, 2, 0, 0, 0, 4, 0, 0, 0};
constexpr uint8_t PutBoss[] = {0x18, 7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0};
constexpr uint8_t PutInv[] = {0x18, 7, 0, 0, 0, 3, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0};
constexpr auto GemPut = [](uint32_t, int32_t x, int32_t y) { return Own(aff::Code("gcv"), 0, aff::MapsPage, x, y); };
constexpr auto MapPut = [](uint32_t, int32_t x, int32_t y) { return Own(aff::Code("m04"), aff::Code("m04"), aff::MapsPage, x, y); };
constexpr auto BossPut = [](uint32_t, int32_t x, int32_t y) { return Own(aff::Code("dcma"), 0, aff::BossingPage, x, y); };
constexpr auto WrongBossPut = [](uint32_t, int32_t x, int32_t y) { return Own(aff::Code("dcbl"), 0, aff::BossingPage, x, y); };
static_assert(MisplacedOnTab(PutGem, sizeof PutGem, aff::MapsPage, GemPut, Nop));   // a 1x1 gem into a map cell: refused
static_assert(!MisplacedOnTab(PutGem, sizeof PutGem, aff::MapsPage, MapPut, Nop));  // a map of the shown base into its cell
static_assert(!MisplacedOnTab(PutBoss, sizeof PutBoss, aff::BossingPage, BossPut, Nop));  // a boss item into its own cell
static_assert(MisplacedOnTab(PutBoss, sizeof PutBoss, aff::BossingPage, WrongBossPut, Nop));  // dcbl into dcma's cell: refused
static_assert(!MisplacedOnTab(PutGem, sizeof PutGem, 0, GemPut, Nop));  // no tab open
static_assert(!MisplacedOnTab(PutInv, sizeof PutInv, aff::MapsPage, GemPut, Nop));  // the inventory grid is not the stash
static_assert(MisplacedOnTab(SwapStash, sizeof SwapStash, aff::MapsPage, GemPut, Never) && !MisplacedOnTab(SwapStash, sizeof SwapStash, aff::MapsPage, GemPut, Nop));
static_assert(!MisplacedOnTab(SwapIn, sizeof SwapIn, aff::MapsPage, GemPut, Never));  // a swap on the inventory (page 0) is never filtered
static_assert(!MisplacedOnTab(SwapStash, 0x14, aff::MapsPage, GemPut, Never));  // too short
// #1749: a shared page's swap is 0x14, its +9 the page owner's unit id (here 0x31), not a grid
constexpr uint8_t SwapShared[] = {0x14, 9, 0, 0, 0, 7, 0, 0, 0, 0x31, 0, 0, 0, 0, 0, 2, 0, 1, 0, 2, 0};
static_assert(MisplacedOnTab(SwapShared, sizeof SwapShared, aff::MapsPage, GemPut, Never));   // a scroll onto a map's cell 1,2
static_assert(!MisplacedOnTab(SwapShared, sizeof SwapShared, aff::MapsPage, GemPut, Nop));
static_assert(!MisplacedOnTab(SwapShared, sizeof SwapShared, 0, GemPut, Never));  // no tab open
static_assert(!MisplacedOnTab(SwapShared, 0x14, aff::MapsPage, GemPut, Never));   // too short
static_assert(MisplacedOnTab(SwapShared, sizeof SwapShared, aff::MapsPage, GemPut,
                             [](uint32_t, uint32_t, int32_t x, int32_t y) { return x != 1 || y != 2; }));  // reads +0x11 packed
// and its put is 0x45: the cursor item +1, the owner +5, the cell +9 packed (here 1,3)
constexpr uint8_t PutShared[] = {0x45, 7, 0, 0, 0, 0x31, 0, 0, 0, 1, 0, 3, 0};
constexpr auto At13 = [](uint32_t id, int32_t x, int32_t y) { return id == 7 && x == 1 && y == 3; };
static_assert(MisplacedOnTab(PutShared, sizeof PutShared, aff::MapsPage, GemPut, Nop));  // a gem onto a map cell
static_assert(!MisplacedOnTab(PutShared, sizeof PutShared, aff::MapsPage, At13, Nop));
static_assert(!MisplacedOnTab(PutShared, sizeof PutShared, 0, GemPut, Nop) && !MisplacedOnTab(PutShared, 0x0c, aff::MapsPage, GemPut, Nop));
// a currency onto its own stacked cell (0,4) as a 0x1f: the cells are packed y << 16 | x (#1744)
constexpr uint8_t SwapOwnCell[] = {0x1f, 9, 0, 0, 0, 7, 0, 0, 0, 4, 0, 0, 0, 0, 0, 4, 0, 0, 0, 4, 0};
static_assert(!MisplacedOnTab(SwapOwnCell, sizeof SwapOwnCell, aff::MapsPage, GemPut,
                              [](uint32_t, uint32_t, int32_t x, int32_t y) { return Own(aff::Code("imma"), 0, aff::MapsPage, x, y); }));
static_assert(MisplacedOnTab(SwapOwnCell, sizeof SwapOwnCell, aff::MapsPage, GemPut,
                             [](uint32_t, uint32_t, int32_t x, int32_t y) { return Own(aff::Code("imma"), 0, aff::MapsPage, x + 1, y); }));
// the stored item's cell +0x0d (1,4) and the clicked cell +0x11 (0,4) differ: only +0x11 counts
constexpr uint8_t SwapOntoOwn[] = {0x1f, 9, 0, 0, 0, 7, 0, 0, 0, 4, 0, 0, 0, 1, 0, 4, 0, 0, 0, 4, 0};
constexpr uint8_t SwapOffOwn[] = {0x1f, 9, 0, 0, 0, 7, 0, 0, 0, 4, 0, 0, 0, 0, 0, 4, 0, 1, 0, 4, 0};
constexpr auto ImmaSwap = [](uint32_t, uint32_t, int32_t x, int32_t y) { return Own(aff::Code("imma"), 0, aff::MapsPage, x, y); };
static_assert(!MisplacedOnTab(SwapOntoOwn, sizeof SwapOntoOwn, aff::MapsPage, GemPut, ImmaSwap));
static_assert(MisplacedOnTab(SwapOffOwn, sizeof SwapOffOwn, aff::MapsPage, GemPut, ImmaSwap));
// #1744: a stash 0x21 (grid +0x0d 4) on an open Maps or Bossing tab is the plugin's; the inventory's, or with no tab, D2R's
constexpr uint8_t StackStash[] = {0x21, 9, 0, 0, 0, 7, 0, 0, 0, 1, 0, 0, 0, 4, 0, 0, 0, 0, 0, 4, 0};
constexpr uint8_t StackInv[] = {0x21, 9, 0, 0, 0, 7, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 9, 0, 6, 0};
static_assert(TabStack(StackStash, sizeof StackStash, aff::MapsPage) && TabStack(StackStash, sizeof StackStash, aff::BossingPage));
static_assert(!TabStack(StackInv, sizeof StackInv, aff::MapsPage) && !TabStack(StackStash, sizeof StackStash, 0));
static_assert(!TabStack(StackStash, 0x14, aff::MapsPage) && !TabStack(SwapOwnCell, sizeof SwapOwnCell, aff::MapsPage));
// #1772: a shared page's take, 0x46 (0x0d bytes): item 7 off owner 0x31's page; 0x19 (0x11 bytes) is the other grids'
constexpr uint8_t TakeShared[] = {0x46, 7, 0, 0, 0, 0x31, 0, 0, 0, 0, 0, 4, 0};
constexpr uint8_t TakeGrid[] = {0x19, 7, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
constexpr auto Big7 = [](uint32_t id) { return id == 7; };
constexpr auto Owner31IsBossing = [](uint32_t owner) { return owner == 0x31 ? aff::BossingPage : UINT32_MAX; };
static_assert(BigTake(TakeShared, sizeof TakeShared, Owner31IsBossing, Big7));
static_assert(!BigTake(TakeShared, sizeof TakeShared, [](uint32_t) { return 0U; }, Big7));  // a page that is not reserved
static_assert(!BigTake(TakeShared, sizeof TakeShared, [](uint32_t) { return UINT32_MAX; }, Big7));  // owner not found
static_assert(!BigTake(TakeShared, sizeof TakeShared, Owner31IsBossing, [](uint32_t) { return false; }));  // not a big stack
static_assert(!BigTake(TakeShared, 0x0c, Owner31IsBossing, Big7) && !BigTake(TakeGrid, sizeof TakeGrid, Owner31IsBossing, Big7));
static_assert(!ChangesEquipment(nullptr, 9) && !ChangesEquipment(Equip, 0));
// #1756: 0x14 (+9) and 0x45 (+5) name their page by the owner; 0x18 and 0x1f, or an owner not found, take the open tab's
constexpr auto Owner31IsMaps = [](uint32_t owner) { return owner == 0x31 ? aff::MapsPage : UINT32_MAX; };
constexpr auto OwnerOnPage3 = [](uint32_t) { return 0U; };
static_assert(MessagePage(SwapShared, sizeof SwapShared, 0, Owner31IsMaps) == aff::MapsPage);  // the tab closed before the tick
static_assert(MessagePage(PutShared, sizeof PutShared, aff::BossingPage, Owner31IsMaps) == aff::MapsPage);  // another tab open
static_assert(MessagePage(PutShared, sizeof PutShared, aff::MapsPage, OwnerOnPage3) == 0);  // a page that is not reserved
static_assert(MessagePage(SwapStash, sizeof SwapStash, aff::MapsPage, OwnerOnPage3) == aff::MapsPage);  // 0x1f has no owner
static_assert(MessagePage(PutShared, 8, aff::MapsPage, OwnerOnPage3) == aff::MapsPage);  // too short to hold the owner
static_assert(MessagePage(PutShared, sizeof PutShared, aff::MapsPage, [](uint32_t) { return UINT32_MAX; }) == aff::MapsPage);
// #1757: 0x55, a quick-move of item 7 into owner 0x31's grid 4 at cell 2,3 (+0x19 0); out of it (+0x19 1) is never refused
constexpr uint8_t QuickIn[] = {0x55, 7, 0, 0, 0, 0x31, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0,
                               4, 0, 0, 0, 2, 0, 3, 0, 0, 0, 0, 0};
constexpr uint8_t QuickOut[] = {0x55, 7, 0, 0, 0, 0x31, 0, 0, 0, 4, 0, 0, 0, 2, 0, 3, 0,
                                0, 0, 0, 0, 1, 0, 1, 0, 1, 0, 0, 0};
static_assert(sizeof QuickIn == 0x1d && sizeof QuickOut == 0x1d);
static_assert([] {
	GuestMove move {};
	return GuestTake(SwapShared, sizeof SwapShared, move) && move.swap && move.stored == 7 && move.owner == 0x31 &&
	       !GuestTake(SwapShared, sizeof SwapShared - 1, move) && !GuestTake(SwapStash, sizeof SwapStash, move) &&
	       GuestTake(QuickOut, sizeof QuickOut, move) && !move.swap && move.stored == 7 && move.owner == 0x31 &&
	       GuestTake(TakeShared, sizeof TakeShared, move) && !move.swap && move.stored == 7 && move.owner == 0x31 &&
	       !GuestTake(QuickIn, sizeof QuickIn, move) && !GuestTake(QuickOut, sizeof QuickOut - 1, move) &&
	       !GuestTake(TakeGrid, sizeof TakeGrid, move) && !GuestTake(TakeShared, sizeof TakeShared - 1, move);
}());
constexpr auto Homeless7 = [](uint32_t id) { return id == 7; };
constexpr auto Homed = [](uint32_t) { return false; };
static_assert(QuickMoveOnTab(QuickIn, sizeof QuickIn, aff::MapsPage, Homeless7));
// #3877: the padlock and a quick-move out of the charm rows: 0x55 to a shared page, 0x54 (item +1, from grid +5 cell +9, to grid
// +0x0d cell +0x11) to the player's own stash or Cube
constexpr uint8_t QuickOwn[] = {0x54, 7, 0, 0, 0, 0, 0, 0, 0, 1, 0, 4, 0, 4, 0, 0, 0, 2, 0, 3, 0};
static_assert(sizeof QuickOwn == 0x15);
static_assert(TouchesCharmRows(QuickOwn, sizeof QuickOwn, OnlyId7Row4, AllCharms) && TouchesCharmRows(QuickIn, sizeof QuickIn, OnlyId7Row4, AllCharms));
static_assert(!TouchesCharmRows(QuickOwn, sizeof QuickOwn, RowIs3, AllCharms) && !TouchesCharmRows(QuickOwn, sizeof QuickOwn, RowIs4, NoCharms));
static_assert(!TouchesCharmRows(QuickOut, sizeof QuickOut, NoRow, AllCharms));  // out of the stash: not a stored inventory item
static_assert(!QuickMoveOnTab(QuickIn, sizeof QuickIn, aff::MapsPage, Homed));  // a homed item: the watch routes it
static_assert(!QuickMoveOnTab(QuickOut, sizeof QuickOut, aff::MapsPage, Homeless7));  // out of the page
static_assert(!QuickMoveOnTab(QuickIn, sizeof QuickIn, 0, Homeless7) && !QuickMoveOnTab(QuickIn, 0x1c, aff::MapsPage, Homeless7));
static_assert(MessagePage(QuickIn, sizeof QuickIn, 0, Owner31IsMaps) == aff::MapsPage);
static_assert(!MisplacedOnTab(QuickIn, sizeof QuickIn, aff::MapsPage, GemPut, Never));  // 0x55 is QuickMoveOnTab's

constexpr char Command[] = "core-ui/InventoryLock";
constexpr char Unlocked[] = "InventoryLock", Locked[] = "InventoryLockOn", LockedArt[] = "InventoryLockOnArt";
constexpr const char* Panels[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};
constexpr uint32_t WatchFrames = 10;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
std::atomic<bool> g_locked {false};
std::atomic<uint32_t> g_localId {0xffffffffU};
std::atomic<uint32_t> g_refused {0}, g_toggles {0};
std::atomic<uint32_t> g_guestQuick {0}, g_guestQuickRefused {0};
uint32_t g_frames = 0;
// The UI thread owns the preference file and sync retry timer.
std::string g_name;
std::atomic<uint64_t> g_session {0};
std::atomic<bool> g_localSeen {false};  // a local player has been in a game of this process
const D2RL::NetworkService* g_network = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
net::ChannelHandle g_channel = net::InvalidChannelHandle;
constexpr uint16_t SetGuestLock = 1, AckGuestLock = 2;
std::atomic<uint64_t> g_acknowledged {0};
uint64_t g_update = 0;
ULONGLONG g_retryAt = 0;
bool g_remote = false;
bool g_toggledBeforeName = false;

// The guests' session. A server without a local player gets no LocalPlayerReady: one session serves all its games (#4174).
auto HostSession() noexcept -> uint64_t {
	const uint64_t session = g_session.load();
	return session || g_localSeen.load() ? session : UINT64_MAX;
}

// Queued work older than this was discarded. The loader tells nobody, and only a local player's next game clears the lists.
constexpr uint64_t LostAfter = 10'000;

// At most one queued update per peer. Queue tokens are values because the SDK can discard scheduled work.
struct PendingUpdate {
	net::PeerHandle peer = net::InvalidPeerHandle;
	uint64_t value = 0;
	uint64_t queued = 0;
};
std::array<PendingUpdate, MaxGuests> g_pending {};
std::mutex g_pendingMutex;

// The game thread owns the authoritative guest state.
GuestLocks g_guests;
uint64_t g_guestSession = 0;

// Game thread only. The loader can drop queued work at shutdown. Never pass a
// pointer into a reusable slot, a command handle or borrowed packet bytes.
struct PendingTake {
	uintptr_t ticket;
	net::PeerHandle peer;
	uint32_t client, unit, owner;
	stash_affinity::GuestWithdrawal take;
	uint64_t queued = 0;
};
struct TakeQueue {
	std::array<PendingTake, MaxGuests> slots {};
	uintptr_t ticket = 0;

	template <class Schedule>
	constexpr auto Push(PendingTake job, Schedule schedule) noexcept -> bool {
		if (job.peer == net::InvalidPeerHandle || job.client == net::InvalidClientCommandClientId) return false;
		PendingTake* free = nullptr;
		for (auto& slot : slots) {
			const bool lost = job.queued - slot.queued > LostAfter;
			if (slot.ticket && slot.peer == job.peer && !lost) return false;
			if (!slot.ticket || lost) free = &slot;
		}
		if (!free) return false;
		job.ticket = ++ticket;
		*free = job;
		if (schedule(job.ticket)) return true;
		*free = {};
		return false;
	}

	constexpr auto Pop(uintptr_t token) noexcept -> PendingTake {
		for (auto& slot : slots) {
			if (slot.ticket == token) {
				const auto job = slot;
				slot = {};
				return job;
			}
		}
		return {};
	}

	constexpr void Forget(net::PeerHandle peer) noexcept {
		for (auto& slot : slots) {
			if (slot.peer == peer) slot = {};
		}
	}
};
TakeQueue g_takes;

static_assert([] {
	TakeQueue queue;
	const auto ok = [](uintptr_t) { return true; };
	const PendingTake a {.peer = 1, .client = 11}, b {.peer = 2, .client = 22};
	if (queue.Push({}, ok) || queue.Push(a, [](uintptr_t) { return false; }) || !queue.Push(a, ok)) return false;
	const auto old = queue.ticket;
	if (queue.Push(a, ok) || !queue.Push(b, ok)) return false;
	const auto other = queue.ticket;
	queue.Forget(a.peer);
	if (!queue.Push(a, ok) || queue.Pop(old).ticket || queue.Pop(other).client != b.client) return false;
	const auto previous = queue.ticket;
	queue.slots = {};
	return queue.Push(b, ok) && !queue.Pop(previous).ticket && queue.Pop(queue.ticket).client == b.client;
}());

// D2R's PlayerData starts with the character name (UTF-8, in 0x40 bytes).
auto NameOf(void* player) noexcept -> std::string {
	const auto* data = player != nullptr ? d2r::At<const char*>(player, d2r::rva::UnitData) : nullptr;
	if (data == nullptr) {
		return {};
	}
	char name[pd2::sethome::NameBytes] {};
	std::memcpy(name, data, sizeof(name) - 1);
	if (pd2::sethome::NameSize(name) != 0) return name;
	// Older padlock markers also accepted ASCII digits. Keep that exception local to the lock.
	const std::string legacy(name);
	if (legacy.size() >= 2 && legacy.size() <= 16 &&
	    legacy.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string::npos) {
		return legacy;
	}
	return {};
}

// <mod>/d2rloader/config/inventory-lock<suffix>.locked, beside our d2rloader/plugins folder: suffix -<name> is a
// character's lock, an empty one the last lock in use (what the padlock shows on entry, before the name is read)
auto SavePath(const std::string& suffix) noexcept -> std::wstring {
	HMODULE self = nullptr;
	wchar_t path[MAX_PATH];
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                        reinterpret_cast<LPCWSTR>(&SavePath), &self)) {
		return {};
	}
	const DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
	if (n == 0 || n >= MAX_PATH) {
		return {};
	}
	std::wstring file(path, n);
	for (int i = 0; i < 2; ++i) {  // drop core-ui.dll, then plugins
		const size_t slash = file.find_last_of(L"\\/");
		if (slash == std::wstring::npos) {
			return {};
		}
		file.resize(slash);
	}
	file += L"\\config";
	CreateDirectoryW(file.c_str(), nullptr);
	return file + L"\\inventory-lock" + pd2::sethome::NamePath(suffix).native() + L".locked";
}

void Mark(const std::wstring& file, bool locked) noexcept {
	if (file.empty()) {
		return;
	}
	if (!locked) {
		DeleteFileW(file.c_str());
		return;
	}
	const HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
	if (h != INVALID_HANDLE_VALUE) {
		CloseHandle(h);
	}
}

auto Marked(const std::wstring& file) noexcept -> bool {
	return !file.empty() && GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// An unreadable name keeps only the last lock.
void Save(const std::string& name, bool locked) noexcept {
	if (!name.empty()) {
		Mark(SavePath("-" + name), locked);
	}
	Mark(SavePath(""), locked);
}

sigscan::Entry* const Sigs[] = {&d2r::sig::FindUnit, &d2r::sig::ItemPage, &d2r::sig::UnitPackedXY, &d2r::sig::UnitClassOf,
                                &d2r::sig::ItemRecord, &d2r::sig::UnitDataFlag, &d2r::sig::UnitInventory, &d2r::sig::UnitStat, &d2r::sig::ItemIsType,
                                &d2r::sig::GameKey, &d2r::sig::GameById, &d2r::sig::ClientUnit,
                                &d2r::sig::ClientFindUnit, &d2r::sig::PlayerClient, &d2r::sig::SoundPacket};

// Every opcode Refuses reads: body slots, charm rows and the stash tabs' moves
constexpr uint8_t Opcodes[] = {0x14, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f, 0x21, 0x22, 0x45,
                               0x46, 0x51, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x5b, 0x5c, 0x60};

// charm family (itemtypes parents are walked); a non-charm in the charm rows stays movable (#2181)
auto IsCharm(Unit* item) noexcept -> bool {
	return item != nullptr && d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(item, d2r::rva::ItemTypeCharm) != 0;
}

// the top row of a stored inventory-grid item of the local player, -1 for anything else (a cursor, stash or cube item, none)
auto RowOf(void* game, uint32_t id) noexcept -> int {
	Unit* item = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(static_cast<Game*>(game), 4, id);
	if (item == nullptr || d2r::At<int32_t>(item, d2r::rva::UnitMode) != 0 ||
	    d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item) != 0) {
		return -1;
	}
	return static_cast<int>(d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitPackedXY)(item) >> 16);
}

auto UnitOf(void* game, uint32_t id) noexcept -> Unit* {
	return d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(static_cast<Game*>(game), 4, id);
}

// the item's code (the items record's +0x80) in data bank `flag`, 0 when it is not found
auto CodeOf(uint32_t flag, Unit* item) noexcept -> uint32_t {
	if (item == nullptr) {
		return 0;
	}
	const int32_t row = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitClassOf)(item, __FILE__, __LINE__);
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ItemRecord)(flag, row);
	return record == nullptr ? 0 : d2r::At<uint32_t>(record, 0x80);
}
auto CodeOf(void* game, Unit* item) noexcept -> uint32_t {
	return CodeOf(d2r::DataFlag(static_cast<Game*>(game)), item);
}

// 0x18: whether the item may stand at cell (x, y) of the open tab's page
auto PutOk(void* game, uint32_t id, uint32_t page, int32_t x, int32_t y) noexcept -> bool {
	return HomeCell(CodeOf(game, UnitOf(game, id)), stash_affinity::WantedBase(), page, x, y);
}

// 0x1f / 0x14: the cursor item (mode 4) goes to the message's cell (x, y); only it is needed, so a stored item this lookup
// cannot find (a shared page's) does not let the swap through
auto SwapOk(void* game, uint32_t a, uint32_t b, int32_t x, int32_t y, uint32_t page) noexcept -> bool {
	const auto held = [](Unit* u) noexcept { return u != nullptr && d2r::At<int32_t>(u, d2r::rva::UnitMode) == 4; };
	Unit* item = UnitOf(game, a);
	if (!held(item)) {
		item = UnitOf(game, b);
	}
	return !held(item) || HomeCell(CodeOf(game, item), stash_affinity::WantedBase(), page, x, y);
}

// 0x55: an item with no affinity home (or an unknown one) is refused; a homed one is routed by the watch from any cell
// #1772: a stored stash item (mode 0, page 4) whose stack holds more than one take gives (aff::WithdrawMax)
auto BigStashStack(void* game, uint32_t id, stash_affinity::GuestWithdrawal* take = nullptr) noexcept -> bool {
	Unit* item = UnitOf(game, id);
	if (item == nullptr || d2r::At<int32_t>(item, d2r::rva::UnitMode) != 0 ||
	    d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item) != 4) {
		return false;
	}
	const uint32_t code = CodeOf(game, item);
	if (!aff::Stacks(code) || aff::StackCap(code) <= aff::WithdrawMax) return false;
	const auto count = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, d2r::rva::StatQuantity, 0);
	if (take) {
		take->code = code;
		take->count = count;
	}
	return count > aff::WithdrawMax;
}

auto Homeless(void* game, uint32_t id) noexcept -> bool {
	const uint32_t code = CodeOf(game, UnitOf(game, id));
	return code == 0 || aff::HomeOf(code).category == aff::Category::None;
}

// #1756: the shared page of the player's page owner unit `owner`: MapsPage or BossingPage, 0 another page, UINT32_MAX not
// found. D2R keeps each shared page as a unit (state 186 sharedstash), listed on the player's inventory (+0 the inventory
// magic 0x1020304, 0x388ba0) at +0x68 in tab order: 0x385860 appends a node {owner id +0, remove-only +8, active +9, the
// RotW advanced stash +0xa (state 209 advancedstash, 0x52f8d0), next +0x10}; the 0x14, 0x45 and 0x55 handlers find the
// owner there (0x388e10). The SDK's shared tab number counts the normal tabs, so the advanced stash's node is skipped. No SDK
// call maps a unit to its tab (ItemInfo.sharedStashPage only names an item's). A misreading shows in the refusal log as a
// page that differs from the open tab while the tab stays put.
auto SharedPageOf(void* player, uint32_t owner) noexcept -> uint32_t {
	const auto* inventory =
		d2r::Engine<const uint8_t* (*)(void*, const char*, int) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr || d2r::At<uint32_t>(inventory, 0) != 0x1020304) {
		return UINT32_MAX;
	}
	uint32_t page = 0, nodes = 0;
	for (const auto* node = d2r::At<const uint8_t*>(inventory, 0x68); node != nullptr && nodes < 256;
	     node = d2r::At<const uint8_t*>(node, 0x10), ++nodes) {
		if (d2r::At<uint8_t>(node, 0x0a) != 0) {
			continue;  // the advanced stash is not a normal tab
		}
		if (d2r::At<uint32_t>(node, 0) == owner) {
			return page == aff::MapsPage || page == aff::BossingPage ? page : 0;
		}
		++page;
	}
	return UINT32_MAX;
}

// the item a refused message left pending on the client: the cursor item (+1; a 0x1f names it at +1 or +5), or 0x55's
auto PendingItem(void* game, const uint8_t* message) noexcept -> uint32_t {
	const uint32_t a = ReadU32(message + 1);
	if (message[0] != 0x1f) {
		return a;
	}
	Unit* item = UnitOf(game, a);
	return item != nullptr && d2r::At<int32_t>(item, d2r::rva::UnitMode) == 4 ? a : ReadU32(message + 5);
}

// The client's cell test (#1745). D2R's inventory widget asks two D2Common functions about the cursor item over a grid
// cell: 93847 0x38a250 (inventory, item, x, y, page, &under, &count, grid) -> 1 when the item's cells are free (the green
// tint; the click then sends 0x18, or 0x45 on a shared page), and 0x38a5d0 (inventory, item, x, y, page, &under, grid,
// cube) -> the one item under it to swap with (*under, null for none; the click's 0x1f or shared-page 0x14, the tint's
// swap highlight). Both 0 is the red tint, and the
// click (0x2c81d0, 0x2c6070) sends nothing. Callers: the widget's draw 0x2c3570 and click 0x2c81d0 / 0x2c6070, the pad's
// 0x1c48a0; 0x38a5d0 is also called by the shared placement helper 0x3877e0 (about 14 client and server callers); the hook only acts
// for grid 4, a cursor item, a Maps or Bossing tab open and a cell that is not the item's home, which a server move has passed SwapOk for.
// Native: no SDK service sees a cursor placement (ItemInteractionService skips cursor paths, the item policies cover
// custom pages only).
using FitsFn = int32_t (*)(void*, Unit*, int32_t, int32_t, uint32_t, Unit**, int32_t*, uint8_t) noexcept;
using SwapTargetFn = int32_t (*)(void*, Unit*, int32_t, int32_t, uint32_t, Unit**, uint8_t, int32_t) noexcept;
FitsFn g_fits = nullptr;
SwapTargetFn g_swapTarget = nullptr;
std::atomic<uint32_t> g_redCells {0};
constexpr uint8_t FitsEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x48, 0x83, 0xec, 0x60};
constexpr uint8_t SwapTargetEntry[] = {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55,
                                       0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xec, 0x78};

auto ClientRefuses(Unit* item, int32_t x, int32_t y, uint8_t grid) noexcept -> bool {
	const uint32_t page = stash_affinity::ViewPage();
	if (item == nullptr || grid != StashGrid || page == 0) {
		return false;
	}
	const uint8_t flag = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item);
	return CellRefused(grid, page, d2r::At<int32_t>(item, d2r::rva::UnitMode), CodeOf(flag, item), stash_affinity::WantedBase(), x, y);
}

auto OnFits(void* inventory, Unit* item, int32_t x, int32_t y, uint32_t page, Unit** under, int32_t* count, uint8_t grid) noexcept
	-> int32_t {
	const int32_t fits = g_fits(inventory, item, x, y, page, under, count, grid);
	if (fits != 0 && ClientRefuses(item, x, y, grid)) {
		++g_redCells;
		return 0;
	}
	return fits;
}

auto OnSwapTarget(void* inventory, Unit* item, int32_t x, int32_t y, uint32_t page, Unit** under, uint8_t grid,
                  int32_t cube) noexcept -> int32_t {
	const int32_t found = g_swapTarget(inventory, item, x, y, page, under, grid, cube);
	if (under != nullptr && *under != nullptr && ClientRefuses(item, x, y, grid)) {
		++g_redCells;
		*under = nullptr;
		return 0;
	}
	return found;
}

auto QuickMove(const uint8_t* message) noexcept -> bool { return message[0] == 0x54 || message[0] == 0x55; }

// "It's locked", to the player's own client alone (packet 0x2c; core-events' sound rows play it there, a TCP/IP guest's too). One
// packet for each refused move, as PD2 (0x10394d50 -> 0x1037f3b0 -> 0x1037f330): what already sounds is the sound engine's matter.
void SayLocked(Unit* player) noexcept {
	const int32_t line = LockedLine(d2r::At<int32_t>(player, d2r::rva::UnitClassId));
	void* client = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::PlayerClient)(player);
	if (line == 0 || client == nullptr) {
		return;
	}
	pd2::WithMessage(player, line, [&] {
		d2r::Engine<void (*)(Unit*, void*) noexcept>(d2r::sig::SoundPacket)(player, client);
	});
}

// true: the message is dropped (the old dispatch hook returned 0 for it, as a handled message)
auto Refuses(void* game, void* player, bool local, bool locked, const uint8_t* message, size_t size) noexcept -> bool {
	if (locked && (ChangesEquipment(message, size) ||
	               TouchesCharmRows(message, size, [game](uint32_t id) noexcept { return RowOf(game, id); },
	                                [game](uint32_t id) noexcept { return IsCharm(UnitOf(game, id)); }))) {
		++g_refused;
		SayLocked(static_cast<Unit*>(player));
		if (local && QuickMove(message)) {  // the client keeps its item pending until it is sent again (#1766)
			stash_affinity::Resend(ReadU32(message + 1));
		}
		return true;
	}
	const uint32_t view = stash_affinity::ViewPage();
	const uint32_t page = local && size > 0 ? MessagePage(message, size, view,
	                                                      [=](uint32_t owner) noexcept { return SharedPageOf(player, owner); })
	                                        : 0;
	if (page != 0 &&
	    (MisplacedOnTab(
	         message, size, page,
	         [=](uint32_t id, int32_t x, int32_t y) noexcept { return PutOk(game, id, page, x, y); },
	         [=](uint32_t a, uint32_t b, int32_t x, int32_t y) noexcept { return SwapOk(game, a, b, x, y, page); }) ||
	     QuickMoveOnTab(message, size, page, [=](uint32_t id) noexcept { return Homeless(game, id); }))) {
		++g_refused;
		const bool resent = stash_affinity::Resend(PendingItem(game, message));
		plog::Info("stash tabs: refused message 0x%02x, not the item's own cell (page %u, open tab %u)%s", message[0], page, view,
		           resent ? "; the item is sent again" : "; no resend queued");
		return true;
	}
	if (local && view != 0 && BigTake(message, size, [=](uint32_t owner) noexcept { return SharedPageOf(player, owner); },
	                    [game](uint32_t id) noexcept { return BigStashStack(game, id); })) {
		const bool queued = stash_affinity::TakeOut(ReadU32(message + 1));
		if (!queued) {
			plog::Warn("stash tabs: take message 0x46 of a stack past %d (open tab %u) not queued, left to D2R", aff::WithdrawMax,
			           view);
		}
		if (queued) {
			return true;
		}
	}
	if (local && size > 0 && TabStack(message, size, view)) {
		// consumed only once the plugin's stack is queued: the cursor item then stacks or stays on the cursor
		const bool queued = stash_affinity::StackOnto(ReadU32(message + 1), ReadU32(message + 5));
		if (!queued) {
			plog::Warn("stash tabs: stack message 0x21 onto page %u not queued, left to D2R", view);
		}
		if (queued) {
			return true;
		}
	}
	return false;
}

}  // namespace

auto HostGame() noexcept -> void* {
	return d2r::FindHostGame().game;
}

namespace {

static_assert([] {
	GuestLocks locks;
	if (locks.Set(1, 101, 3) != 3 || locks.Set(2, 102, 2) != 2 ||
		!locks.Contains(101) || locks.Contains(102) || locks.Contains(D2RL::InvalidPlayerHandle) ||
		locks.PeerFor(101) != 1 || locks.PeerFor(102) != 2 || locks.PeerFor(D2RL::InvalidPlayerHandle) != 0) {
		return false;
	}
	if (locks.Set(2, 102, 5) != 5 || locks.Set(1, 101, 4) != 4 ||
	    locks.Set(1, 101, 3) != 4 || locks.Contains(101) || !locks.Contains(102)) {
		return false;
	}
	locks.Remove(2);
	return locks.Set(3, 103, 7) == 7 && locks.PeerFor(102) == 0 && !locks.Contains(102) && locks.Contains(103);
}());

void RefreshGuestSession() noexcept {
	const uint64_t session = HostSession();
	if (g_guestSession != session) {
		g_guests = {};
		g_takes.slots = {};  // never reuse a dropped callback's ticket in a new game
		g_guestSession = session;
	}
}

namespace stock_impl {
void BindPeer(uint64_t peer, bool fresh) noexcept;
void HostMessage(uint64_t peer, uint16_t message, const void* data, uint32_t size) noexcept;
void ClientMessage(const void* data, uint32_t size) noexcept;
void Reset(uint64_t peer) noexcept;
bool Departed(D2RL::PlayerHandle player) noexcept;
}

void ApplyGuestState(const D2RL::PluginContext* context, void* token) noexcept {
	const auto peer = static_cast<net::PeerHandle>(reinterpret_cast<uintptr_t>(token));
	uint64_t update = 0;
	{
		const std::lock_guard lock(g_pendingMutex);
		for (auto& pending : g_pending) {
			if (pending.peer == peer) {
				update = pending.value;
				pending = {};
				break;
			}
		}
	}
	if (update == 0) {
		return;
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (g_network->getPeerPlayer(context, g_channel, peer, &player) != net::Result::Success ||
	    player == D2RL::InvalidPlayerHandle) {
		return;
	}
	RefreshGuestSession();
	g_guests.Prune([context, peer, player](net::PeerHandle candidate, D2RL::PlayerHandle saved) noexcept {
		if (candidate == peer) return saved == player; // already resolved above, including handle reuse
		if (saved == player) return false;             // the native player now belongs to this peer
		D2RL::PlayerHandle current = D2RL::InvalidPlayerHandle;
		const auto result = g_network->getPeerPlayer(context, g_channel, candidate, &current);
		if (result == net::Result::NotFound || result == net::Result::StaleHandle ||
		    (result == net::Result::Success && current != D2RL::InvalidPlayerHandle && current != saved)) return false;
		// #2191: a departed TCP/IP guest can keep resolving (or stay inconclusive) with no disconnect
		// event, filling all eight slots by the ninth join. Its saved player then has no unit.
		return !stock_impl::Departed(saved);
	});
	const bool fresh = !g_guests.Version(peer);
	const uint64_t applied = g_guests.Set(peer, player, update);
	if (applied != 0) {
		stock_impl::BindPeer(peer, fresh);
		g_network->sendToClient(context, g_channel, peer, AckGuestLock, &applied, sizeof(applied));
	}
}

void ForgetGuest(const D2RL::PluginContext*, void* token) noexcept {
	RefreshGuestSession();
	const auto peer = static_cast<net::PeerHandle>(reinterpret_cast<uintptr_t>(token));
	g_guests.Remove(peer);
	g_takes.Forget(peer);
}

auto LockUpdate(const void* data, uint32_t size) noexcept -> uint64_t {
	uint64_t update = 0;
	if (data != nullptr && size == sizeof(update)) {
		std::memcpy(&update, data, sizeof(update));
	}
	return update;
}

void OnHostMessage(const D2RL::PluginContext* context, net::ChannelHandle, net::PeerHandle peer, uint16_t message,
                   const void* data, uint32_t size, void*) noexcept {
	if (message != SetGuestLock) return stock_impl::HostMessage(peer, message, data, size);
	const uint64_t update = LockUpdate(data, size);
	if (peer == net::InvalidPeerHandle || message != SetGuestLock || update < 2) {
		return;
	}
	const std::lock_guard lock(g_pendingMutex);
	const uint64_t now = GetTickCount64();
	PendingUpdate* free = nullptr;
	for (auto& pending : g_pending) {
		const bool lost = now - pending.queued > LostAfter;
		if (pending.peer == peer) {
			if (!lost) {
				pending.value = std::max(pending.value, update);
				return;
			}
			free = &pending;
			break;
		}
		if ((pending.peer == net::InvalidPeerHandle || lost) && free == nullptr) {
			free = &pending;
		}
	}
	if (free != nullptr &&
	    g_threads->runOnGameThread(context, ApplyGuestState, reinterpret_cast<void*>(static_cast<uintptr_t>(peer))) ==
	        D2RL::Threads::Result::Success) {
		*free = {peer, update, now};
	}
}

void OnClientMessage(const D2RL::PluginContext*, net::ChannelHandle, uint16_t message, const void* data, uint32_t size,
                     void*) noexcept {
	if (message == stock::Offer) return stock_impl::ClientMessage(data, size);
	if (message != AckGuestLock) {
		return;
	}
	const uint64_t update = LockUpdate(data, size);
	uint64_t previous = g_acknowledged.load();
	while (update > previous && !g_acknowledged.compare_exchange_weak(previous, update)) {
	}
}

void OnConnection(const D2RL::PluginContext* context, const net::ConnectionEvent* event, void*) noexcept {
	if (event->state == net::ConnectionState::Disconnected) {
		stock_impl::Reset(event->peer);
		g_acknowledged.store(0);
		if (event->peer != net::InvalidPeerHandle) {
			g_threads->runOnGameThread(context, ForgetGuest, reinterpret_cast<void*>(static_cast<uintptr_t>(event->peer)));
		}
	}
}

void PublishPreference() noexcept {
	g_update = (g_update & ~uint64_t{1}) + 2 + g_locked.load();
	g_retryAt = 0;
}

void SyncLock() noexcept {
	if (!g_remote || g_localId.load() == D2RL::Lifecycle::InvalidUnitId) {
		return;
	}
	const auto now = GetTickCount64();
	if (now < g_retryAt) {
		return;
	}
	g_retryAt = now + 250;
	net::ChannelInfo info {.structSize = net::ChannelInfoSize};
	if (g_network->getChannelInfo(g_context, g_channel, &info) != net::Result::Success) {
		return;
	}
	if (info.connectionState == net::ConnectionState::Connected) {
		if (g_acknowledged.load() != g_update) {
			g_network->sendToHost(g_context, g_channel, SetGuestLock, &g_update, sizeof(g_update));
		}
	} else if (info.connectionState == net::ConnectionState::Disconnected ||
	           (info.connectionState == net::ConnectionState::Rejected &&
	            info.rejectionReason == net::RejectionReason::HostUnavailable)) {
		g_network->connectToHost(g_context, g_channel);
	}
}

void LoadPreference() noexcept {
	if (!g_name.empty() || g_localId.load() == D2RL::Lifecycle::InvalidUnitId) {
		return;
	}
	void* player = d2r::Engine<void* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(g_localId.load(), 0);
	g_name = NameOf(player);
	if (!g_name.empty()) {
		if (!g_toggledBeforeName) {
			g_locked.store(Marked(SavePath("-" + g_name)));
		}
		Save(g_name, g_locked.load());
		PublishPreference();
	}
}

// Loader 1.4.0 DispatchClientMessage copies the ID from the first dword of the sender's native
// client record. Match it in the current game's client list, never a player ID in the command bytes.
auto Sender(void* game, uint32_t id) noexcept -> void* {
	auto* client = d2r::At<uint8_t*>(game, d2r::rva::GameClients);
	if (id == net::InvalidClientCommandClientId) {
		// Preserve offline handling if the loader cannot supply an ID. The caller checks the local unit ID.
		return client != nullptr && d2r::At<uint8_t*>(client, d2r::rva::ClientNext) == nullptr
			? d2r::Engine<void* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(client, 0)
			: nullptr;
	}
	for (; client != nullptr; client = d2r::At<uint8_t*>(client, d2r::rva::ClientNext)) {
		if (d2r::At<uint32_t>(client, 0) == id) {
			return d2r::Engine<void* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(client, 0);
		}
	}
	return nullptr;
}

struct Origin {
	d2r::HostGame game;
	void* unit;
};

// The game and the player unit a command comes from (#4174). An id found in two games names nobody. Only the local client's
// commands can come without an id.
auto OriginOf(uint32_t client) noexcept -> Origin {
	if (client == net::InvalidClientCommandClientId) {
		const auto game = d2r::FindHostGame();
		return {game, game.game != nullptr ? Sender(game.game, client) : nullptr};
	}
	Origin found {};
	for (uint16_t id = 1; id <= 0x400; ++id) {
		const auto game = d2r::HostGameById(id);
		void* unit = game.game != nullptr ? Sender(game.game, client) : nullptr;
		if (unit == nullptr) continue;
		if (found.unit != nullptr) return {};
		found = {game, unit};
	}
	return found;
}

#include "binds/stock_channel.inl"

void RunTake(const D2RL::PluginContext* context, void* token) noexcept {
	RefreshGuestSession();
	const auto job = g_takes.Pop(reinterpret_cast<uintptr_t>(token));
	if (!job.ticket) return;
	void* sender = OriginOf(job.client).unit;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (sender && d2r::At<uint32_t>(sender, d2r::rva::UnitIdField) == job.unit &&
	    SharedPageOf(sender, job.owner) == job.take.page &&
	    g_network->getPeerPlayer(context, g_channel, job.peer, &player) == net::Result::Success &&
	    g_guests.PeerFor(player) == job.peer) {
		stash_affinity::WithdrawGuest(player, job.take);
	}
}

// A guest's own shared-page owner identifies the tab, even when the host has
// no stash open. Consume oversize takes even if the peer is not ready yet.
auto QueueTake(void* game, void* sender, const net::ClientCommandRequest& request) noexcept -> bool {
	GuestMove move {};
	if (!GuestTake(request.bytes, request.size, move)) return false;
	const auto page = SharedPageOf(sender, move.owner);
	stash_affinity::GuestWithdrawal take {.id = move.stored, .page = page, .hand = request.bytes[0] == 0x46};
	if (page == 0 || page == UINT32_MAX || !BigStashStack(game, move.stored, &take)) return false;
	// Clear pending state while the wrapper still has the authoritative sender.
	// This covers no link, duplicate requests, queue failure and callbacks that
	// must be abandoned after disconnect. Never resend through a stale peer.
	stash_affinity::RefreshGuest(request.player, take);
	if (move.swap) return true;  // no room on the occupied cursor for a split
	const auto peer = g_guests.PeerFor(request.player);
	g_takes.Push({0, peer, request.clientId, d2r::At<uint32_t>(sender, d2r::rva::UnitIdField), move.owner, take, GetTickCount64()},
	             [](uintptr_t ticket) noexcept {
		             return g_threads->runOnGameThread(g_context, RunTake, reinterpret_cast<void*>(ticket)) ==
		                    D2RL::Threads::Result::Success;
	             });
	return true;
}

auto GuestDrop(void* sender, const net::ClientCommandRequest& request) noexcept -> bool {
	const auto* bytes = request.bytes;
	if (!bytes) return false;
	if (request.size == 0x15 && bytes[0] == 0x21 && ReadU32(bytes + 0x0d) == StashGrid) {
		return stash_affinity::StackGuest(request.player, ReadU32(bytes + 1), ReadU32(bytes + 5), ReadU32(bytes + 0x11));
	}
	const bool swap = request.size == 0x15 && bytes[0] == 0x14;
	if (!swap && !(request.size == 0x0d && bytes[0] == 0x45)) return false;
	const auto page = SharedPageOf(sender, ReadU32(bytes + (swap ? 9 : 5)));
	return page != 0 && page != UINT32_MAX &&
	       stash_affinity::RefuseGuestPut(request.player, ReadU32(bytes + 1), page, ReadU32(bytes + (swap ? 0x11 : 9)));
}

auto RefuseDeposit(void* sender, const net::ClientCommandRequest& request) noexcept -> bool {
	const auto* bytes = request.bytes;
	if (!bytes || request.size != 0x1d || bytes[0] != 0x55) return false;
	const auto page = SharedPageOf(sender, ReadU32(bytes + 5));
	return page != UINT32_MAX && QuickMoveOnTab(bytes, request.size, page, [&](uint32_t id) noexcept {
		++g_guestQuick;
		const bool refused = stash_affinity::RefuseGuestDeposit(request.player, id, ReadU32(bytes + 0x0d), ReadU32(bytes + 9));
		if (refused) ++g_guestQuickRefused;
		return refused;
	});
}

// The item of a guest's quick-move the lock refused, sent again: 0x54's source grid and cell are +5 and +9, 0x55's +9 and +0x0d
void ResendGuestMove(const net::ClientCommandRequest& request) noexcept {
	const auto* bytes = request.bytes;
	const size_t grid = bytes[0] == 0x54 ? 5 : 9;
	if (request.size >= grid + 8) {
		stash_affinity::RefuseGuestDeposit(request.player, ReadU32(bytes + 1), ReadU32(bytes + grid + 4), ReadU32(bytes + grid));
	}
}

auto OnCommand(const D2RL::PluginContext*, const net::ClientCommandRequest* request, void*) noexcept
	-> net::ClientCommandOutcome {
	const auto [from, player] = OriginOf(request->clientId);
	void* game = from.game;
	if (player != nullptr) {
		const bool local = d2r::At<uint32_t>(player, d2r::rva::UnitIdField) == g_localId.load();
		RefreshGuestSession();
		const bool locked = local ? g_locked.load(std::memory_order_relaxed)
		                          : request->clientId != net::InvalidClientCommandClientId && g_guests.Contains(request->player);
		const bool refused = Refuses(game, player, local, locked, request->bytes, request->size);
		if (refused && !local && QuickMove(request->bytes)) {
			ResendGuestMove(*request);
		}
		if (refused ||
		    (!local && (RefuseDeposit(player, *request) || QueueTake(game, player, *request) || GuestDrop(player, *request)))) {
			return net::ClientCommandOutcome::Done;
		}
	}
	request->callNext(request);
	return net::ClientCommandOutcome::PassThrough;
}

auto OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept
	-> D2RL::SharedEvents::UiMessageAction {
	if (event == nullptr || event->target == nullptr || event->command == nullptr || event->text == nullptr ||
	    std::strcmp(event->target, "PanelManager") != 0 || std::strcmp(event->command, "OpenPanel") != 0 ||
	    std::strcmp(event->text, Command) != 0) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	const bool locked = !g_locked.load();
	g_locked.store(locked);
	g_toggledBeforeName = g_name.empty();
	Save(g_name, locked);
	PublishPreference();
	SyncLock();
	++g_toggles;
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

// UI thread: only the button that matches the lock is shown
void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	stock_impl::Tick();
	if (++g_frames % WatchFrames != 0) {
		return;
	}
	LoadPreference();
	SyncLock();
	// A guest shows a locked padlock only after the host confirms enforcement.
	const bool locked = g_remote ? (g_acknowledged.load() & 1) != 0 : g_locked.load();
	for (const char* name : Panels) {
		D2RL::Widgets::WidgetHandle panel {}, off {}, on {};
		if (g_widgets->findPanel(g_context, name, &panel) != D2RL::Widgets::Result::Success) {
			continue;
		}
		// controller layout (#1675): one button keeps the pad focus; only the locked art over it is shown or hidden
		if (g_widgets->findWidget(g_context, panel, LockedArt, &on) == D2RL::Widgets::Result::Success) {
			g_widgets->setWidgetVisible(g_context, on, locked);
		} else if (g_widgets->findWidget(g_context, panel, Unlocked, &off) == D2RL::Widgets::Result::Success &&
		           g_widgets->findWidget(g_context, panel, Locked, &on) == D2RL::Widgets::Result::Success) {
			g_widgets->setWidgetVisible(g_context, off, !locked);
			g_widgets->setWidgetVisible(g_context, on, locked);
			// a hidden button still takes the hover and hides the other's tooltip: disable it too
			g_widgets->setWidgetEnabled(g_context, off, !locked);
			g_widgets->setWidgetEnabled(g_context, on, locked);
		}
	}
}

void OnPlayerReady(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	g_localSeen.store(true);
	g_session.store(event->sessionGeneration);
	g_acknowledged.store(0);
	g_name.clear();
	g_toggledBeforeName = false;
	g_remote = g_channel != net::InvalidChannelHandle &&
	           g_threads->runOnGameThread(context, [](const D2RL::PluginContext*, void*) noexcept {}, nullptr) ==
	               D2RL::Threads::Result::Unavailable;
	g_localId.store(event->playerId);
	PublishPreference();
	LoadPreference();
	SyncLock();
}

void OnGameLeft(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	g_localId.store(D2RL::Lifecycle::InvalidUnitId);
	g_session.store(0);
	stock_impl::Reset();
	g_acknowledged.store(0);
	g_name.clear();
	g_remote = false;
	const std::lock_guard lock(g_pendingMutex);
	g_pending = {};
}

template <class Service>
auto Query(const Service*& service, bool (*has)(const Service*, uint32_t), uint32_t required) noexcept -> bool {
	if (g_context->QueryService(&service) != D2RL::ServiceQueryResult::Success || !has(service, required)) {
		service = nullptr;
	}
	return service != nullptr;
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	g_locked.store(Marked(SavePath("")));  // the padlock shows the last lock until this game's character is read
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::SharedEventService* events = nullptr;
	const D2RL::OverlayService* overlay = nullptr;
	const bool widgets = Query(g_widgets, D2RL::HasWidgetServiceField, D2RL::WidgetServiceRequiredSize);
	const bool life = Query(lifecycle, D2RL::HasLifecycleServiceField, D2RL::LifecycleServiceRequiredSize);
	const bool shared = Query(events, D2RL::HasSharedEventServiceField, D2RL::SharedEventServiceRequiredSize);
	const bool frames = Query(overlay, D2RL::HasOverlayServiceField, D2RL::OverlayServiceRequiredSize);
	if (!(widgets && life && shared && frames)) {
		std::snprintf(report, size, "FAILED (service missing: widget %d, lifecycle %d, event %d, overlay %d)", widgets, life,
		              shared, frames);
		return;
	}
	for (const sigscan::Entry* e : Sigs) {
		if (e->state != sigscan::State::Ok) {
			std::snprintf(report, size, "FAILED (signature %s %s)", e->name, sigscan::StateText(e->state));
			return;
		}
	}
	if (!Query(g_network, D2RL::HasNetworkServiceField, D2RL::NetworkServiceWrapClientCommandFieldEnd)) {
		std::snprintf(report, size, "FAILED (no client command wrappers)");
		return;
	}
	for (const uint8_t op : Opcodes) {
		const D2RL::Network::ClientCommandWrapperRegistration wrap {
			.structSize = D2RL::Network::ClientCommandWrapperRegistrationSize, .opcode = op, .callback = OnCommand};
		D2RL::Network::ClientCommandWrapperHandle handle = D2RL::Network::InvalidClientCommandWrapperHandle;
		if (g_network->wrapClientCommand(context, &wrap, &handle) != D2RL::Network::Result::Success) {
			std::snprintf(report, size, "FAILED (client command 0x%02x not wrapped)", op);
			return;
		}
	}
	// the red cell (#1745) is a nicety: without it the server filter above still refuses the drop
	const bool cells =
		sigscan::HookBySignature(context, "InventoryCellFits",
	                             "48 89 5c 24 18 55 56 57 41 54 41 56 48 83 ec 60 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 44 24 50 "
	                             "48 8b b4 24 c0 00 00 00 41 8b d9 48 8b bc 24 b8 00 00 00",
	                             0, FitsEntry, sizeof FitsEntry, OnFits, &g_fits) &&
		sigscan::HookBySignature(context, "InventorySwapTarget",
	                             "40 53 55 56 57 41 54 41 55 41 56 41 57 48 83 ec 78 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 44 24 60 "
	                             "48 8b 84 24 e8 00 00 00 45 8b e9 48 89 44 24 38",
	                             0, SwapTargetEntry, sizeof SwapTargetEntry, OnSwapTarget, &g_swapTarget);
	const D2RL::Lifecycle::GameplayEventListener ready {.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
	                                                    .kind = D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady,
	                                                    .callback = OnPlayerReady};
	const D2RL::Lifecycle::GameplayEventListener left {.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
	                                                   .kind = D2RL::Lifecycle::GameplayEventKind::GameLeft,
	                                                   .callback = OnGameLeft};
	const D2RL::SharedEvents::UiMessageListener listener {.structSize = D2RL::SharedEvents::UiMessageListenerSize,
	                                                      .callback = OnUiMessage};
	const D2RL::Overlay::CallbackRegistration frame {.structSize = D2RL::Overlay::CallbackRegistrationSize,
	                                                 .phase = D2RL::Overlay::Phase::AfterGameUi,
	                                                 .callback = OnFrame};
	D2RL::Lifecycle::ListenerHandle readyHandle = D2RL::Lifecycle::InvalidHandle;
	D2RL::Lifecycle::ListenerHandle leftHandle = D2RL::Lifecycle::InvalidHandle;
	D2RL::SharedEvents::ListenerHandle listenerHandle = D2RL::SharedEvents::InvalidHandle;
	D2RL::Overlay::CallbackHandle frameHandle = D2RL::Overlay::InvalidCallbackHandle;
	if (lifecycle->registerGameplayEventListener(context, &ready, &readyHandle) != D2RL::Lifecycle::Result::Success ||
	    lifecycle->registerGameplayEventListener(context, &left, &leftHandle) != D2RL::Lifecycle::Result::Success ||
	    events->registerUiMessageListener(context, &listener, &listenerHandle) != D2RL::SharedEvents::Result::Success ||
	    overlay->registerFrameCallback(context, &frame, &frameHandle) != D2RL::Overlay::Result::Success) {
		std::snprintf(report, size, "FAILED (a listener was refused; the hook passes everything while unlocked)");
		return;
	}
	// In the verified 1.4.0 core, the wrapper and getPeerPlayer intern handles by plugin,
	// game generation and native unit ID. The public SDK does not promise cross-API equality.
	// Keep guest sync off on unverified D2RCore builds.
	const net::ChannelRegistration channel {.structSize = net::ChannelRegistrationSize,
	                                        .localChannelId = 2,
	                                        .compatibilityToken = 0x504432524c4f4301ULL,
	                                        .hostMessage = OnHostMessage,
	                                        .clientMessage = OnClientMessage,
	                                        .connectionState = OnConnection};
	const bool guests = d2r::BoundCoreStamp() == image_gate::CacheCoreStamp &&
	                    Query(g_threads, D2RL::HasThreadServiceField, D2RL::ThreadServiceRequiredSize) &&
	                    g_network->registerChannel(context, &channel, &g_channel) == net::Result::Success;
	Query(stock_impl::inventoryService, D2RL::HasInventoryServiceField, D2RL::InventoryServiceRequiredSize);
	if (guests && d2r::sig::InventoryFirstItem.state == sigscan::State::Ok &&
	    d2r::sig::InventoryNextItem.state == sigscan::State::Ok && stock_impl::inventoryService &&
	    Query(stock_impl::itemService, D2RL::HasItemServiceField, D2RL::ItemServiceDetailsFieldEnd) &&
	    stock_impl::itemService->getItemDetails) {
		const net::ClientCommandWrapperRegistration wrap {
		    .structSize = net::ClientCommandWrapperRegistrationSize, .opcode = 0x63, .callback = stock_impl::Command};
		net::ClientCommandWrapperHandle handle {};
		stock_impl::enabled = g_network->wrapClientCommand(context, &wrap, &handle) == net::Result::Success;
	}
	std::snprintf(report, size, "the inventory padlock locks the player's and the mercenary's body slots and the charm rows 5-8%s%s",
	              cells ? "" : " (Maps and Bossing red cells are off)", guests ? "" : " (TCP/IP guest sync is off)");
}

void CancelStock() noexcept { stock_impl::Interrupt(); }

bool GuestStock(D2RL::PlayerHandle player, void* slot, uint32_t wanted) noexcept {
	if (!g_remote) return false;
	stock_impl::Begin(player, slot, wanted);
	return true;
}

auto IsLocked() noexcept -> bool {
	return g_locked.load();
}

namespace {

// Readable and no charm. An item that cannot be read may be one.
auto KnownOther(Unit* item) noexcept -> bool {
	return item != nullptr && d2r::sig::ItemIsType.state == sigscan::State::Ok && !IsCharm(item);
}

auto HostItem(uint32_t id) noexcept -> Unit* {
	void* game = d2r::sig::FindUnit.state == sigscan::State::Ok ? HostGame() : nullptr;
	return game != nullptr ? UnitOf(game, id) : nullptr;
}

// A guest's item, whose game the caller cannot name: no charm in any game that has an item with this id
auto KnownOtherInAnyGame(uint32_t id) noexcept -> bool {
	bool known = false;
	for (uint16_t gameId = 1; d2r::sig::FindUnit.state == sigscan::State::Ok && gameId <= 0x400; ++gameId) {
		void* game = d2r::HostGameById(gameId).game;
		Unit* item = game != nullptr ? UnitOf(game, id) : nullptr;
		if (item == nullptr) continue;
		if (!KnownOther(item)) return false;
		known = true;
	}
	return known;
}

}  // namespace

auto Holds(void* unit, int32_t row) noexcept -> bool {
	return row >= d2r::CharmFirstRow && IsLocked() && !KnownOther(static_cast<Unit*>(unit));
}

auto HoldsHostItem(uint32_t id, int32_t row) noexcept -> bool {
	return row >= d2r::CharmFirstRow && IsLocked() && !KnownOther(HostItem(id));
}

auto GuestMoveAllowed(D2RL::PlayerHandle player, uint32_t id, int32_t row) noexcept -> bool {
	RefreshGuestSession();
	return row < d2r::CharmFirstRow || (g_guests.PeerFor(player) && !g_guests.Contains(player)) || KnownOtherInAnyGame(id);
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "inventory lock: %s, %u toggles, %u moves refused, %u red cell tests, guest reserved 0x55 %u seen, %u refused",
	              g_locked.load() ? "locked" : "unlocked", g_toggles.load(), g_refused.load(), g_redCells.load(),
	              g_guestQuick.load(), g_guestQuickRefused.load());
}

}  // namespace inventory_lock

namespace {

parts::PartReg g_part(70, "lock", false, inventory_lock::Install);  // PD2's Lock Inventory: the padlock locks the player's and the mercenary's body slots (#1578)
parts::CountersReg g_counters(40, inventory_lock::Counters);

}  // namespace
