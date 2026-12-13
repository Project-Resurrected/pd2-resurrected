#include "cosmetic_portal.h"

using namespace pd2::portal;

static_assert(Variant(-1, 3) == 0 && Variant(0, 3) == 0 && Variant(1, 3) == 0);
static_assert(Variant(2, 2) == 0 && Variant(2, 3) == 2);
static_assert(Variant(3, 3) == 0 && Variant(255, 3) == 0 && Variant(258, 3) == 0);
static_assert(Next(0, 0, true) == 0 && Next(1, 0, false) == 1);
static_assert(Next(0, Angelic, false) == Angelic && Next(1, Angelic, false) == Angelic);
static_assert(Next(Angelic, 0, false) == 0 && Next(Angelic, 0, true) == 1);

int main() {
	for (int choice = -1; choice <= 256; ++choice) {
		const int index = Variant(choice, VariantCount);
		if (index < 0 || index >= VariantCount) return 1;
	}
	return 0;
}
