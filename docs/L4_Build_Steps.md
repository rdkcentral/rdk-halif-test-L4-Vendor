# Vendor Test Suite For AV pipeline

This document outlines the steps to build and execute the Vendor Test Suite (VTS) for AV pipeline, targeting Linux or ARM platforms.

## Table of Contents
- [Vendor Testing Suite For AV pipeline](#vendor-test-suite-for-av-pipeline)
  - [Acronyms, Terms and Abbreviations](#acronyms-terms-and-abbreviations)
  - [Setup](#setup)
  - [Setting up Docker](#setting-up-docker)
  - [Build AV VTS](#build-av-vts)
  - [Run Tests Manually](#run-tests-manually)
  - [Setting Python environment for L4 automation test cases](#setting-python-environment-for-l4-automation-test-cases)
  - [Running L4 Automation test cases](#running-l4-automation-test-cases)

## Acronyms, Terms and Abbreviations

| Acronym / Term | Description |
|----------------|-------------|
| **AV** | Audio Video |
| **L4** | Level 4 Test Cases (Layer & System Testing) |
| **RDK** | Reference Design Kit |
| **UT-Core** | RDK Unified Test Core Framework |
| **VTS** | Vendor Test Suite |
| **YAML** | Yet Another Markup Language (configuration format) |

## Setup

### Configure Personal Access Token (PAT) for HTTPS access

The build scripts use HTTPS URLs to clone repositories. To avoid being prompted for credentials during the build, configure a GitHub Personal Access Token (PAT) in your `~/.netrc` file:

1. Generate a PAT on GitHub with `repo` (read) scope, preferably the `classic` one:
   - <https://docs.github.com/en/authentication/keeping-your-account-and-data-secure/managing-your-personal-access-tokens#personal-access-tokens-classic>

2. Add your credentials to `~/.netrc`:

```bash
echo "machine github.com login <your-github-username> password <your-PAT>" >> ~/.netrc

chmod 600 ~/.netrc
```

- Replace `<your-github-username>` with your GitHub username and `<your-PAT>` with the token generated above.
- The `chmod 600` restricts the file to owner-only access, which is required by Git.

### Configure SSH for GitHub (alternative)

- To avoid conflict between your organization GitHub and RDK Central GitHub, add the following in your ssh config (`~/.ssh/config`):

<!-- -->

    Host github.code.rdkcentral.com
      Hostname github.com
      User <username>
      IdentityFile ~/.ssh/id_rsa

- The instruction to generate SSH key for GitHub:

  - <https://docs.github.com/en/authentication/connecting-to-github-with-ssh/adding-a-new-ssh-key-to-your-github-account>

## Setting up Docker

### Installation

For Docker installation requirements and setup instructions, refer to the [UT-Core Building using Docker](https://github.com/rdkcentral/ut-core/wiki/UT-Core-Building-using-Docker-or-Vagrant#install-docker) guide.

Refer to the [RDK Docker Toolchain](https://github.com/rdkcentral/ut-core/wiki/FAQ:-RDK-Docker-Toolchain) documentation for instructions on launching the Docker container.

If the repository is already cloned on the host system, mount it into the container using the `-v` flag:

```bash
docker run -it --user root --entrypoint /bin/bash -v <repo_path>:/workspace rdk-kirkstone:latest
```

Replace `<repo_path>` with the absolute path to your cloned repository on the host system.


## Build AV VTS

1. Clone the Repository

```text
git clone https://github.com/rdkcentral/rdk-halif-test-L4-Vendor.git

cd rdk-halif-test-L4-Vendor

```
2. Install the host tools once
```bash
apt-get update && apt-get install -y --no-install-recommends \
    git curl patch xz-utils bzip2 cmake autoconf automake libtool gettext pkg-config qemu-user python3-pip m4 \
    && pip3 install meson==0.61.5 ninja

```
3. Build the dependency sysroot once. This will take some time.
```bash
bash ./arm-deps/build-deps.sh

```
4. Build the test framework and the device bundle.
```bash
bash ./build-arm.sh
```
Step 3 and step 4 clones UT Core and UT Control from GitHub, so the container needs stable network access.

## SoC-Specific Setup Before Manual Test Run

Before running tests manually on the target device, set up the SoC-specific Westeros environment variables and services. Use the appropriate configuration for your platform.

### Amlogic

```bash
export XDG_RUNTIME_DIR=/tmp
export LD_PRELOAD=/usr/lib/libwesteros_gl.so.0
export WAYLAND_DISPLAY=westeros-l4-rdk
export AAMP_ENABLE_WESTEROS_SINK=1
export WESTEROS_SINK_VIRTUAL_WIDTH=1920
export WESTEROS_SINK_VIRTUAL_HEIGHT=1080
export WESTEROS_SINK_AMLOGIC_USE_DMABUF=1
export WESTEROS_GL_USE_AMLOGIC_AVSYNC=1
export WESTEROS_SINK_USE_FREERUN=1
export AAMP_ENABLE_OPT_OVERRIDE=TRUE
export FORCE_SAP=TRUE
export FORCE_SVP=TRUE

westeros \
    --renderer /usr/lib/libwesteros_render_embedded.so.0.0.0 \
    --embedded \
    --display "-westeros-l4-rdk" \
    --window-size 1920x1080 &
```

### Realtek

```bash
export XDG_RUNTIME_DIR=/tmp
export LD_PRELOAD="/usr/lib/libgstreamer-1.0.so.0 /usr/lib/libwesteros_gl.so.0"
export WAYLAND_DISPLAY=westeros-l4-rdk
export AAMP_ENABLE_WESTEROS_SINK=1
export WESTEROS_SINK_VIRTUAL_WIDTH=1920
export WESTEROS_SINK_VIRTUAL_HEIGHT=1080
export WESTEROS_SINK_USE_FREERUN=1
export AAMP_ENABLE_OPT_OVERRIDE=TRUE
export FORCE_SAP=TRUE
export FORCE_SVP=TRUE

westeros \
    --renderer /usr/lib/libwesteros_render_embedded.so.0.0.0 \
    --embedded \
    --display "westeros-l4-rdk" \
    --window-size 1920x1080 &
```

### Broadcom

```bash
systemctl stop sky-appsservice

export XDG_RUNTIME_DIR=/tmp
export LD_PRELOAD=/usr/lib/libwesteros_gl.so.0
export WAYLAND_DISPLAY=westeros-l4-rdk
export AAMP_ENABLE_WESTEROS_SINK=1
export WESTEROS_SINK_VIRTUAL_WIDTH=1920
export WESTEROS_SINK_VIRTUAL_HEIGHT=1080
export WESTEROS_SINK_USE_FREERUN=1
export AAMP_ENABLE_OPT_OVERRIDE=TRUE
export FORCE_SAP=TRUE
export FORCE_SVP=TRUE

westeros \
    --renderer /usr/lib/libwesteros_render_embedded.so.0.0.0 \
    --embedded \
    --display "westeros-l4-rdk" \
    --window-size 1920x1080 &

setdisplay -graphics off
```

## Run Tests Manually
- In order to run the test cases manually on target device, copy the tarball `l4-rdk-audio-video.tar.gz` to the target device.

```bash
docker cp <container_name>:/l4-rdk-audio-video/build-arm/device/l4-rdk-audio-video.tar.gz .
```
1. Extract the bundle on the target device:
  ```bash
  ssh root@target-device
  cd <target_dir>
  tar -xzf l4-rdk-audio-video.tar.gz
  mkdir -p <target_dir>/l4-rdk-audio-video/av_test_configurations/streams_config
  exit
  ```
The bundle already contains `<target_dir>/l4-rdk-audio-video/share/video-inputs`; only the `streams_config` directory needs to be created.



2. From the repository on the host, copy the stream files to `<target_dir>/l4-rdk-audio-video/share/video-inputs/`. Copy `vts_l4_av_test_config.yaml` and `vts_l4_av_stream_config.yaml` to `<target_dir>/l4-rdk-audio-video/av_test_configurations/`, and the use-case YAML files to `<target_dir>/l4-rdk-audio-video/av_test_configurations/streams_config/`


3. Reconnect to the target device and run the test from the bundle directory:
  ```bash
  ssh root@target-device
  cd <target_dir>/l4-rdk-audio-video
  ./run.sh
  ```
## Setting Python environment for L4 automation test cases
- For running the L4 test suite, a host PC with a Python environment is required.
- Install Python Environment and Activation Scripts as detailed in [Python Installation](https://github.com/rdkcentral/ut-raft/wiki/Guide-for-Setting-up-the-Python-RAFT-Testing-Suite)

## Running L4 Automation test cases
- To run the AV Module L4 test cases follow the L4 Test Procedure document - [L4_Raft_TestProcedure.md](L4_Raft_TestProcedure.md)
