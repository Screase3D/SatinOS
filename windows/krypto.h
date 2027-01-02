// Die wenigen Bausteine für die Kopplung und die verschlüsselte Verbindung, alle aus Windows selbst (CNG)
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <windows.h>
#include <bcrypt.h>

using Wert32 = std::array<uint8_t, 32>;

bool zufall(void *ziel, size_t n);
Wert32 sha256(const std::vector<uint8_t> &d);
Wert32 hmac(const Wert32 &schluessel, const std::string &was, const void *d, size_t n);

class Ecdh { // P-256
public:
    Ecdh();
    ~Ecdh();
    std::array<uint8_t, 65> ich{}; // unkomprimiert, 04 | X | Y
    bool gut = false;
    bool gemeinsam(const uint8_t andere[65], Wert32 &ziel); // SHA-256 über den gemeinsamen Wert
private:
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE k = nullptr;
};

class Gcm { // AES-256, der Zähler ist zugleich die Einmalzahl
public:
    ~Gcm();
    bool start(const Wert32 &schluessel);
    bool zu(const uint8_t *dazu, size_t dn, const uint8_t *d, size_t n, uint8_t *ziel, uint8_t pruef[16]);
    bool auf(const uint8_t *dazu, size_t dn, const uint8_t *d, size_t n, const uint8_t pruef[16], uint8_t *ziel);
private:
    bool tun(bool zu, const uint8_t *dazu, size_t dn, const uint8_t *d, size_t n, uint8_t *pruef, uint8_t *ziel);
    BCRYPT_KEY_HANDLE k = nullptr;
    uint64_t nr = 0;
};

// Für den gemerkten Schlüssel: nur lesbar, solange dieser Nutzer angemeldet ist
std::vector<uint8_t> schuetzen(const std::vector<uint8_t> &d);
std::vector<uint8_t> entschuetzen(const std::vector<uint8_t> &d);
