import subprocess
import os
import sys

def run_tournament():
    print("=== Starting Elo Test Tournament ===")
    
    # Paths to the executables
    cutechess_cli = os.path.join("tools", "cutechess", "cutechess-cli.exe")
    stockfish_path = os.path.join("tools", "stockfish", "stockfish-windows-x86-64-avx2.exe")
    vibechess_path = os.path.join("build", "Release", "engine.exe")
    openings_path = os.path.join("tools", "openings.pgn")
    
    # Path fallbacks for different build setups
    if not os.path.exists(vibechess_path):
        vibechess_path = os.path.join("build", "engine.exe") # Ninja / MSVC format
        
    # Verify files
    if not os.path.exists(cutechess_cli) or not os.path.exists(stockfish_path):
        print("Error: Cutechess or Stockfish missing. Please run setup_elo_test.py first.")
        sys.exit(1)
        
    if not os.path.exists(vibechess_path):
        print(f"Error: Could not find our engine at {vibechess_path}.")
        print("Make sure you have successfully built the project in Release mode.")
        sys.exit(1)

    print("Engine 1: VibeChess")
    print("Engine 2: Stockfish Level 0 (~1300 ELO)")
    print("Engine 3: Stockfish Level 2 (~1500 ELO)")
    print("Engine 4: Stockfish Level 5 (~1800 ELO)")
    print("\nRunning an expanded Gauntlet match against all levels! This will take a few minutes...")
    print("------------------------------------------------------------------\n")

    cmd = [
        cutechess_cli,
        "-tournament", "gauntlet",
        "-engine", "cmd=" + vibechess_path, "name=VibeChess", "proto=uci",
        "-engine", "cmd=" + stockfish_path, "name=SF-Lv0", "proto=uci", "option.Skill Level=0", "option.MultiPV=1",
        "-engine", "cmd=" + stockfish_path, "name=SF-Lv2", "proto=uci", "option.Skill Level=2", "option.MultiPV=1",
        "-engine", "cmd=" + stockfish_path, "name=SF-Lv5", "proto=uci", "option.Skill Level=5", "option.MultiPV=1",
        "-each", "tc=10+0.1",  # 10s base time so Stockfish is forced to move quickly and doesn't think forever
        "-games", "2", "-rounds", "20", "-repeat", # 40 games against EACH opponent (120 games total)
        "-openings", f"file={openings_path}", "format=pgn", "order=random",
        "-concurrency", "4", # Use 4 CPU threads to play matches in parallel
        "-ratinginterval", "10" # Print the calculated ELO rating every 10 games!
    ]
    
    # Run the tournament and stream the live output directly to the console
    try:
        process = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
        
        for line in process.stdout:
            print(line.strip())
            
        process.wait()
    except KeyboardInterrupt:
        print("Tournament cancelled by user.")
        process.terminate()

if __name__ == "__main__":
    run_tournament()
