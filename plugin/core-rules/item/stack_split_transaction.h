// Adapted from Stack Manager's TransferAmount and SplitPort::Publish.
// The SDK exchange owns rollback for a fresh cell. ExistingItemTransaction has
// no quantity credit, so a merge checks both writes and refunds only a known miss.
#pragma once
#include <cstdint>

namespace pd2::directsplit {
enum class Result { Rejected, Committed, RefreshFailed, IntegrityFailure };

struct Request {
	uint32_t id, code;
	int32_t quantity;
	uint32_t target;  // zero for an empty cell
};

template <class Port>
Result TransferOne(const Request& request, Port& port) noexcept {
	const int32_t before = request.quantity;
	if (before < 2 || before > 511 || !request.id || request.id == request.target ||
	    !port.Held(request.id, request.code, before)) return Result::Rejected;
	const int32_t after = before - 1;
	int32_t expected = 1;
	if (!request.target) {
		if (!port.ExchangeOne()) return Result::Rejected;
	} else {
		const int32_t count = port.TargetCount();
		if (count < 1 || count >= 511 || count >= port.Limit()) return Result::Rejected;
		expected = count + 1;
		port.SetHeld(after);
		if (!port.Held(request.id, request.code, after)) {
			return port.Held(request.id, request.code, before) ? Result::Rejected : Result::IntegrityFailure;
		}
		port.SetTarget(expected);
		const int32_t observed = port.TargetCount();
		if (observed != expected) {
			if (observed != count || !port.Held(request.id, request.code, after)) return Result::IntegrityFailure;
			port.SetHeld(before);
			return port.Held(request.id, request.code, before) ? Result::Rejected : Result::IntegrityFailure;
		}
	}
	// Never refund a committed placement. Native placement can clear the client
	// cursor even though the server still holds the same unit. Publish it last.
	if (!port.Held(request.id, request.code, after)) return Result::IntegrityFailure;
	const bool visible = port.SetHeld(after);
	if (port.TargetCount() != expected) return Result::IntegrityFailure;
	return visible ? Result::Committed : Result::RefreshFailed;
}
}  // namespace pd2::directsplit
