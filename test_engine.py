import subprocess
import time

p = subprocess.Popen(["build/Release/engine.exe"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

def send(cmd):
    print("SEND:", cmd)
    p.stdin.write(cmd + "\n")
    p.stdin.flush()

send("uci")
send("isready")

time.sleep(0.5)

# read pending output
while True:
    try:
        line = p.stdout.readline()
        if line:
            print("RECV:", line.strip())
            if "readyok" in line:
                break
    except:
        send("isready")
    
    # Enable Lazy SMP!
    send("setoption name Threads value 4")
    
    send("position startpos moves e2e4 e7e5")
send("go movetime 500")

time.sleep(1)
while True:
    line = p.stdout.readline()
    if line:
        print("RECV:", line.strip())
        if "bestmove" in line:
            break
            
send("quit")
p.wait()
print("Done!")
