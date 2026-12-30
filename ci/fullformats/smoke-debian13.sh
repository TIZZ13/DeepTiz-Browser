#!/bin/bash
# Evidence only on disposable standard GitHub runner. Exact candidate bytes; no host/user PC installation, no sandbox bypass.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; WORK="$(realpath -e "$1")"; OUT="$WORK/out"; E="$WORK/evidence/debian13"; ROOT="$WORK/debian13-root"; mkdir -p "$E" "$ROOT"
DEB=DeepTiz-Browser-1.2.12-linux-amd64.deb; APPIMAGE=DeepTiz-Browser-1.2.12-linux-x64.AppImage
[[ -f "$OUT/$DEB" && -x "$OUT/$APPIMAGE" ]]
sudo apt-get install -y --no-install-recommends debootstrap debian-archive-keyring bubblewrap ffmpeg gnupg
# Ubuntu 24.04's old keyring may predate Debian 13. Import only official
# published Debian 13 primary key fingerprints (ftp-master.debian.org/keys.html).
GNUPGHOME="$WORK/debian13-keys";export GNUPGHOME;mkdir -m 700 "$GNUPGHOME"
key(){ local file="$1" fpr="$2";curl -fsSL --retry 2 --max-time 30 "https://ftp-master.debian.org/keys/$file" -o "$GNUPGHOME/$file";local actual;actual=$(gpg --batch --with-colons --show-keys "$GNUPGHOME/$file" | awk -F: '$1=="fpr"&&!seen++{print $10}');[[ "$actual" == "$fpr" ]];gpg --batch --import "$GNUPGHOME/$file"; }
key archive-key-13.asc 04B54C3CDCA79751B16BC6B5225629DF75B188BD
key archive-key-13-security.asc 5E04A1E3223A19A20706E20F9904613D4CCE68C6
key release-13.asc 41587F7DB8C774BCCF131416762F67A0B2C39DE4
gpg --batch --list-keys --with-fingerprint > "$E/official-key-fingerprints.txt"
gpg --batch --export > "$WORK/debian13-keyring.gpg";chmod 644 "$WORK/debian13-keyring.gpg"
# Only exact signed official Debian release package archive. No foreign repositories.
sudo debootstrap --arch=amd64 --variant=minbase --force-check-gpg --keyring="$WORK/debian13-keyring.gpg" --include=ca-certificates trixie "$ROOT" https://deb.debian.org/debian |tee "$E/bootstrap.log"
sudo install -d "$ROOT/qa-packages" "$ROOT/qa-tests" "$ROOT/qa-media"
# Avoid services starting in throwaway rootfs. Rootfs only, not host policy.
printf '%s\n' '#!/bin/sh' 'exit 101' | sudo tee "$ROOT/usr/sbin/policy-rc.d" >/dev/null
sudo chmod 755 "$ROOT/usr/sbin/policy-rc.d"
sudo bwrap --unshare-pid --die-with-parent --new-session --clearenv --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin --setenv DEBIAN_FRONTEND noninteractive --bind "$ROOT" / --proc /proc --dev /dev --perms 01777 --tmpfs /dev/shm --perms 01777 --tmpfs /tmp --perms 01777 --dir /tmp/.X11-unix --tmpfs /run --ro-bind /etc/resolv.conf /etc/resolv.conf --ro-bind "$OUT" /qa-packages --chdir / /bin/bash -euc '
 cat /etc/os-release
 test "$(stat -c %a /tmp)" = 1777
 apt-get -o APT::Update::Error-Mode=any update
 apt-get install -y /qa-packages/DeepTiz-Browser-1.2.12-linux-amd64.deb
 dpkg-query -W -f="\${Package}\t\${Version}\n" deeptiz-browser libc6
 v=$(dpkg -V deeptiz-browser); test -z "$v" || { printf "%s\n" "$v"; exit 19; }
 echo "PASS dpkg package file verification clean"
 for f in /opt/deeptiz-browser/usr/bin/deeptiz-browser /opt/deeptiz-browser/usr/libexec/QtWebEngineProcess;do
   ldd "$f" > /tmp/ldd;cat /tmp/ldd; ! grep -q "not found" /tmp/ldd
   grep "libQt6WebEngineCore.so.6" /tmp/ldd
 done
 # Test tooling installed only after package/dependency check, not before.
 apt-get install -y --no-install-recommends xvfb xauth xdotool nodejs openssl
 useradd --uid 1000 --create-home --shell /bin/bash qa
 test "$(id -u qa)" = 1000
 ' |tee "$E/apt-install-and-clean-dependencies.log"
# Synthetic HTML/media fixture only, no copyrighted media or external web data.
mkdir -p "$WORK/debian-test-media"
ffmpeg -v error -f lavfi -i testsrc2=size=128x72:rate=20 -f lavfi -i sine=frequency=440:sample_rate=48000 -t 2 -c:v libvpx-vp9 -b:v 100k -c:a libopus -y "$WORK/debian-test-media/pattern-vp9-opus.webm"
ffmpeg -v error -f lavfi -i testsrc2=size=128x72:rate=20 -f lavfi -i sine=frequency=440:sample_rate=48000 -t 2 -c:v libx264 -pix_fmt yuv420p -profile:v baseline -c:a aac -y "$WORK/debian-test-media/pattern-h264-aac.mp4"
ffmpeg -v error -f lavfi -i sine=frequency=440:sample_rate=48000 -t 2 -c:a aac -y "$WORK/debian-test-media/tone-aac.m4a"
# Actual regular-user isolated namespace, no upstream browser session/network.
# AppImage extraction fallback is tested without /dev/fuse; never set --no-sandbox.
status=0
sudo bwrap --unshare-pid --unshare-net --die-with-parent --new-session --clearenv --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin --setenv HOME /home/qa --setenv USER qa --setenv LOGNAME qa --bind "$ROOT" / --proc /proc --dev /dev --perms 01777 --tmpfs /dev/shm --perms 01777 --tmpfs /tmp --perms 01777 --dir /tmp/.X11-unix --tmpfs /run --ro-bind "$OUT" /qa-packages --ro-bind "$HERE" /qa-tests --ro-bind "$WORK/debian-test-media" /qa-media --chdir /home/qa /usr/bin/setpriv --reuid 1000 --regid 1000 --init-groups /bin/bash /qa-tests/debian-native-ui.sh |tee "$E/native-ui.log" || status=$?
# An additional, separate synthetic ordinary-user root with network access;
# the earlier offline profile/media tests remain in their isolated network.
sudo bwrap --unshare-pid --die-with-parent --new-session --clearenv --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin --setenv HOME /home/qa --setenv USER qa --setenv LOGNAME qa --bind "$ROOT" / --proc /proc --dev /dev --perms 01777 --tmpfs /dev/shm --perms 01777 --tmpfs /tmp --perms 01777 --dir /tmp/.X11-unix --tmpfs /run --ro-bind /etc/resolv.conf /etc/resolv.conf --ro-bind "$OUT" /qa-packages --ro-bind "$HERE" /qa-tests --chdir /home/qa /usr/bin/setpriv --reuid 1000 --regid 1000 --init-groups /bin/bash /qa-tests/debian-public-tls.sh |tee "$E/public-tls.log" || status=1
# Save only own synthetic logs & screenshots, not packages or profile data.
sudo find "$ROOT/home/qa/evidence" -maxdepth 1 -type f -exec cp {} "$E/" \;
sudo chown -R "$(id -u):$(id -g)" "$E"
exit "$status"
