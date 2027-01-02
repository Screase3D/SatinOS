#include "krypto.h"

#include <cstring>
#include <dpapi.h>

bool zufall(void *z, size_t n) { return BCryptGenRandom(nullptr, static_cast<PUCHAR>(z), ULONG(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0; }

static Wert32 streuen(const uint8_t *schluessel, const std::vector<uint8_t> &d)
{
    Wert32 z{};
    BCRYPT_ALG_HANDLE a = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    const bool ok = !BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, schluessel ? BCRYPT_ALG_HANDLE_HMAC_FLAG : 0) &&
                    !BCryptCreateHash(a, &h, nullptr, 0, const_cast<PUCHAR>(schluessel), schluessel ? 32 : 0, 0) &&
                    !BCryptHashData(h, const_cast<PUCHAR>(d.data()), ULONG(d.size()), 0) && !BCryptFinishHash(h, z.data(), 32, 0);
    if (h) BCryptDestroyHash(h);
    if (a) BCryptCloseAlgorithmProvider(a, 0);
    if (!ok) abort(); // ohne das darf nichts weiterlaufen
    return z;
}

Wert32 sha256(const std::vector<uint8_t> &d) { return streuen(nullptr, d); }

Wert32 hmac(const Wert32 &k, const std::string &was, const void *d, size_t n)
{
    std::vector<uint8_t> a(was.begin(), was.end());
    a.insert(a.end(), static_cast<const uint8_t *>(d), static_cast<const uint8_t *>(d) + n);
    return streuen(k.data(), a);
}

Ecdh::Ecdh()
{
    uint8_t b[sizeof(BCRYPT_ECCKEY_BLOB) + 64];
    ULONG n = 0;
    gut = !BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDH_P256_ALGORITHM, nullptr, 0) && !BCryptGenerateKeyPair(alg, &k, 256, 0) && !BCryptFinalizeKeyPair(k, 0) &&
          !BCryptExportKey(k, nullptr, BCRYPT_ECCPUBLIC_BLOB, b, sizeof b, &n, 0) && n == sizeof b;
    ich[0] = 4;
    memcpy(&ich[1], b + sizeof(BCRYPT_ECCKEY_BLOB), 64);
}

Ecdh::~Ecdh()
{
    if (k) BCryptDestroyKey(k);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
}

bool Ecdh::gemeinsam(const uint8_t andere[65], Wert32 &z)
{
    uint8_t b[sizeof(BCRYPT_ECCKEY_BLOB) + 64];
    const BCRYPT_ECCKEY_BLOB kopf = { BCRYPT_ECDH_PUBLIC_P256_MAGIC, 32 };
    memcpy(b, &kopf, sizeof kopf);
    memcpy(b + sizeof kopf, andere + 1, 64);
    BCRYPT_KEY_HANDLE p = nullptr;
    BCRYPT_SECRET_HANDLE s = nullptr;
    wchar_t art[] = BCRYPT_SHA256_ALGORITHM;
    BCryptBuffer puffer = { sizeof art, KDF_HASH_ALGORITHM, art };
    BCryptBufferDesc liste = { BCRYPTBUFFER_VERSION, 1, &puffer };
    ULONG n = 0;
    const bool ok = gut && andere[0] == 4 && !BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &p, b, sizeof b, 0) && // prüft, ob der Punkt auf der Kurve liegt
                    !BCryptSecretAgreement(k, p, &s, 0) && !BCryptDeriveKey(s, BCRYPT_KDF_HASH, &liste, z.data(), 32, &n, 0) && n == 32;
    if (s) BCryptDestroySecret(s);
    if (p) BCryptDestroyKey(p);
    return ok;
}

Gcm::~Gcm()
{
    if (k) BCryptDestroyKey(k);
}

bool Gcm::start(const Wert32 &s)
{
    static const BCRYPT_ALG_HANDLE alg = [] {
        BCRYPT_ALG_HANDLE a = nullptr;
        if (BCryptOpenAlgorithmProvider(&a, BCRYPT_AES_ALGORITHM, nullptr, 0)) return BCRYPT_ALG_HANDLE(nullptr);
        BCryptSetProperty(a, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(BCRYPT_CHAIN_MODE_GCM)), sizeof BCRYPT_CHAIN_MODE_GCM, 0);
        return a;
    }();
    nr = 0;
    return alg && !BCryptGenerateSymmetricKey(alg, &k, nullptr, 0, const_cast<PUCHAR>(s.data()), 32, 0);
}

bool Gcm::tun(bool zu, const uint8_t *dazu, size_t dn, const uint8_t *d, size_t n, uint8_t *pruef, uint8_t *ziel)
{
    uint8_t iv[12] = {};
    for (int i = 0; i < 8; i++) iv[i] = uint8_t(nr >> i * 8);
    nr++;
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO m;
    BCRYPT_INIT_AUTH_MODE_INFO(m);
    m.pbNonce = iv;
    m.cbNonce = 12;
    m.pbAuthData = const_cast<PUCHAR>(dazu);
    m.cbAuthData = ULONG(dn);
    m.pbTag = pruef;
    m.cbTag = 16;
    ULONG r = 0;
    const NTSTATUS e = zu ? BCryptEncrypt(k, const_cast<PUCHAR>(d), ULONG(n), &m, nullptr, 0, ziel, ULONG(n), &r, 0)
                          : BCryptDecrypt(k, const_cast<PUCHAR>(d), ULONG(n), &m, nullptr, 0, ziel, ULONG(n), &r, 0);
    return !e && r == n;
}

bool Gcm::zu(const uint8_t *dazu, size_t dn, const uint8_t *d, size_t n, uint8_t *ziel, uint8_t pruef[16]) { return tun(true, dazu, dn, d, n, pruef, ziel); }
bool Gcm::auf(const uint8_t *dazu, size_t dn, const uint8_t *d, size_t n, const uint8_t pruef[16], uint8_t *ziel) { return tun(false, dazu, dn, d, n, const_cast<uint8_t *>(pruef), ziel); }

static std::vector<uint8_t> dpapi(const std::vector<uint8_t> &d, bool zu)
{
    DATA_BLOB ein = { DWORD(d.size()), const_cast<BYTE *>(d.data()) }, aus = {};
    const BOOL ok = zu ? CryptProtectData(&ein, L"SatinOS", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &aus)
                       : CryptUnprotectData(&ein, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &aus);
    if (!ok) return {};
    std::vector<uint8_t> z(aus.pbData, aus.pbData + aus.cbData);
    SecureZeroMemory(aus.pbData, aus.cbData);
    LocalFree(aus.pbData);
    return z;
}
std::vector<uint8_t> schuetzen(const std::vector<uint8_t> &d) { return dpapi(d, true); }
std::vector<uint8_t> entschuetzen(const std::vector<uint8_t> &d) { return dpapi(d, false); }
