import urllib.request
import zipfile
import os
import certifi
import ssl

def download_and_extract(url, extract_to):
    print(f"Downloading {url}...")
    zip_path = "temp.zip"
    
    # We use certifi to gracefully handle SSL across environments
    context = ssl.create_default_context(cafile=certifi.where())
    
    try:
        with urllib.request.urlopen(url, context=context) as response, open(zip_path, 'wb') as out_file:
            out_file.write(response.read())
            
        print("Extracting...")
        with zipfile.ZipFile(zip_path, 'r') as zip_ref:
            zip_ref.extractall(extract_to)
            
        os.remove(zip_path)
        print("Done!\n")
    except Exception as e:
        print(f"Failed to download/extract: {e}")

def create_opening_book():
    print("Generating basic opening book (openings.pgn)...")
    pgn_content = """
[Event "Basic Opening"]
[Site "Local"]
[Date "????.??.??"]
[Round "?"]
[White "?"]
[Black "?"]
[Result "*"]

1. e4 e5 *

[Event "Basic Opening"]
[Site "Local"]
[Date "????.??.??"]
[Round "?"]
[White "?"]
[Black "?"]
[Result "*"]

1. d4 d5 *

[Event "Basic Opening"]
[Site "Local"]
[Date "????.??.??"]
[Round "?"]
[White "?"]
[Black "?"]
[Result "*"]

1. c4 e5 *

[Event "Basic Opening"]
[Site "Local"]
[Date "????.??.??"]
[Round "?"]
[White "?"]
[Black "?"]
[Result "*"]

1. Nf3 Nf6 *
"""
    with open("tools/openings.pgn", "w") as f:
        f.write(pgn_content.strip())
    print("Done!\n")

if __name__ == "__main__":
    print("=== Chess Elo Testing Environment Setup ===")
    
    # Needs certifi for SSL download verification
    try:
        import certifi
    except ImportError:
        print("Installing python certifi for safe downloads...")
        os.system("python -m pip install certifi")
        import certifi
        
    os.makedirs("tools", exist_ok=True)
    
    # Download CuteChess-cli (The tournament manager)
    cutechess_url = "https://github.com/cutechess/cutechess/releases/download/1.3.1/cutechess-1.3.1-win64.zip"
    download_and_extract(cutechess_url, "tools/cutechess")
    
    # Download Stockfish 16.1 (The benchmark opponent)
    stockfish_url = "https://github.com/official-stockfish/Stockfish/releases/download/sf_16.1/stockfish-windows-x86-64-avx2.zip"
    download_and_extract(stockfish_url, "tools/stockfish")

    # Generate an opening suite to ensure varied games
    create_opening_book()
    
    print("\nEnvironment Setup Complete!")
    print("You can now run 'python run_elo_test.py' to launch the gauntlet!")
