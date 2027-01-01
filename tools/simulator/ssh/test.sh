#!/bin/bash
# Startet einen sshd (und dropbear, falls da) nur für den Test und danach das Terminal dagegen. Braucht root und legt den
# Benutzer satintest an, den es am Ende wieder löscht. Also nur in einem Container benutzen.
set -u
D=$(mktemp -d); P=$((20000 + RANDOM % 20000)); PW=$(head -c 12 /dev/urandom | base64 | tr -dc a-zA-Z0-9)
useradd -m -s /bin/bash satintest || exit 1
echo "satintest:$PW" | chpasswd
mkdir -p /run/sshd ~satintest/.ssh; chown -R satintest ~satintest; chmod 700 ~satintest/.ssh
ssh-keygen -q -t ecdsa -N "" -f $D/ecdsa; ssh-keygen -q -t rsa -N "" -f $D/rsa; ssh-keygen -q -t ed25519 -N "" -f $D/ed
/usr/sbin/sshd -D -e -p $P -f /dev/null -o HostKey=$D/ecdsa -o HostKey=$D/rsa -o HostKey=$D/ed -o PasswordAuthentication=yes -o StrictModes=no 2> $D/log & SSHD=$!
Z=0; DB=
if command -v dropbear > /dev/null; then
    Z=$((P + 1)); dropbearkey -t ecdsa -f $D/db > /dev/null 2>&1; dropbear -F -r $D/db -p 127.0.0.1:$Z 2> /dev/null & DB=$!
fi
sleep 1
export ABDRUECKE="$(for k in ecdsa rsa ed; do ssh-keygen -lf $D/$k.pub; done)"
"$1" $P $Z satintest "$PW" ~satintest/.ssh/authorized_keys; R=$?
kill $SSHD $DB; wait 2> /dev/null; pkill -u satintest; sleep .3; userdel -r satintest 2> /dev/null; rm -rf "$D"
exit $R
