// Host self-check of core-rules/alpha/challenge_credit.h (#3508): guest credit over the sockets channel.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target challenge_credit_check
#include "alpha/challenge_credit.h"

#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

int main() {
	using namespace pd2::alpha::credit;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	const Token alice {1}, bob {2};
	constexpr uint64_t AlicePeer = 11, BobPeer = 12, AliceRejoin = 13;
	Host host;
	host.Reset(0xfeed);
	const auto sent = [&](uint64_t now) {
		std::vector<std::pair<uint64_t, Credit>> out;
		host.Due(now, [&](uint64_t peer, const Credit& credit) { out.push_back({peer, credit}); });
		return out;
	};

	check("no hello, no credit (a guest without the feature or on Standard)", !host.Earn(AlicePeer, "kill:910", 1));
	host.Bind(AlicePeer, alice);
	host.Bind(BobPeer, bob);
	check("a guest in the level is credited", host.Earn(AlicePeer, "kill:910", 1) && host.Earn(AlicePeer, "kill:544@hell", 1));
	auto first = sent(0);
	check("both credits go to their guest only", first.size() == 2 && first[0].first == AlicePeer && first[1].first == AlicePeer &&
	                                                 first[0].second.seq == 1 && first[1].second.seq == 2 &&
	                                                 std::strcmp(first[1].second.key, "kill:544@hell") == 0 && Valid(first[0].second));
	check("nothing is resent before the interval", sent(Host::ResendMs - 1).empty());

	Guest guest;
	// Out of order: seq 2 arrives first.
	check("out-of-order delivery records each", guest.Take(first[1].second) && guest.Take(first[0].second));
	check("a duplicate records nothing", !guest.Take(first[0].second) && !guest.Take(first[1].second));

	// Seq 1's acknowledgement is lost; seq 2's arrives.
	host.Acked(AlicePeer, {0xfeed, 2, 0});
	auto again = sent(Host::ResendMs);
	check("a lost acknowledgement is resent", again.size() == 1 && again[0].second.seq == 1);
	check("the resend records nothing twice", !guest.Take(again[0].second));
	host.Acked(BobPeer, {0xfeed, 1, 0});
	check("another guest cannot acknowledge it", host.Unacknowledged() == 1);
	host.Acked(AlicePeer, {0xbeef, 1, 0});
	check("an acknowledgement of another game is ignored", host.Unacknowledged() == 1);
	host.Acked(AlicePeer, {0xfeed, 1, 0});
	check("acknowledged, never sent again", host.Unacknowledged() == 0 && sent(10 * Host::ResendMs).empty());

	// Rejoin: Alice drops before acknowledging seq 3, then joins the same game on a new peer.
	host.Earn(AlicePeer, "kill:910", 1);
	auto third = sent(20 * Host::ResendMs);
	check("third credit sent", third.size() == 1 && third[0].second.seq == 3 && guest.Take(third[0].second));
	host.Forget(AlicePeer);
	check("a disconnected guest is not credited and not sent to", !host.Earn(AlicePeer, "kill:910", 1) &&
	                                                                  sent(30 * Host::ResendMs).empty());
	host.Bind(AliceRejoin, alice);
	auto rejoin = sent(30 * Host::ResendMs);
	check("a rejoin receives the credit it missed at once", rejoin.size() == 1 && rejoin[0].first == AliceRejoin &&
	                                                           rejoin[0].second.seq == 3);
	check("which it had recorded before it dropped: nothing twice", !guest.Take(rejoin[0].second));
	host.Acked(AliceRejoin, {0xfeed, 3, 0});
	check("a rejoined guest is credited on its new peer", host.Earn(AliceRejoin, "kill:910", 1) &&
	                                                         sent(40 * Host::ResendMs)[0].second.seq == 4);
	host.Acked(AliceRejoin, {0xfeed, 4, 0});

	// #3723: the loader does not name the guest that left, so no Forget comes before the next rejoin.
	constexpr uint64_t AliceAgain = 14;
	host.Earn(AliceRejoin, "kill:910", 1);
	check("credit 5 goes to the peer that left", sent(50 * Host::ResendMs)[0].first == AliceRejoin);
	host.Bind(AliceAgain, alice);
	auto moved = sent(50 * Host::ResendMs);
	check("an unannounced rejoin gets the missed credit at once, on the new peer only",
	      moved.size() == 1 && moved[0].first == AliceAgain && moved[0].second.seq == 5);
	check("and is credited there, the old peer is not", !host.Earn(AliceRejoin, "kill:910", 1) && host.Earn(AliceAgain, "kill:910", 1));
	host.Acked(AliceRejoin, {0xfeed, 5, 0});
	check("the old peer cannot acknowledge", host.Unacknowledged() == 2);
	host.Earn(BobPeer, "kill:910", 1);
	auto both = sent(60 * Host::ResendMs);
	check("another guest keeps its own credit", both.size() == 3 && both[2].first == BobPeer && both[2].second.seq == 1);

	host.Reset(0xcafe);
	check("a new hosted game starts empty", host.Unacknowledged() == 0 && !host.Earn(AliceRejoin, "kill:910", 1));
	Credit other {0xcafe, 1, 1, {}, {}};
	std::memcpy(other.key, "kill:910", sizeof("kill:910"));
	check("seq 1 of another game is new", guest.Take(other));

	Credit bad = other;
	std::memcpy(bad.key, "level", sizeof("level"));
	bool refused = !Valid(bad);
	std::memcpy(bad.key, "kill:1", sizeof("kill:1"));
	refused = refused && !Valid(bad);
	bad = other;
	bad.mode = 0;
	refused = refused && !Valid(bad);
	bad = other;
	std::memset(bad.key, 'k', KeySize);
	refused = refused && !Valid(bad);
	bad = other;
	bad.seq = 0;
	check("only registry kill keys, a mode and a terminated key are valid", refused && !Valid(bad) && Valid(other));

	// #3509: a guest soloist's Uber clear rides the same delivery, once.
	host.Reset(0xc1ea);
	Guest clears;
	host.Bind(AlicePeer, alice);
	bool allValid = true, allOnce = true;
	for (const auto* key : pd2::alpha::ClearKeys) {
		const bool earned = host.Earn(AlicePeer, key, 2);
		const auto out = sent(100 * Host::ResendMs);
		allValid = allValid && earned && out.size() == 1 && Valid(out[0].second) && std::strcmp(out[0].second.key, key) == 0;
		allOnce = allOnce && clears.Take(out[0].second) && !clears.Take(out[0].second);
		host.Acked(AlicePeer, {0xc1ea, out[0].second.seq, 0});
	}
	check("all five clear keys are valid credits", allValid);
	check("each clear records once, its resend nothing", allOnce && host.Unacknowledged() == 0);
	Credit near = other;
	std::memcpy(near.key, "clear:baal", sizeof("clear:baal"));
	check("an unknown clear key is refused", !Valid(near));

	std::printf("%s\n", fail ? "FAILED" : "ALL PASS");
	return fail ? 1 : 0;
}
