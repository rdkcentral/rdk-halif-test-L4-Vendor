#!/usr/bin/env python3
#/* *****************************************************************************
# *
# * If not stated otherwise in this file or this component's LICENSE file the
# * following copyright and licenses apply:
# *
# * Copyright 2023 RDK Management
# *
# * Licensed under the Apache License, Version 2.0 (the "License");
# * you may not use this file except in compliance with the License.
# * You may obtain a copy of the License at
# *
# * http://www.apache.org/licenses/LICENSE-2.0
# *
# * Unless required by applicable law or agreed to in writing, software
# * distributed under the License is distributed on an "AS IS" BASIS,
# * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# * See the License for the specific language governing permissions and
# * limitations under the License.
# *
# ******************************************************************************/
"""Host-to-DUT file transfer helper for RAFT test scripts.

Transfers files from the test host to a device under test (DUT) over the
DUT's SSH console, using SFTP on the same paramiko connection RAFT already
opened. Each transfer is verified with SHA-256 on both sides.

Requirements:
    * The DUT must have an SSH console (type: "ssh") configured in the rack
      config. Serial and telnet consoles are not supported for file transfer.
    * The SFTP subsystem must be enabled on the DUT's SSH server.

Usage from a test script (testController or RAFTUnitTestCase):

    from raft_file_transfer import FileTransfer

    # testController style
    def testFunction(self):
        ft = FileTransfer.fromDevice(self.dut, log=self.log)
        ok = ft.push("images/app.bin", "/tmp/app.bin")
        self.log.stepResult(ok, "App binary pushed to DUT")
        return ok

    # RAFTUnitTestCase style
    def test_push(self):
        ft = FileTransfer.fromDevice(self.dut, log=self.log)
        self.assertTrue(ft.push("images/app.bin", "/tmp/app.bin"))

Convenience one-shot function:

    from raft_file_transfer import transferFileToDut
    transferFileToDut(self.dut, "local.cfg", "/etc/app/local.cfg", log=self.log)

Run this file directly to push a file from the command line via a rack config:

    python raft_file_transfer.py --config <rack.yml> --rack rack1 --slot 1 \
        --local ./file.bin --remote /tmp/file.bin
"""

import argparse
import hashlib
import os
import posixpath
import sys
from os import path

MY_DIR = path.dirname(path.abspath(__file__))
sys.path.append(os.path.join(MY_DIR, "../"))

from framework.core.logModule import logModule as logModule  # noqa: E402

CHUNK_SIZE = 64 * 1024


def _sha256File(localPath: str) -> str:
    """Return the SHA-256 hex digest of a local file."""
    digest = hashlib.sha256()
    with open(localPath, 'rb') as handle:
        for chunk in iter(lambda: handle.read(CHUNK_SIZE), b''):
            digest.update(chunk)
    return digest.hexdigest()


