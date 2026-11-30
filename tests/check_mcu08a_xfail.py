"""MCU-08A-L1: distinguish known safety failure from harness errors.
A green CTest XFAIL means reproduction, NOT safety compliance.
"""
import subprocess
import sys

def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: check_mcu08a_xfail.py EXECUTABLE CASE")
    r = subprocess.run([sys.argv[1], sys.argv[2]], text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       timeout=10, check=False)
    if r.returncode != 42 or "MCU08A_KNOWN_RACE:" not in r.stdout:
        print(f"UNEXPECTED: {sys.argv[2]} exited {r.returncode}, expected 42 and known-race marker")
        print(r.stdout)
        print(r.stderr)
        return 1
    print("XFAIL: known emergency-stop race reproduced, NOT safety compliant")
    print(r.stdout.strip())
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
