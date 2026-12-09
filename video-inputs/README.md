# Stream files

Selected streams are listed in `host/tests/TestCases/streams_config/NormalPlayback.yaml` under `stream_name`.
The Python host downloads them to the device from `test.streams_download_url` in the host device configuration; make the selected relative paths available on that server.
The device bundle is assembled by `build-arm.sh`; it does not include stream files or require them at build time.
The stream files are not stored in this repository snapshot.
