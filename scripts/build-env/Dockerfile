# Reproducible Linux build environment for 9NS.
#
# Matches .github/workflows/release.yml: the gcc:16.2 image, the same apt package set, and the
# same pinned Qt SDK fetched by scripts/fetch-qt-sdk.sh. Nothing here relaxes the toolchain pin in
# cmake/NativeToolchain.cmake — that pin is the reason this file exists.
#
# Build from the repository root (the context must be the repo, not this directory):
#
#   docker build -f scripts/build-env/Dockerfile -t 9ns-build .
#
# Then build and test, with the repository mounted at /src:
#
#   docker run --rm -v "$PWD:/src" -w /src 9ns-build bash -lc '
#     cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
#           -DBUILD_TESTING=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON &&
#     cmake --build build &&
#     ctest --test-dir build --no-tests=error --output-on-failure'
#
# Verify the environment without building anything:
#
#   docker run --rm -v "$PWD:/src" -w /src 9ns-build python3 scripts/check_build_env.py

FROM gcc:16.2

# Same prerequisite set as the Linux CI job. Keep the two lists in sync.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        ca-certificates curl git p7zip-full python3 \
        cmake ninja-build pkg-config \
        libgl1-mesa-dev libxkbcommon-dev libssl-dev libcurl4-openssl-dev \
        libsystemd-dev libsodium-dev nlohmann-json3-dev \
        dpkg-dev rpm squashfs-tools desktop-file-utils file librsvg2-bin \
        fontconfig \
    && rm -rf /var/lib/apt/lists/*

# The pinned Qt 6.12.1 SDK, fetched by the repository's own script so the image and CI cannot
# drift apart. QT_PREFIX can be overridden with --build-arg.
ARG QT_PREFIX=/opt/qt
COPY scripts/fetch-qt-sdk.sh /opt/fetch-qt-sdk.sh
COPY scripts/repair_qt_sdk.py /opt/repair_qt_sdk.py
RUN mkdir -p "${QT_PREFIX}" \
    && bash /opt/fetch-qt-sdk.sh "${QT_PREFIX}" \
    && rm -f /opt/fetch-qt-sdk.sh /opt/repair_qt_sdk.py

ENV CMAKE_PREFIX_PATH=${QT_PREFIX}
ENV QT6_DIR=${QT_PREFIX}
ENV PATH=${QT_PREFIX}/bin:${PATH}
# Widget tests run headless exactly as they do in CI.
ENV QT_QPA_PLATFORM=offscreen

WORKDIR /src
