#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
BT=${BT:-"$ANDROID_HOME/build-tools/35.0.0"}
platform=${PLATFORM:-"$ANDROID_HOME/platforms/android-35/android.jar"}
mkdir -p out
bc=${BC_JAR:-out/bcprov-jdk18on-1.83.jar}
if [[ ! -f "$bc" ]]; then
    curl -fsSL --retry 3 https://repo.maven.apache.org/maven2/org/bouncycastle/bcprov-jdk18on/1.83/bcprov-jdk18on-1.83.jar -o "$bc"
fi
echo "82cf3a2af766c3bc874f6d36b9f20a8b99a8f09762dc776e8a227a45d8daaafb  $bc" | sha256sum -c -
work=$(mktemp -d "$PWD/out/build.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir "$work"/{classes,assets,dex,gen}
java -cp "$bc" org.bouncycastle.LICENSE > "$work/assets/BouncyCastle.txt"
"$BT/aapt2" compile --dir res -o "$work/res.zip"
"$BT/aapt2" link -I "$platform" --manifest AndroidManifest.xml -A "$work/assets" \
    --java "$work/gen" -o "$work/base.apk" "$work/res.zip"
java -m jdk.compiler/com.sun.tools.javac.Main -encoding UTF-8 -source 8 -target 8 \
    -bootclasspath "$platform:$BT/core-lambda-stubs.jar" -cp "$bc" -d "$work/classes" \
    src/org/carbonatite/chat/*.java "$work"/gen/org/carbonatite/chat/*.java
(cd "$work/classes" && zip -qr "$work/app.jar" .)
zip -q "$bc" --copy 'org/bouncycastle/*.class' --out "$work/bc.jar"
java -Xmx1800m -cp "$BT/lib/d8.jar" com.android.tools.r8.R8 --release --min-api 28 \
    --lib "$platform" --pg-conf rules.pro --output "$work/dex" "$work/app.jar" "$work/bc.jar"
# Normalize DEX metadata before signing so identical inputs and keys can reproduce the APK.
export TZ=UTC
touch -t 200001010000 "$work"/dex/classes*.dex
zip -Xqj "$work/base.apk" "$work"/dex/classes*.dex
"$BT/zipalign" -f 4 "$work/base.apk" "$work/aligned.apk"
if [[ ! -f out/test.p12 ]]; then
    keytool -genkeypair -keystore out/test.p12 -storepass android -keypass android \
        -alias androiddebugkey -keyalg RSA -keysize 3072 -validity 10000 -dname "CN=Carbonatite Test"
fi
"$BT/apksigner" sign --ks out/test.p12 --ks-pass pass:android --out out/Carbonatite.apk "$work/aligned.apk"
"$BT/apksigner" verify --verbose --print-certs out/Carbonatite.apk
sha256sum out/Carbonatite.apk
