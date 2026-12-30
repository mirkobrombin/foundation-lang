from http.client import HTTPConnection
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time


sources = Path(__file__).resolve().parents[1] / "dist/examples/source"
sdk = os.environ.get("FOUNDATION_SDK_ROOT")
compiler = os.environ.get("FOUNDATIONC", str(Path(sdk) / "bin/foundationc") if sdk else "foundationc")

expected = {
    "hello": "Hello, Foundation!\n",
    "order": "Submit the order before paying.\nOrder paid.\n",
    "workflow": "Stock reserved\nPayment charged\nPayment refunded\nStock released\nDispatch failed\n",
    "channel": "hello from a task\n",
    "orbit": "Probe captured, one under par.\n",
}


def run(work, *args):
    result = subprocess.run(
        [compiler, *args], cwd=work, text=True, capture_output=True, timeout=180,
    )
    if result.returncode:
        raise RuntimeError(f"{' '.join(args)} exited {result.returncode}\n"
                           f"{result.stdout}{result.stderr}")
    return result.stdout


def request(method, path):
    connection = HTTPConnection("127.0.0.1", 8080, timeout=1)
    try:
        connection.request(method, path)
        response = connection.getresponse()
        return response.status, response.read()
    finally:
        connection.close()


with tempfile.TemporaryDirectory(prefix="foundation-sdk-examples-") as directory:
    work = Path(directory)
    for name in (*expected, "http"):
        source = (sources / f"{name}.fn").read_text(encoding="utf-8")
        assert not re.search(r"\bextern\s+c\b", source), name
        (work / f"{name}.fn").write_text(source, encoding="utf-8")
    for name, output in expected.items():
        assert run(work, "run", f"{name}.fn") == output, name

    run(work, "build", "http.fn", "-o", "http")
    with subprocess.Popen([work / "http"], cwd=work, stdout=subprocess.PIPE, text=True) as server:
        try:
            deadline = time.monotonic() + 10
            while True:
                assert server.poll() is None, "HTTP example quit before serving a request"
                try:
                    assert request("GET", "/health") == (200, b"healthy")
                    break
                except (ConnectionError, TimeoutError):
                    if time.monotonic() >= deadline:
                        raise
                    time.sleep(.1)
            assert request("POST", "/orders?quantity=2") == (201, b"order created")
            assert request("POST", "/orders?quantity=0")[0] == 422
            assert request("GET", "/unknown")[0] == 404
        finally:
            server.terminate()
            try:
                server.wait(timeout=5)
            except subprocess.TimeoutExpired:
                server.kill()
                server.wait()
print("Verified all six downloadable Foundation programs with the SDK.")
