# OSS-Fuzz integration status

The server defines `dns`, `config` and `json` targets in
[tests/fuzz/CMakeLists.txt](../../tests/fuzz/CMakeLists.txt). Their entry
points are in [fuzz_targets.cpp](../../tests/fuzz/fuzz_targets.cpp).
Use the [testing guide](TESTING.md) to run the local smoke tests.

## ClusterFuzzLite

The [GitHub Actions workflow](../../.github/workflows/clusterfuzzlite.yml)
requests a 900-second batch run with AddressSanitizer. This checkout does not
include a `.clusterfuzzlite/` build directory. Check the build step in the
workflow logs before treating a scheduled run as evidence of test coverage.

## Upstream submission

There is no `oss-fuzz/` staging directory to copy from this repository.
To prepare a submission in a clone of [OSS-Fuzz](https://github.com/google/oss-fuzz):

1. Create `projects/9ns/` with `project.yaml`, a `Dockerfile` and `build.sh`.
   Confirm the maintainer contact before setting `primary_contact`.
2. Match the target list in CMake. Package the fuzz executables and their
   corresponding seed corpora from `tests/corpus/`.
3. From the OSS-Fuzz checkout, run `python infra/helper.py build_fuzzers 9ns`
   followed by `python infra/helper.py check_build 9ns` before opening a PR.
