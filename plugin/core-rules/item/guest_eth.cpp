// Purgatory (#3303). MirrorOpBase only reaches the host process. The guest already
// receives its equipment from D2R, including the ethereal flag, on the UI thread.
#include "shared.h"
#include "guest_eth.h"
#include "host_game.h"

namespace {
namespace eth = pd2::guesteth;
namespace life = D2RL::Lifecycle;
const D2RL::InventoryService* inventory = nullptr;
eth::Session session;

void Refresh(const D2RL::PluginContext* context, void* ticket) noexcept {
	if (!session.Active(reinterpret_cast<uintptr_t>(ticket))) return;
	// Read settled equipment even on late joins and swaps with no durability change.
	if (session.Due(GetTickCount64())) {
		const auto slot = d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)();
		auto* local = d2r::Engine<Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(slot);
		// Only RotW has the extended stats. DataTableService::getTable is game-thread only.
		if (local && d2r::api.unitDataFlag(local) == static_cast<uint32_t>(D2RL::DataTables::Bank::Rotw)) {
			const int32_t count = eth::Read(context, *inventory);
			if (count >= 0 && count != Stat(local, StatEquippedEth)) {
				// As in MirrorOpBase, the SDK has no setter for the client tooltip's op base.
				d2r::Engine<void (*)(Unit*, uint32_t, int32_t, uint32_t) noexcept>(d2r::sig::SetUnitStat)(
					local, StatEquippedEth, count, 0);
			}
		}
	}
	g_threads->runOnUiThread(context, Refresh, ticket);
}

void SessionChanged(const D2RL::PluginContext* context, const life::GameplayEvent* event, void*) noexcept {
	session.Reset(event->kind == life::GameplayEventKind::LocalPlayerReady && !d2r::FindHostGame().game);
	if (session.guest) Refresh(context, reinterpret_cast<void*>(session.generation));
}

bool Install(const D2RL::PluginContext* context) noexcept {
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (!g_threads || context->QueryService(&inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(inventory, D2RL::InventoryServiceRequiredSize) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) return false;
	for (auto* sig : {&d2r::sig::GameKey, &d2r::sig::GameById, &d2r::sig::ClientPlayer, &d2r::sig::LocalPlayerSlot,
	                  &d2r::sig::UnitDataFlag, &d2r::sig::UnitStat, &d2r::sig::SetUnitStat})
		if (sig->state != sigscan::State::Ok) return false;
	for (auto kind : {life::GameplayEventKind::GameLeft, life::GameplayEventKind::LocalPlayerReady}) {
		const life::GameplayEventListener listener {.structSize = life::GameplayEventListenerSize,
		                                            .kind = kind, .callback = SessionChanged};
		life::ListenerHandle handle = life::InvalidHandle;
		if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != life::Result::Success) return false;
	}
	return true;
}
}  // namespace

static void InstallGuestEth(const D2RL::PluginContext* context, pd2r::ItemReport& report) noexcept {
	report(Install(context), "guest ethereal tooltip", " unavailable");
}
PD2R_ITEM_RULE(InstallGuestEth, 250)
