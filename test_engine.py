import os
import subprocess
import sys
import time


def find_engine_binary():
    candidates = [
        os.path.join("build", "engine"),
        os.path.join("build", "Release", "engine.exe"),
        os.path.join("build", "engine.exe"),
    ]
    for path in candidates:
        if os.path.isfile(path) and os.access(path, os.X_OK):
            return path
    raise FileNotFoundError(
        "Could not find compiled engine binary. Build first with CMake."
    )


def send(proc, cmd):
    assert proc.stdin is not None
    proc.stdin.write(cmd + "\n")
    proc.stdin.flush()


def read_until(proc, predicate, timeout=10.0):
    assert proc.stdout is not None
    deadline = time.monotonic() + timeout
    lines = []
    while time.monotonic() < deadline:
        line = proc.stdout.readline()
        if not line:
            raise RuntimeError(f"Engine exited unexpectedly (code={proc.poll()})")
        stripped = line.strip()
        lines.append(stripped)
        if predicate(stripped):
            return lines
    raise TimeoutError(f"Timed out waiting for response; got: {lines[-5:]}")


def run_tests():
    engine_path = find_engine_binary()
    print(f"Testing engine: {engine_path}")

    proc = subprocess.Popen(
        [engine_path],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    try:
        # 1. UCI handshake & options
        send(proc, "uci")
        lines = read_until(proc, lambda l: l == "uciok")
        assert any("option name Threads" in l for l in lines)
        assert any("option name Hash" in l for l in lines)
        assert any("option name Clear Hash" in l for l in lines)

        send(proc, "setoption name Threads value 4")
        send(proc, "setoption name Hash value 32")
        send(proc, "setoption name Clear Hash")
        send(proc, "isready")
        read_until(proc, lambda l: l == "readyok")

        # 2. Perft correctness check
        send(proc, "position startpos")
        send(proc, "perft 4")
        lines = read_until(proc, lambda l: l.startswith("perft "))
        assert lines[-1] == "perft 4 197281", f"Unexpected perft: {lines[-1]}"

        # 3. Search returns info + PV + legal move
        send(proc, "position startpos moves e2e4 e7e5")
        send(proc, "go depth 6")
        lines = read_until(proc, lambda l: l.startswith("bestmove "))
        assert any(l.startswith("info depth ") and " pv " in l for l in lines), f"Missing info/pv: {lines}"
        best = lines[-1].split()[1]
        assert len(best) in (4, 5) and best != "0000" and best != "a1a1", f"Bad bestmove: {best}"

        # 4. Async go infinite + stop
        send(proc, "go infinite")
        time.sleep(0.15)
        send(proc, "stop")
        lines = read_until(proc, lambda l: l.startswith("bestmove "), timeout=5.0)
        best = lines[-1].split()[1]
        assert best not in ("0000", "a1a1"), f"Bad stop bestmove: {best}"

        # 5. Checkmate & stalemate return bestmove 0000
        send(proc, "position fen 7k/6Q1/6K1/8/8/8/8/8 b - - 0 1")
        send(proc, "go depth 2")
        lines = read_until(proc, lambda l: l.startswith("bestmove "))
        assert lines[-1] == "bestmove 0000", f"Expected bestmove 0000 on stalemate, got {lines[-1]}"

        send(proc, "position fen rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 1 3")
        send(proc, "go depth 2")
        lines = read_until(proc, lambda l: l.startswith("bestmove "))
        assert lines[-1] == "bestmove 0000", f"Expected bestmove 0000 on mate, got {lines[-1]}"

        # 6. Malformed/short FEN is rejected gracefully without crashing
        send(proc, "position fen 4k3/8/8/8/8/8/4Q3/4K3 w")
        send(proc, "isready")
        read_until(proc, lambda l: l == "readyok")

        send(proc, "position fen not-a-valid-fen")
        lines = read_until(proc, lambda l: "Error: invalid FEN" in l)
        assert lines

        # 7. Castling right without rook does not conjure a rook
        send(proc, "position fen 4k3/8/8/8/8/8/8/4K3 w K - 0 1")
        send(proc, "go depth 2")
        lines = read_until(proc, lambda l: l.startswith("bestmove "))
        assert lines[-1].split()[1] != "e1g1", "Phantom rook castling should be rejected!"

        # 8. Fixed node limit
        send(proc, "position startpos")
        send(proc, "go nodes 5000")
        lines = read_until(proc, lambda l: l.startswith("bestmove "))
        assert lines[-1].split()[1] not in ("0000", "a1a1")

        # 9. Clean exit
        send(proc, "quit")
        rc = proc.wait(timeout=5.0)
        assert rc == 0, f"Non-zero exit code: {rc}"
        assert not os.path.exists("vibe_uci.log"), "Engine should not create vibe_uci.log unconditionally!"
        print("All engine tests passed.")
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=5.0)


if __name__ == "__main__":
    run_tests()
