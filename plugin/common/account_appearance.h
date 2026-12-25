// core-rules: account appearance ownership (#3536), the looks, title and badge of the verified account grant (#3602,
// account_grant.h). Character choices stay in the player store; ownership only decides whether a stored choice may show
// or be equipped now, so losing it never rewrites a choice.
#pragma once

#include "account_grant.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <shared_mutex>
#include <string_view>

namespace pd2::appearance {

constexpr std::string_view GenesisFootsteps = "genesis_footsteps";
constexpr std::string_view ArchangelsWake = "archangels_wake";
constexpr std::string_view AngelicFootprints = "angelic_footprints";
constexpr std::string_view AngelicWings = "angelic_wings";
// The looks this build can show. Other well-formed ids in a grant are ignored.
constexpr std::string_view Looks[] = {GenesisFootsteps, AngelicFootprints, AngelicWings, ArchangelsWake};
using Account = resurrected::Grant;
using resurrected::MaxIdSize, resurrected::Permanent, resurrected::ValidId;

namespace detail {
using resurrected::Json, resurrected::Seen;
}  // namespace detail

// What a title id reads as before a name in chat; empty for an id this build does not know.
constexpr auto TitleText(std::string_view id) noexcept -> std::string_view {
	return id == "genesis_founder" ? "[Genesis Founder] " : std::string_view();
}

// The account this process reads (#3536, #3540). Readers copy the small snapshot under a shared lock and use their
// copy, so a publication never changes an account a reader holds. No allocation or I/O happens under the lock.
// Revision counts publications, so a cached choice can be read again when rights change.
inline std::atomic<uint64_t> Revision {0};
namespace detail {
struct Snapshot {
	std::shared_mutex lock;
	Account account;
	bool loaded = false;  // false until the launch grant is read: owns nothing
};
inline auto Shared() noexcept -> Snapshot& {
	static Snapshot snapshot;
	return snapshot;
}
}  // namespace detail
inline void Publish(const Account& account) noexcept {
	auto& shared = detail::Shared();
	{
		std::unique_lock lock(shared.lock);
		shared.account = account;
		shared.loaded = true;
	}
	Revision.fetch_add(1);
}
inline void Unpublish() noexcept {  // back to "not read yet"
	auto& shared = detail::Shared();
	{
		std::unique_lock lock(shared.lock);
		shared.account = {};
		shared.loaded = false;
	}
	Revision.fetch_add(1);
}
// false (and out owns nothing) until a snapshot is published
inline auto Read(Account& out) noexcept -> bool {
	auto& shared = detail::Shared();
	std::shared_lock lock(shared.lock);
	out = shared.account;
	return shared.loaded;
}
// Network callbacks must leave the line plain rather than wait for the account refresh.
inline auto TryRead(Account& out) noexcept -> bool {
	auto& shared = detail::Shared();
	std::shared_lock lock(shared.lock, std::try_to_lock);
	if (!lock || !shared.loaded) return false;
	out = shared.account;
	return true;
}
inline auto Owns(std::string_view look, int64_t now) noexcept -> bool {
	Account account;
	return Read(account) && account.Owns(look, now);
}

}  // namespace pd2::appearance
