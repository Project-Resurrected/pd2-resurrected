// The device half of the account grant check (#3602): Windows CNG, the current user's persisted key. Never creates one.
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <ncrypt.h>

#include "account_grant.h"

namespace resurrected {

auto ProveDevice(const DeviceKey& pub, const wchar_t* keyName) noexcept -> bool {
	uint8_t challenge[32], signature[64];
	if (BCryptGenRandom(nullptr, challenge, sizeof(challenge), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return false;

	NCRYPT_PROV_HANDLE provider = 0;
	NCRYPT_KEY_HANDLE held = 0;
	DWORD size = 0;
	const bool signedNow =
	    NCryptOpenStorageProvider(&provider, MS_KEY_STORAGE_PROVIDER, 0) == ERROR_SUCCESS &&
	    NCryptOpenKey(provider, &held, keyName, 0, NCRYPT_SILENT_FLAG) == ERROR_SUCCESS &&
	    NCryptSignHash(held, nullptr, challenge, sizeof(challenge), signature, sizeof(signature), &size,
	                   NCRYPT_SILENT_FLAG) == ERROR_SUCCESS &&
	    size == sizeof(signature);
	if (held) NCryptFreeObject(held);
	if (provider) NCryptFreeObject(provider);
	if (!signedNow) return false;

	struct {
		BCRYPT_ECCKEY_BLOB header {BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32};
		DeviceKey point;
	} blob;
	blob.point = pub;
	BCRYPT_KEY_HANDLE key = nullptr;
	const bool holds =
	    BCryptImportKeyPair(BCRYPT_ECDSA_P256_ALG_HANDLE, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key,
	                        reinterpret_cast<uint8_t*>(&blob), sizeof(blob), 0) == 0 &&
	    BCryptVerifySignature(key, nullptr, challenge, sizeof(challenge), signature, sizeof(signature), 0) == 0;
	if (key) BCryptDestroyKey(key);
	return holds;
}

}  // namespace resurrected
