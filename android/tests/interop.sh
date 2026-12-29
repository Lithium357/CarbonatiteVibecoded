#!/usr/bin/env bash
# Run at repo root after building the Qt protocol library on Linux.
set -euo pipefail
dir=${1:-build}
bc=${BC_JAR:-android/out/bcprov-jdk18on-1.83.jar}
echo "82cf3a2af766c3bc874f6d36b9f20a8b99a8f09762dc776e8a227a45d8daaafb  $bc" | sha256sum -c -
g++ -std=c++20 -fPIC -I. android/tests/desktop.cpp "$dir/libprotocol.a" \
    $(pkg-config --cflags --libs Qt6Network openssl) -o "$dir/desktop-peer"
java -m jdk.compiler/com.sun.tools.javac.Main -encoding UTF-8 -cp "$bc" -d "$dir" \
    android/src/org/carbonatite/chat/{Crypto,Session,Media}.java android/tests/{Interop,SecurityChecks}.java
java -cp "$dir:$bc" org.carbonatite.chat.SecurityChecks
java -cp "$dir:$bc" org.carbonatite.chat.Interop "$dir/desktop-peer"
