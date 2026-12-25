import os
import platform
import shutil
import ssl
import tarfile
import tempfile
import urllib.request
import zipfile


def create_ssl_context():
    try:
        import certifi
        return ssl.create_default_context(cafile=certifi.where())
    except ImportError:
        return ssl.create_default_context()


def download_and_extract(url, extract_to, timeout=60):
    print(f"Downloading {url}...")
    os.makedirs(extract_to, exist_ok=True)
    ctx = create_ssl_context()
    suffix = ".tar" if url.endswith(".tar") else ".zip"

    with tempfile.NamedTemporaryFile(suffix=suffix, delete=False) as tmp:
        tmp_path = tmp.name

    try:
        with urllib.request.urlopen(url, context=ctx, timeout=timeout) as response, open(tmp_path, "wb") as out_file:
            shutil.copyfileobj(response, out_file)

        print(f"Extracting into {extract_to}...")
        if suffix == ".tar":
            with tarfile.open(tmp_path, "r:*") as tar_ref:
                tar_ref.extractall(extract_to, filter="data")
        else:
            with zipfile.ZipFile(tmp_path, "r") as zip_ref:
                zip_ref.extractall(extract_to)
        print("Done!\n")
    finally:
        if os.path.exists(tmp_path):
            os.remove(tmp_path)


def create_opening_book(path="tools/openings_gauntlet.pgn"):
    print(f"Generating diverse opening suite ({path})...")
    openings = [
        "1. e4 e5 2. Nf3 Nc6 3. Bb5 a6 *",
        "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 *",
        "1. e4 c5 2. Nf3 d6 3. d4 cxd4 *",
        "1. e4 c5 2. Nf3 Nc6 3. Bb5 g6 *",
        "1. e4 e6 2. d4 d5 3. Nc3 Nf6 *",
        "1. e4 c6 2. d4 d5 3. Nc3 dxe4 *",
        "1. e4 e5 2. Nf3 Nf6 3. Nxe5 d6 *",
        "1. e4 d6 2. d4 Nf6 3. Nc3 g6 *",
        "1. e4 d5 2. exd5 Qxd5 3. Nc3 Qa5 *",
        "1. e4 e5 2. Nf3 Nc6 3. d4 exd4 *",
        "1. d4 d5 2. c4 e6 3. Nc3 Nf6 *",
        "1. d4 d5 2. c4 c6 3. Nf3 Nf6 *",
        "1. d4 Nf6 2. c4 g6 3. Nc3 Bg7 *",
        "1. d4 Nf6 2. c4 e6 3. Nc3 Bb4 *",
        "1. d4 Nf6 2. c4 e6 3. Nf3 b6 *",
        "1. d4 d5 2. Bf4 Nf6 3. e3 c5 *",
        "1. d4 f5 2. c4 Nf6 3. g3 e6 *",
        "1. c4 e5 2. Nc3 Nf6 3. Nf3 Nc6 *",
        "1. c4 c5 2. Nf3 Nc6 3. d4 cxd4 *",
        "1. Nf3 d5 2. d4 Nf6 3. c4 e6 *",
    ]
    blocks = [
        f'[Event "Opening {i}"]\n[Result "*"]\n\n{moves}'
        for i, moves in enumerate(openings, start=1)
    ]
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n\n".join(blocks) + "\n")
    print("Done!\n")


def main():
    print("=== Chess Elo Testing Environment Setup ===")
    os.makedirs("tools", exist_ok=True)

    system = platform.system().lower()
    if system == "windows":
        fastchess_url = "https://github.com/Disservin/fastchess/releases/latest/download/fastchess-windows-x86-64.zip"
        stockfish_url = "https://github.com/official-stockfish/Stockfish/releases/download/sf_16.1/stockfish-windows-x86-64-avx2.zip"
    elif system == "linux":
        fastchess_url = "https://github.com/Disservin/fastchess/releases/latest/download/fastchess-linux-x86-64.tar"
        stockfish_url = "https://github.com/official-stockfish/Stockfish/releases/download/sf_16.1/stockfish-ubuntu-x86-64-avx2.tar"
    else:
        raise RuntimeError(f"Unsupported OS for prebuilt downloads: {system}")

    download_and_extract(fastchess_url, os.path.join("tools", "fastchess"))
    download_and_extract(stockfish_url, os.path.join("tools", "stockfish_bin"))
    create_opening_book()

    print("Environment Setup Complete!")
    print("You can now run 'python3 run_elo_test.py' to launch the gauntlet.")


if __name__ == "__main__":
    main()
