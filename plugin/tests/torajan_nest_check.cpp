#include "torajan_nest.h"

int main() {
	using namespace D2RL::Lifecycle;
	TorajanNests nests;
	const auto listener = nests.Listener();
	if (listener.kind != GameplayEventKind::GameLeft || !listener.callback) return 1;
	const GameplayEvent left {.structSize = sizeof(GameplayEvent), .kind = GameplayEventKind::GameLeft};
	int game = 0;
	for (const int first : {100, 101}) {
		auto& count = nests.Count(&game, 42, 99);
		count = 34;  // TorajanBossNest Param1
		if (nests.Count(&game, 43, 100) != 0) return 2;
		if (++nests.Count(&game, 42, 100) != 35 || nests.Count(&game, 42, 100) != 35) return 3;
		listener.callback(nullptr, &left, listener.userData);
		if (nests.Count(&game, 42, first) != 0) return 4;
	}
	return 0;
}
