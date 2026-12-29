#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
BT=${BT:-"$ANDROID_HOME/build-tools/35.0.0"}
platform=${PLATFORM:-"$ANDROID_HOME/platforms/android-35/android.jar"}
bc=${BC_JAR:-out/bcprov-jdk18on-1.83.jar}
work=$(mktemp -d "$PWD/out/device.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
"$BT/aapt2" link -I "$platform" --manifest tests/AndroidManifest.xml -o "$work/test.apk"
"$BT/aapt2" compile --dir res -o "$work/res.zip"
"$BT/aapt2" link -I "$platform" --manifest AndroidManifest.xml --java "$work" -o "$work/base.apk" "$work/res.zip"
java -m jdk.compiler/com.sun.tools.javac.Main -encoding UTF-8 -source 8 -target 8 \
    -bootclasspath "$platform:$BT/core-lambda-stubs.jar" -cp "$bc" -d "$work" \
    src/org/carbonatite/chat/*.java tests/{DeviceTest,SecurityChecks}.java "$work"/org/carbonatite/chat/R.java
java -cp "$BT/lib/d8.jar" com.android.tools.r8.D8 --min-api 28 --lib "$platform" \
    --classpath "$work" --output "$work" "$work"/org/carbonatite/chat/{DeviceTest,SecurityChecks}*.class
zip -qj "$work/test.apk" "$work/classes.dex"
"$BT/apksigner" sign --ks out/test.p12 --ks-pass pass:android "$work/test.apk"
adb install -r out/Carbonatite.apk
adb install -r "$work/test.apk"
adb shell am instrument -w org.carbonatite.check/org.carbonatite.chat.DeviceTest | tee "$work/check"
if ! grep -q CB1_DEVICE_PASS "$work/check"; then
    adb shell dumpsys window | grep -E "mCurrentFocus|mFocusedApp" || true
    exit 1
fi
