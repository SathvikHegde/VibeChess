import os
import subprocess
import sys


def find_first(candidates):
    for path in candidates:
        if os.path.isfile(path) and os.access(path, os.X_OK):
            return path
    return None


def run_tournament():
    print("=== Starting Calibrated Elo Test Tournament ===")

    runner_path = find_first([
        os.path.join("tools", "fastchess", "fastchess-linux-x86-64", "fastchess"),
        os.path.join("tools", "fastchess", "fastchess-windows-x86-64", "fastchess.exe"),
        os.path.join("tools", "fastchess", "fastchess.exe"),
        os.path.join("tools", "fastchess", "fastchess"),
    ])
    stockfish_path = find_first([
        os.path.join("tools", "stockfish_bin", "stockfish", "stockfish-ubuntu-x86-64-avx2"),
        os.path.join("tools", "stockfish_bin", "stockfish", "stockfish-windows-x86-64-avx2.exe"),
        os.path.join("tools", "stockfish", "stockfish-windows-x86-64-avx2.exe"),
    ])
    vibechess_path = find_first([
        os.path.join("build", "engine"),
        os.path.join("build", "Release", "engine.exe"),
        os.path.join("build", "engine.exe"),
    ])
    openings_path = os.path.join("tools", "openings_gauntlet.pgn")
    if not os.path.exists(openings_path):
        openings_path = os.path.join("tools", "openings.pgn")

    if not runner_path or not stockfish_path:
        print("Error: fastchess or Stockfish missing. Run setup_elo_test.py first.")
        sys.exit(1)
    if not vibechess_path:
        print("Error: Could not find VibeChess binary in build/. Build in Release mode first.")
        sys.exit(1)

    concurrency = max(1, os.cpu_count() or 2)
    pgn_out = os.path.join("tools", "gauntlet_results.pgn")
    config_out = os.path.join("tools", "fastchess_config.json")

    cmd = [
        runner_path,
        "-tournament", "gauntlet",
        "-seeds", "1",
        "-engine", f"cmd={os.path.abspath(vibechess_path)}", "name=VibeChess", "option.Threads=1",
        "-engine", f"cmd={os.path.abspath(stockfish_path)}", "name=SF-1800", "option.UCI_LimitStrength=true", "option.UCI_Elo=1800", "option.Threads=1",
        "-engine", f"cmd={os.path.abspath(stockfish_path)}", "name=SF-2000", "option.UCI_LimitStrength=true", "option.UCI_Elo=2000", "option.Threads=1",
        "-engine", f"cmd={os.path.abspath(stockfish_path)}", "name=SF-2200", "option.UCI_LimitStrength=true", "option.UCI_Elo=2200", "option.Threads=1",
        "-engine", f"cmd={os.path.abspath(stockfish_path)}", "name=SF-2400", "option.UCI_LimitStrength=true", "option.UCI_Elo=2400", "option.Threads=1",
        "-engine", f"cmd={os.path.abspath(stockfish_path)}", "name=SF-2600", "option.UCI_LimitStrength=true", "option.UCI_Elo=2600", "option.Threads=1",
        "-each", "proto=uci", "tc=5+0.05",
        "-games", "2", "-rounds", "20", "-repeat",
        "-openings", f"file={openings_path}", "format=pgn", "order=sequential",
        "-concurrency", str(concurrency),
        "-draw", "movenumber=40", "movecount=8", "score=10",
        "-resign", "movecount=4", "score=800",
        "-maxmoves", "200",
        "-ratinginterval", "40",
        "-pgnout", f"file={pgn_out}", "append=false",
        "-config", f"outname={config_out}",
        "-recover",
    ]

    print(f"Runner: {runner_path}")
    print(f"Concurrency: {concurrency} (Threads=1 per engine)")
    print(f"Openings: {openings_path}")
    print(f"Saving PGNs to: {pgn_out}\n")

    process = subprocess.Popen(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1
    )
    try:
        assert process.stdout is not None
        for line in process.stdout:
            if not line.startswith("Warning; Bestmove does not match"):
                print(line.rstrip())
        process.wait()
    except KeyboardInterrupt:
        print("\nTournament cancelled by user.")
        process.terminate()
        process.wait(timeout=10)


if __name__ == "__main__":
    run_tournament()
