#!/usr/bin/env python3
"""Rebuild JSON-RPC fixtures by replaying requests through the LPAC server."""

import argparse
import json
import os
import queue
import subprocess
import sys
import threading
from pathlib import Path

RPC_OUTPUT_TIMEOUT_SECONDS = 60


class FixtureError(Exception):
    def __init__(self, message: str):
        super().__init__(message)


def is_callback_method(method):
    return method.startswith(("apdu_interface.", "http_interface."))


def fixture_records(path):
    text = path.read_text(encoding="utf-8")

    lines = text.splitlines()
    records = []
    for line_number, line in enumerate(lines, 1):
        if not line.strip():
            records.append(None)
            continue
        try:
            record = json.loads(line)
        except json.JSONDecodeError as error:
            raise FixtureError(f"{path}:{line_number}: invalid JSON: {error.msg}") from error
        if not isinstance(record, dict):
            raise FixtureError(f"{path}:{line_number}: each fixture entry must be an object")
        records.append(record)
    return text, records


def next_record_indexes(records):
    indexes = [index for index, record in enumerate(records) if record is not None]
    return dict(zip(indexes, indexes[1:]))


def serialize_fixture(original, records):
    rebuilt = "\n".join(
        "" if record is None else json.dumps(record, separators=(",", ":"), ensure_ascii=True)
        for record in records
    )
    return rebuilt + "\n" if original.endswith("\n") else rebuilt


def get_callback_response(path, records, next_indexes, index):
    location = f"{path}:{index + 1}"
    response_index = next_indexes.get(index)
    if response_index is None:
        raise FixtureError(f"{location}: missing callback response")
    response = records[response_index]
    if response is None or "method" in response:
        raise FixtureError(f"{location}: callback request is not followed by a response")
    return response_index, response


class FixtureRebuilder:
    def __init__(self, path, lpac_executable):
        self.path = path
        self.original, self.records = fixture_records(path)
        self.lpac_executable = lpac_executable.resolve()
        if not self.lpac_executable.is_file() or not os.access(self.lpac_executable, os.X_OK):
            raise FixtureError(
                f"{self.lpac_executable}: LPAC executable does not exist or is not executable"
            )

        self.next_indexes = next_record_indexes(self.records)
        self.callback_events = self.iter_callback_events()
        self.callback_index = 0
        self.request_id = 1
        self.rebuilt_records = []
        self.output_lines = queue.Queue()

    def iter_requests(self):
        for request in self.records:
            if request is None:
                continue
            method = request.get("method")
            if isinstance(method, str) and not is_callback_method(method) and request.get("id") is not None:
                yield request

    def iter_callback_events(self):
        for index, request in enumerate(self.records):
            if request is None:
                continue
            method = request.get("method")
            if isinstance(method, str) and is_callback_method(method):
                _, response = get_callback_response(self.path, self.records, self.next_indexes, index)
                yield request, response

    def start(self):
        self.process = subprocess.Popen(
            [str(self.lpac_executable), "rpc", "serve"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
            bufsize=1,
        )
        self.reader = threading.Thread(target=self.collect_output, daemon=True)
        self.reader.start()

    def collect_output(self):
        for line in self.process.stdout:
            self.output_lines.put(line)
        self.output_lines.put(None)

    def send(self, message):
        self.process.stdin.write(json.dumps(message, separators=(",", ":")) + "\n")
        self.process.stdin.flush()

    def read_message(self, location):
        try:
            line = self.output_lines.get(timeout=RPC_OUTPUT_TIMEOUT_SECONDS)
        except queue.Empty as error:
            raise FixtureError(f"{location}: timed out waiting for an LPAC response") from error
        if line is None:
            raise FixtureError(f"{location}: LPAC exited before completing the request")
        try:
            message = json.loads(line)
        except json.JSONDecodeError as error:
            raise FixtureError(f"{location}: LPAC returned invalid JSON: {error.msg}") from error
        if not isinstance(message, dict):
            raise FixtureError(f"{location}: LPAC response must be an object")
        return message

    def iter_rpc_messages(self, location):
        while True:
            message = self.read_message(location)
            yield message
            if "method" not in message:
                return

    def append_without_jsonrpc(self, message):
        self.rebuilt_records.append({key: value for key, value in message.items() if key != "jsonrpc"})

    def replay_request(self, request):
        location = f"{self.path}: {request.get('method')}"
        rpc_request = dict(request)
        rpc_request["id"] = self.request_id
        self.request_id += 1
        self.append_without_jsonrpc(rpc_request)
        rpc_request["jsonrpc"] = "2.0"
        self.send(rpc_request)

        for response in self.iter_rpc_messages(location):
            if "method" in response:
                if is_callback_method(response["method"]):
                    expected_event = next(self.callback_events, None)
                    if expected_event is None:
                        raise FixtureError(f"{location}: LPAC emitted an unexpected callback")
                    expected_request, callback_response = expected_event
                    self.callback_index += 1
                    if (response.get("method") != expected_request.get("method")
                            or response.get("params", []) != expected_request.get("params", [])):
                        raise FixtureError(
                            f"{location}: callback {self.callback_index} does not match the fixture"
                        )
                    self.append_without_jsonrpc(response)
                    host_response = dict(callback_response)
                    host_response["id"] = response["id"]
                    host_response["jsonrpc"] = "2.0"
                    self.append_without_jsonrpc(host_response)
                    self.send(host_response)
                else:
                    self.append_without_jsonrpc(response)
                continue

            if response.get("id") != rpc_request["id"]:
                raise FixtureError(f"{location}: LPAC returned a response with an unexpected ID")
            if request.get("method") == "rpc.lpac_version" and "result" in response:
                response["result"] = "$LPAC_VERSION"
            self.append_without_jsonrpc(response)

    def stop(self):
        if self.process.poll() is None:
            self.process.kill()
        self.process.wait()
        if not self.process.stdin.closed:
            self.process.stdin.close()
        self.reader.join(timeout=1)

    def rebuild(self):
        self.start()
        try:
            for request in self.iter_requests():
                self.replay_request(request)

            if next(self.callback_events, None) is not None:
                raise FixtureError(f"{self.path}: fixture contains callback events not emitted by LPAC")

            self.process.stdin.close()
            return_code = self.process.wait(timeout=RPC_OUTPUT_TIMEOUT_SECONDS)
            if return_code != 0:
                raise FixtureError(f"{self.path}: LPAC exited with status {return_code}")
        finally:
            self.stop()

        return self.original, serialize_fixture(self.original, self.rebuilt_records)


def collect_fixtures(fixture_dir: Path):
    if not fixture_dir.is_dir():
        raise FixtureError(f"{fixture_dir}: fixture directory does not exist")
    fixtures = sorted(fixture_dir.glob("*.jsonl"))
    if not fixtures:
        raise FixtureError(f"{fixture_dir}: no JSONL fixtures found")
    return fixtures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lpac", type=Path, required=True,
                        help="path to the LPAC executable used to replay fixtures")
    parser.add_argument("--fixture-dir", type=Path, required=True,
                        help="directory containing JSONL fixtures")
    args = parser.parse_args()

    try:
        for path in collect_fixtures(args.fixture_dir):
            original, rebuilt = FixtureRebuilder(path, args.lpac).rebuild()
            if original == rebuilt:
                print(f"{path}: up to date")
            else:
                path.write_text(rebuilt, encoding="utf-8")
                print(f"{path}: rebuilt")
    except (FixtureError, OSError, subprocess.SubprocessError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
