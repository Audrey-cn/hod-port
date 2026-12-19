#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
sdk="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
ndk="${ANDROID_NDK_HOME:-$sdk/ndk/28.2.13676358}"
host_os="$(uname -s | tr '[:upper:]' '[:lower:]')"
prebuilt="${NDK_PREBUILT:-$host_os-x86_64}"
bin="${BIN:-$ndk/toolchains/llvm/prebuilt/$prebuilt/bin}"
bt="$sdk/build-tools/36.0.0"
jar="$sdk/platforms/android-35/android.jar"
p="$PWD/private"
mkdir -p "$p/lib/arm64-v8a" "$p/classes"
extra=()
source_file=app/Game.java
if [[ "${1:-}" = campaign ]];then
    python3 -B campaign/device.py > "$p/campaign.inc"
    extra+=(-DHOD_CAMPAIGN)
fi
if [[ "${1:-}" = tour ]];then
    bash encounter/duel.sh > "$p/duels.log"
    python3 -B encounter/tour.py > "$p/tour.inc"
    extra+=(-DHOD_TOUR -DHOD_TRIAL)
fi
if [[ "${1:-}" = trial ]];then extra+=(-DHOD_TRIAL);fi
if [[ "${1:-}" = survey ]];then extra+=(-DHOD_SURVEY);fi
if [[ "${1:-}" = trace90 || "${1:-}" = trace ]];then
    if [[ "$1" = trace90 ]];then
        source_file="$p/Game.java"
        sed 's/p.preferredDisplayModeId=mode60;p.preferredRefreshRate=60;/if(mode90!=0)targetHz=90;p.preferredDisplayModeId=targetHz==90?mode90:mode60;p.preferredRefreshRate=targetHz;/' app/Game.java > "$source_file"
    fi
    tape=route/clear.rle
    if [[ "${2:-}" == hard ]]; then
        tape=route/hard_clear.rle
        extra+=(-DHOD_HARD)
    fi
    python3 -B route/input.py "$tape" > "$p/input.inc"
    extra+=(-DHOD_REPLAY -DHOD_COMPARE)
fi
"$bin/aarch64-linux-android28-clang++" ${extra[@]+"${extra[@]}"} -std=c++20 -ffp-contract=off -O3 -Wall -Wextra -Werror -fvisibility=hidden -shared -fPIC -static-libstdc++ -Wl,-z,max-page-size=16384 -Wl,--no-undefined -Wl,--gc-sections -s app/native.cpp lan/room.cpp topology/topology.cpp topology/floors.cpp base/stage.cpp actors/ambient.cpp boss/boss.cpp -lGLESv3 -llog -landroid -o "$p/lib/arm64-v8a/libhod19.so"
javac --release 8 -classpath "$jar" -d "$p/classes" "$source_file"
"$bt/d8" --release --min-api 28 --lib "$jar" --output "$p" "$p"/classes/dev/audrey/hod/native19/*.class
"$bt/aapt2" link -I "$jar" --manifest app/AndroidManifest.xml -A "$p/assets" -0 png -0 ogg -0 wav -o "$p/base.apk"
cd "$p"
zip -q -0 base.apk classes.dex lib/arm64-v8a/libhod19.so
"$bt/zipalign" -P 16 -f 4 base.apk aligned.apk
signing="${HOD_SIGNING_DIR:-$p}"
if [[ -n "${HOD_SIGNING_DIR:-}" ]];then
    test -f "$signing/native.jks" && test -f "$signing/key.pass" || exit 1
elif [[ ! -e native.jks ]];then
    openssl rand -hex 32 > key.pass
    keytool -genkeypair -storetype PKCS12 -keystore native.jks -alias local -keyalg RSA -keysize 3072 -validity 3650 -storepass:file key.pass -dname "CN=Local Native Test"
fi
"$bt/apksigner" sign --ks "$signing/native.jks" --ks-pass "file:$signing/key.pass" --out native19.apk aligned.apk
"$bt/apksigner" verify native19.apk
"$bt/zipalign" -c -P 16 4 native19.apk
if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 native19.apk
else
    sha256sum native19.apk
fi
