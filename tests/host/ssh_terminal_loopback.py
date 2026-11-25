"""Optional Windows end-to-end SSH fixture; install Paramiko in a test environment."""
import base64
import hashlib
import socket
import subprocess
import sys
import threading

import paramiko


def send_bounded(channel, data):
    # PicoOS advertises a 1024-byte channel packet maximum. Paramiko clamps its
    # outgoing maximum to at least 4096, even for that smaller peer offer. Keep
    # fixture packets within the actual negotiated bound; oversized packets are
    # legitimately truncated by libssh2 and invalidate the flow-control test.
    for offset in range(0, len(data), 1024):
        channel.sendall(data[offset:offset + 1024])


class Shell(paramiko.ServerInterface):
    def __init__(self, stage):
        self.stage = stage
        self.ready = threading.Event()
        self.pty = False
        self.auth_attempts = []

    def check_auth_password(self, user, password):
        self.auth_attempts.append((user, password))
        expected = "test-only-pass" if self.stage < 3 else "new-test-pass"
        account = "different" if self.stage == 5 else "fixture"
        if self.stage != 4 and (user, password) == (account, expected):
            return paramiko.AUTH_SUCCESSFUL
        return paramiko.AUTH_FAILED

    def check_channel_request(self, kind, chanid):
        return paramiko.OPEN_SUCCEEDED if kind == "session" else paramiko.OPEN_FAILED_ADMINISTRATIVELY_PROHIBITED

    def check_channel_pty_request(self, channel, term, width, height, pixelwidth, pixelheight, modes):
        self.pty = (term, width, height) == (b"xterm", 52, 32)
        return self.pty

    def check_channel_shell_request(self, channel):
        self.ready.set()
        return self.pty


def main(executable, extra=()):
    assert not extra or extra in (["--stress"], ["--write-stalls"])
    keys = [paramiko.ECDSAKey.generate() for _ in range(2)]
    fingerprint = base64.b64encode(hashlib.sha256(keys[0].asbytes()).digest()).decode().rstrip("=")
    failures = []
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.listen()
        listener.settimeout(18)

        def serve():
            try:
                for i in range(11 if extra else 8):
                    conn, _ = listener.accept()
                    with paramiko.Transport(conn) as transport:
                        transport.add_server_key(keys[int(i == 4)])
                        shell = Shell(i)
                        transport.start_server(server=shell)
                        chan = transport.accept(12)
                        if i == 4:
                            assert chan is None and not shell.auth_attempts
                            continue
                        assert chan is not None and shell.ready.wait(5) and shell.pty
                        account = "different" if i == 5 else "fixture"
                        expected = [(account, "test-only-pass" if i < 3 else "new-test-pass")]
                        if i == 3:
                            expected.insert(0, (account, "test-only-pass"))
                        assert shell.auth_attempts == expected
                        chan.settimeout(30 if i == 8 else 5)
                        if i == 8: print("Stress: initial rekey", file=sys.stderr, flush=True)
                        transport.renegotiate_keys()
                        if i == 8: print("Stress: initial rekey complete", file=sys.stderr, flush=True)
                        chan.sendall(b"fixture$ ")
                        command = b""
                        while not command.endswith(b"\r"):
                            chunk = chan.recv(256)
                            assert chunk and len(command) < 256
                            command += chunk
                        assert command == b"picoos-fixture\r"
                        if i == 8:
                            # Sustained VT/UTF-8 output, deliberately splitting multibyte
                            # characters and escape sequences across channel writes.
                            chunk = (b"\x1b[32m0123456789 abcdefghijklmnopqrstuvwxyz "
                                     b"\xc2\xb1 \xe2\x8c\x96\x1b[0m\r\n") * 512
                            for batch in range(6):
                                print("Stress: batch", batch, file=sys.stderr, flush=True)
                                transport.renegotiate_keys()
                                offset = 0
                                fragment = batch
                                while offset < len(chunk):
                                    width = (1, 7, 197, 4093)[fragment % 4]
                                    send_bounded(chan, chunk[offset:offset + width])
                                    offset += width
                                    fragment += 1
                            chan.sendall(b"\r\nSTRESS-END\r\n")
                            acknowledgement = b""
                            while not acknowledgement.endswith(b"\r"):
                                part = chan.recv(256)
                                assert part and len(acknowledgement) < 256
                                acknowledgement += part
                            assert acknowledgement == b"stress-ack\r"
                        if i == 9:
                            chan.sendall(b"\r\nPEER-CLOSING\r\n")
                            chan.close()
                            continue
                        chan.sendall(b"\r\n\x1b[32mPICOOS-SHELL-OK\x1b[0m\r\n")
                        while chan.recv(256):
                            pass
            except Exception as exc:
                failures.append(exc)
                print("SSH fixture server failure:", repr(exc), file=sys.stderr, flush=True)

        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        subprocess.run([executable, str(listener.getsockname()[1]), fingerprint, *extra], check=True, timeout=180)
        thread.join(10)
        if failures:
            raise failures[0]
        assert not thread.is_alive()


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