class FileTransfer:
    """Push and pull files between the test host and a DUT over SSH/SFTP.

    Args:
        sshConsole: An RAFT ``sshConsole`` instance (``dut.getConsoleSession("ssh")``).
        log (logModule, optional): Logger. Defaults to a new logModule.
        verify (bool, optional): Verify each transfer with SHA-256. Defaults to True.
    """

    def __init__(self, sshConsole, log: logModule = None, verify: bool = True):
        self.console = sshConsole
        self.log = log if log is not None else logModule("FileTransfer")
        self.verify = verify
        self._sftp = None
        self._openedHere = False

    # ------------------------------------------------------------------
    # Construction helpers
    # ------------------------------------------------------------------
    @classmethod
    def fromDevice(cls, device, consoleName: str = "ssh", log: logModule = None,
                   verify: bool = True) -> "FileTransfer":
        """Build a FileTransfer from a RAFT deviceClass.

        Args:
            device (deviceClass): e.g. ``self.dut``.
            consoleName (str, optional): Name of the SSH console in the config. Defaults to "ssh".
            log (logModule, optional): Logger.
            verify (bool, optional): Verify transfers with SHA-256.

        Raises:
            RuntimeError: If no usable SSH console is available for the device.
        """
        console = device.getConsoleSession(consoleName)
        if console is None or getattr(console, "type", None) != "ssh":
            raise RuntimeError(
                f"File transfer needs an 'ssh' console; '{consoleName}' is "
                f"{getattr(console, 'type', None)!r} or unavailable")
        return cls(console, log=log or getattr(device, "log", None), verify=verify)

    # ------------------------------------------------------------------
    # Connection management
    # ------------------------------------------------------------------
    def open(self) -> bool:
        """Ensure the SSH connection is up and open an SFTP channel.

        Returns:
            bool: True when the SFTP channel is ready, otherwise False.
        """
        if self._sftp is not None:
            return True
        if not getattr(self.console, "is_open", False):
            if not self.console.open():
                self.log.error("File transfer: could not open SSH connection")
                return False
            self._openedHere = True
        try:
            self._sftp = self.console.console.open_sftp()
        except Exception as e:
            self.log.error(f"File transfer: could not open SFTP channel - {e}")
            return False
        return True

    def close(self) -> None:
        """Close the SFTP channel, and the SSH session if this object opened it."""
        if self._sftp is not None:
            try:
                self._sftp.close()
            except Exception:
                pass
            self._sftp = None
        if self._openedHere:
            self.console.close()
            self._openedHere = False

    def __enter__(self):
        self.open()
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()
        return False

    # ------------------------------------------------------------------
    # Remote helpers
    # ------------------------------------------------------------------
    def _runRemote(self, command: str):
        """Run a command on the DUT (outside the interactive shell).

        Returns:
            tuple: (exit_status, stdout_text)
        """
        _, stdout, stderr = self.console.console.exec_command(command)
        status = stdout.channel.recv_exit_status()
        return status, stdout.read().decode(errors="replace").strip()

    def expandRemotePath(self, remotePath: str) -> str:
        """Expand ``~`` and relative paths against the DUT user's home directory."""
        if remotePath.startswith("~") or not remotePath.startswith("/"):
            status, home = self._runRemote("echo $HOME")
            if status != 0 or not home:
                raise RuntimeError("could not determine remote home directory")
            if remotePath == "~":
                return home
            if remotePath.startswith("~/"):
                return posixpath.join(home, remotePath[2:])
            return posixpath.join(home, remotePath)
        return remotePath

    def _makeRemoteDirs(self, remoteDir: str) -> None:
        """Create remoteDir and any missing parents over SFTP."""
        if not remoteDir or remoteDir == "/":
            return
        parts = remoteDir.strip("/").split("/")
        current = ""
        for part in parts:
            current = f"{current}/{part}"
            try:
                self._sftp.stat(current)
            except IOError:
                self._sftp.mkdir(current)

    def remoteExists(self, remotePath: str) -> bool:
        """Return True if remotePath exists on the DUT."""
        if not self.open():
            return False
        try:
            self._sftp.stat(self.expandRemotePath(remotePath))
            return True
        except (IOError, OSError):
            return False

    def remoteSha256(self, remotePath: str):
        """Return the SHA-256 of a file on the DUT, or None if unavailable."""
        status, out = self._runRemote(f"sha256sum '{remotePath}'")
        if status != 0 or not out:
            return None
        return out.split()[0]

    # ------------------------------------------------------------------
    # Transfers
    # ------------------------------------------------------------------
    def push(self, localPath: str, remotePath: str, overwrite: bool = True) -> bool:
        """Copy a file from the test host to the DUT.

        Args:
            localPath (str): Path of the file on the test host.
            remotePath (str): Destination path on the DUT. A directory (ending
                in ``/``) places the file inside it under its original name.
            overwrite (bool, optional): Replace an existing remote file. Defaults to True.

        Returns:
            bool: True when the file was transferred (and verified, if enabled).
        """
        if not os.path.isfile(localPath):
            self.log.error(f"File transfer: local file not found [{localPath}]")
            return False
        if os.path.getsize(localPath) == 0:
            self.log.error(f"File transfer: refusing zero-length file [{localPath}]")
            return False
        if not self.open():
            return False

        try:
            target = self.expandRemotePath(remotePath)
            if target.endswith("/"):
                target = posixpath.join(target, os.path.basename(localPath))
            if not overwrite and self.remoteExists(target):
                self.log.error(f"File transfer: remote exists and overwrite=False [{target}]")
                return False

            self._makeRemoteDirs(posixpath.dirname(target))
            size = os.path.getsize(localPath)
            self.log.info(f"File transfer: pushing [{localPath}] -> [{target}] ({size} bytes)")
            self._sftp.put(localPath, target)

            if self.verify:
                localHash = _sha256File(localPath)
                remoteHash = self.remoteSha256(target)
                if remoteHash is None:
                    # sha256sum missing on the DUT: fall back to a size check
                    remoteSize = self._sftp.stat(target).st_size
                    ok = remoteSize == size
                    self.log.warning("File transfer: sha256sum unavailable on DUT, size-checked only")
                else:
                    ok = remoteHash == localHash
                if not ok:
                    self.log.error(f"File transfer: verification failed for [{target}]")
                    return False
            self.log.info(f"File transfer: push complete [{target}]")
            return True
        except Exception as e:
            self.log.error(f"File transfer: push failed - {e}")
            return False

    def pull(self, remotePath: str, localPath: str) -> bool:
        """Copy a file from the DUT to the test host.

        Args:
            remotePath (str): Source path on the DUT.
            localPath (str): Destination path on the host. A directory places the
                file inside it under its original name.

        Returns:
            bool: True on success.
        """
        if not self.open():
            return False
        try:
            source = self.expandRemotePath(remotePath)
            if localPath.endswith(("/", os.sep)) or os.path.isdir(localPath):
                localPath = os.path.join(localPath, posixpath.basename(source))
            os.makedirs(os.path.dirname(os.path.abspath(localPath)), exist_ok=True)
            self.log.info(f"File transfer: pulling [{source}] -> [{localPath}]")
            self._sftp.get(source, localPath)
            if self.verify:
                remoteHash = self.remoteSha256(source)
                if remoteHash is not None and remoteHash != _sha256File(localPath):
                    self.log.error(f"File transfer: verification failed for [{localPath}]")
                    return False
            return True
        except Exception as e:
            self.log.error(f"File transfer: pull failed - {e}")
            return False

    def pushMany(self, pairs) -> bool:
        """Push several files. Each item is (localPath, remotePath).

        Returns:
            bool: True only if every transfer succeeded. All items are attempted.
        """
        results = [self.push(local, remote) for local, remote in pairs]
        return all(results)


