# Stream files

Place every stream file named in `test_cases/l4_av_test_cases.yaml` (the `file:` field under `streams:`) in this directory.
The Python test host copies the streams that the selected test cases use to the device at run time.
The bundle (`arm-deps/make-device-bundle.py`) does not include stream files and does not check for them, so no streams are needed at build time.
The stream files are not stored in this repository snapshot.
