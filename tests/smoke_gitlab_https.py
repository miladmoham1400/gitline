"""Exercise the GitLab API client against an isolated, TLS-enabled GitLab fixture."""

import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import ssl
import sys
import subprocess
import tempfile
from threading import Thread
from urllib.parse import urlparse


TOKEN = "glpat-synthetic_fixture_only"
PROJECT_PATH = "/code/api/v4/projects/group%2Fsub%2Fproject"
MR_PATH = PROJECT_PATH + "/merge_requests"
FIXTURE = {"iid": 7, "title": "Fixture", "state": "opened", "description": "Refs #2"}


class GitLabFixture(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def send_json(self, status, value):
        body = json.dumps(value).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def authenticated(self):
        self.server.requests.append(self.path)
        if self.headers.get("PRIVATE-TOKEN") == TOKEN and not self.headers.get("Authorization"):
            return True
        self.send_json(401, {})
        return False

    def do_GET(self):
        if not self.authenticated():
            return
        path = urlparse(self.path).path
        if path == "/code/api/v4/user":
            self.send_json(200, {"username": "fixture"})
        elif path == PROJECT_PATH:
            self.send_json(200, {"path_with_namespace": "group/sub/project", "default_branch": "main",
                                 "http_url_to_repo": "https://unrelated.invalid/repo.git"})
        elif path == MR_PATH:
            self.send_json(200, [FIXTURE])
        elif path == MR_PATH + "/7":
            self.send_json(200, FIXTURE)
        elif path == "/code/api/v4/redirect":
            self.send_response(302)
            self.send_header("Location", "https://localhost:" + str(self.server.server_port) + "/redirect-target")
            self.send_header("Content-Length", "0")
            self.end_headers()
        else:
            self.send_json(404, {})

    def do_POST(self):
        if not self.authenticated():
            return
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        expected = {"title": "Fixture", "source_branch": "topic", "target_branch": "main", "description": "Refs #2"}
        if self.path == MR_PATH and body == expected:
            self.send_json(201, FIXTURE)
        else:
            self.send_json(422, {})


class FixtureServer(ThreadingHTTPServer):
    def handle_error(self, request, client_address):
        if not isinstance(sys.exception(), (ConnectionError, ssl.SSLError)):
            super().handle_error(request, client_address)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("core_test", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="gitlane-gitlab-") as directory:
        cert = Path(directory) / "fixture.pem"
        key = Path(directory) / "fixture.key"
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                        "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
                        "-keyout", str(key), "-out", str(cert)],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.minimum_version = ssl.TLSVersion.TLSv1_2
        context.load_cert_chain(cert, key)
        with FixtureServer(("127.0.0.1", 0), GitLabFixture) as server:
            server.requests = []
            server.socket = context.wrap_socket(server.socket, server_side=True)
            worker = Thread(target=server.serve_forever)
            worker.start()
            try:
                env = os.environ | {"GITLANE_TEST_GITLAB": f"https://localhost:{server.server_port}/code",
                                    "QT_QPA_PLATFORM": "offscreen", "NO_PROXY": "localhost,127.0.0.1"}
                command = [str(args.core_test.resolve()), "gitLabLocalHttps"]
                rejected = env | {"GITLANE_TEST_GITLAB_UNTRUSTED": "1"}
                subprocess.run(command, env=rejected, check=True, timeout=30)
                assert not server.requests, "The untrusted endpoint received a request"
                wrong_host = rejected | {"GITLANE_TEST_GITLAB": f"https://127.0.0.1:{server.server_port}/code",
                                         "CURL_CA_BUNDLE": str(cert)}
                subprocess.run(command, env=wrong_host, check=True, timeout=30)
                assert not server.requests, "The endpoint with a mismatched hostname received a request"
                subprocess.run(command, env=env | {"CURL_CA_BUNDLE": str(cert)}, check=True, timeout=30)
                assert len(server.requests) == 6 and "/redirect-target" not in server.requests, server.requests
            finally:
                server.shutdown()
                worker.join()


if __name__ == "__main__":
    main()
