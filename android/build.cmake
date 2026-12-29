cmake_minimum_required(VERSION 3.25)
# Linux Android builds. Run from the repository root.
set(out "${CMAKE_CURRENT_LIST_DIR}/out")
set(sdk "$ENV{ANDROID_HOME}")
set(ndk "${sdk}/ndk/26.1.10909125")
if(NOT EXISTS "${ndk}/build/cmake/android.toolchain.cmake")
  message(FATAL_ERROR "Install NDK 26.1.10909125 under ANDROID_HOME")
endif()
file(MAKE_DIRECTORY "${out}")
function(fetch url hash destination)
  get_filename_component(name "${url}" NAME)
  set(archive "${out}/${name}")
  if(NOT EXISTS "${archive}")
    file(DOWNLOAD "${url}" "${archive}" TLS_VERIFY ON EXPECTED_HASH SHA256=${hash})
  endif()
  file(SHA256 "${archive}" actual)
  if(NOT actual STREQUAL hash)
    message(FATAL_ERROR "Digest mismatch for ${name}")
  endif()
  file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${out}/${destination}")
endfunction()
function(run)
  execute_process(COMMAND ${ARGV} COMMAND_ERROR_IS_FATAL ANY)
endfunction()

set(qt https://download.qt.io/online/qtsdkrepository)
fetch("${qt}/linux_x64/desktop/qt6_683/qt6_683/qt.qt6.683.linux_gcc_64/6.8.3-0-202503201345qtbase-Linux-RHEL_8_10-GCC-Linux-RHEL_8_10-X86_64.7z"
      d8fe882cae71284a7ca906b70b42840376882fe96f22fce1ba5a7a70ceeec799 6.8.3/gcc_64)
fetch("${qt}/linux_x64/desktop/qt6_683/qt6_683/qt.qt6.683.linux_gcc_64/6.8.3-0-202503201345icu-linux-Rhel8.6-x86_64.7z"
      a2543496e1280c6fa348e0791def5026d5bde9e5749d9fc2244866ab0bee8aed 6.8.3/gcc_64/lib)
fetch("${qt}/all_os/android/qt6_683/qt6_683_x86_64/qt.qt6.683.android_x86_64/6.8.3-0-202503201334qtbase-Linux-RHEL_8_10-Clang-Android-Android_ANY-X86_64.7z"
      15daf309da20896f59f66dd8e3eff6d94c678609081de0aa3ac5342dfa94a64c 6.8.3/android_x86_64)
fetch(https://github.com/openssl/openssl/releases/download/openssl-3.5.4/openssl-3.5.4.tar.gz
      967311f84955316969bdb1d8d4b983718ef42338639c621ec4c34fddef355e99 .)
set(ENV{ANDROID_NDK_ROOT} "${ndk}")
set(ENV{PATH} "${ndk}/toolchains/llvm/prebuilt/linux-x86_64/bin:$ENV{PATH}")
fetch("${qt}/all_os/android/qt6_683/qt6_683_arm64_v8a/qt.qt6.683.android_arm64_v8a/6.8.3-0-202503201334qtbase-MacOS-MacOS_13-Clang-Android-Android_ANY-ARM64.7z"
      83b195dc06e8543011c7a0abe4442789027bf110ba37d28dc2574d3401e537c1 6.8.3/android_arm64_v8a)
set(host "${out}/6.8.3/gcc_64")
set(ENV{LD_LIBRARY_PATH} "${host}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(abi x86_64 arm64-v8a)
  set(tests OFF)
  if(abi STREQUAL "x86_64")
    set(tests OFF ON)
    set(arch x86_64)
    set(target "${out}/6.8.3/android_x86_64")
  else()
    set(arch arm64)
    set(target "${out}/6.8.3/android_arm64_v8a")
  endif()
  set(crypto "${out}/crypto-${abi}")
  set(source "${out}/openssl-3.5.4")
  if(NOT EXISTS "${crypto}/lib/libcrypto.a")
    file(MAKE_DIRECTORY "${crypto}/build")
    execute_process(COMMAND perl "${source}/Configure" android-${arch} -D__ANDROID_API__=28
                    no-shared no-tests no-module no-apps --libdir=lib "--prefix=${crypto}"
                    WORKING_DIRECTORY "${crypto}/build" COMMAND_ERROR_IS_FATAL ANY)
    run(make -C "${crypto}/build" -j4 build_libs)
    run(make -C "${crypto}/build" install_dev)
  endif()
  foreach(test IN LISTS tests)
    set(build "${out}/build-${abi}-${test}")
    run(cmake -S . -B "${build}" -G Ninja -DCMAKE_BUILD_TYPE=Release
        "-DCMAKE_TOOLCHAIN_FILE=${target}/lib/cmake/Qt6/qt.toolchain.cmake"
        "-DQT_HOST_PATH=${host}" "-DANDROID_SDK_ROOT=${sdk}" "-DANDROID_NDK_ROOT=${ndk}"
        -DANDROID_ABI=${abi} -DQT_ANDROID_DEPLOYMENT_TYPE=DEBUG -DANDROID_PLATFORM=android-28
        "-DOPENSSL_INCLUDE_DIR=${crypto}/include" "-DOPENSSL_CRYPTO_LIBRARY=${crypto}/lib/libcrypto.a"
        "-DCB1_DEVICE_TEST=${test}")
    run(cmake --build "${build}" --parallel 4 --target Carbonatite_make_apk)
    set(apk "${build}/android-build/Carbonatite.apk")
    run("${sdk}/build-tools/35.0.0/apksigner" verify --verbose "${apk}")
    file(COPY_FILE "${apk}" "${out}/Carbonatite-${abi}-${test}.apk")
  endforeach()
endforeach()
