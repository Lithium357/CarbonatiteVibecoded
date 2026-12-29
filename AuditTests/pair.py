"""Run two separate CB1 processes. Never print their pairing codes."""
import base64
import subprocess
import sys

def exchange(command, distinct):
    peers = []
    try:
        for _ in range(2):
            peers.append(subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE))
        codes = [p.stdout.readline() for p in peers]
        if any(len(c.strip()) != 98 or not c.startswith(b'CB1-') for c in codes):
            raise RuntimeError("Missing pairing code")
        endpoints = [base64.urlsafe_b64decode(c.strip()[4:] + b'==')[:6] for c in codes]
        if distinct and endpoints[0][:4] == endpoints[1][:4]:
            raise RuntimeError("Expected separate IPv4 addresses")
        if not distinct and any(e[:4] != bytes([127,0,0,1]) for e in endpoints):
            raise RuntimeError("Expected loopback")
        if endpoints[0] == endpoints[1]:
            raise RuntimeError("Duplicate endpoint")
        for p, code in zip(peers, reversed(codes)):
            p.stdin.write(code)
            p.stdin.flush()
        if any(p.wait(timeout=25) for p in peers):
            raise RuntimeError("Message exchange failed")
        print("PASS: two-way authenticated text and acknowledgements",
              "across distinct LAN addresses" if distinct else "between two local processes")
    finally:
        for p in peers:
            if p.poll() is None:
                p.kill()
            p.wait()

if __name__ == '__main__':
    if sys.argv[1] == '--lan':
        exchange(sys.argv[2:], True)
    else:
        exchange([sys.argv[1], '--peer', '--local'], False)
