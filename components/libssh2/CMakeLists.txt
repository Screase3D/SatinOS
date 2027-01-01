# libssh2 1.11.1 mit eigener libssh2_config.h und einer Korrektur in src/mbedtls.c (mit "SatinOS" gekennzeichnet). Weggelassen: SFTP, SCP, Agent und die anderen Krypto-Anbindungen.
# mbedtls.c und blowfish.c werden von crypto.c und bcrypt_pbkdf.c eingebunden.
idf_component_register(SRCS "src/bcrypt_pbkdf.c" "src/chacha.c" "src/channel.c" "src/cipher-chachapoly.c" "src/comp.c" "src/crypt.c"
                            "src/crypto.c" "src/global.c" "src/hostkey.c" "src/keepalive.c" "src/kex.c" "src/knownhost.c" "src/mac.c"
                            "src/misc.c" "src/packet.c" "src/pem.c" "src/poly1305.c" "src/publickey.c" "src/session.c" "src/transport.c"
                            "src/userauth.c" "src/userauth_kbd_packet.c" "src/version.c"
                       INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "src" PRIV_REQUIRES mbedtls lwip vfs)
target_compile_definitions(${COMPONENT_LIB} PRIVATE HAVE_CONFIG_H)
target_compile_options(${COMPONENT_LIB} PRIVATE -w)