def transferFileToDut(device, localPath: str, remotePath: str, log: logModule = None,
                      overwrite: bool = True, verify: bool = True) -> bool:
    """One-shot host-to-DUT transfer. Opens and closes the SFTP channel itself.

    Args:
        device (deviceClass): e.g. ``self.dut``.
        localPath (str): File on the test host.
        remotePath (str): Destination on the DUT.
        log (logModule, optional): Logger.
        overwrite (bool, optional): Replace an existing remote file.
        verify (bool, optional): Verify with SHA-256.

    Returns:
        bool: True on success.
    """
    try:
        ft = FileTransfer.fromDevice(device, log=log, verify=verify)
    except RuntimeError as e:
        (log or logModule("FileTransfer")).error(str(e))
        return False
    try:
        return ft.push(localPath, remotePath, overwrite=overwrite)
    finally:
        ft.close()


def _cli(argv=None) -> int:
    """Command-line entry point: push one file to the DUT using a rack config."""
    from framework.core.testControl import testController

    parser = argparse.ArgumentParser(description="Push a file from host to DUT")
    parser.add_argument("--local", required=True, help="local file on the host")
    parser.add_argument("--remote", required=True, help="destination path on the DUT")
    parser.add_argument("--no-verify", action="store_true", help="skip SHA-256 check")
    args, rest = parser.parse_known_args(argv)

    # Reuse RAFT's own argument handling for --config/--rack/--slot.
    sys.argv = [sys.argv[0]] + rest
    tc = testController(testName="raft_file_transfer", qcId="FT")
    ok = transferFileToDut(tc.dut, args.local, args.remote, log=tc.log,
                           verify=not args.no_verify)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(_cli())
