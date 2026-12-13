// Host self-check of common/room_send.h (#2139): a split Blade Fury fragment goes to each in-game watcher once.
#include "room_send.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

struct FakeRoom {
	uint8_t bytes[0x78] = {};
	void Set(void** clients, uint64_t count) {
		std::memcpy(bytes + pd2::room_send::RoomClients, &clients, sizeof(clients));
		std::memcpy(bytes + pd2::room_send::RoomClientCount, &count, sizeof(count));
	}
};

struct FakeClient {
	int32_t pad = 0;
	int32_t state = pd2::room_send::ClientInGame;
};

}  // namespace

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	std::vector<void*> got;
	const auto send = [&](void* client) { got.push_back(client); };

	check("no room sends nothing", pd2::room_send::ToWatchers(nullptr, send) == 0 && got.empty());

	FakeRoom room;
	room.Set(nullptr, 3);
	check("no client list sends nothing", pd2::room_send::ToWatchers(room.bytes, send) == 0 && got.empty());

	FakeClient host, guest, joining;
	joining.state = 3;
	void* clients[] = {&host, nullptr, &joining, &guest};
	room.Set(clients, 4);
	const int sent = pd2::room_send::ToWatchers(room.bytes, send);
	check("each in-game watcher once, owner included", sent == 2 && got.size() == 2 && got[0] == &host && got[1] == &guest);

	got.clear();
	room.Set(clients, 0);
	check("a room nobody watches sends nothing", pd2::room_send::ToWatchers(room.bytes, send) == 0 && got.empty());
	return fail;
}
