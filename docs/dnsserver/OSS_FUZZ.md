# OSS-Fuzz submission staging

The `oss-fuzz/` directory holds the files needed to add 9ns to
[OSS-Fuzz](https://github.com/google/oss-fuzz). They are **not** wired into
the main build; the in-repo fuzzing runs through ClusterFuzzLite
(`.clusterfuzzlite/`, `.github/workflows/clusterfuzzlite.yml`).

Fuzz targets are `dns`, `config` and `json` (mirroring `NINE_FUZZ_TARGETS` in
`tests/fuzz/CMakeLists.txt`).

To submit upstream:

1. Set `primary_contact` in `project.yaml` to the maintainer email that
   should receive bug reports.
2. Copy `oss-fuzz/` to `projects/9ns/` in a clone of
   `google/oss-fuzz`.
3. Build and smoke-test locally per the OSS-Fuzz docs
   (`python infra/helper.py build_fuzzers 9ns`, then
   `python infra/helper.py check_build 9ns`).
4. Open a PR adding `projects/9ns/` to `google/oss-fuzz`.

`build.sh` is kept in sync with `.clusterfuzzlite/build.sh` — keep the two
copies in sync when changing build flags or the target list.
