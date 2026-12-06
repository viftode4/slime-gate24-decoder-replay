"""Check the bitset bucket against exhaustive triples on standard matrices."""
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "ml-audit"))
from run import BASE, NAMES, observations, systematic_code


if __name__ == "__main__":
    binary = Path(sys.argv[1]).resolve()
    for name in NAMES:
        code = systematic_code(BASE / (name + ".json"))
        for index, snr in enumerate((1.0, 2.0)):
            header, samples = observations(code, 3417198 + index, snr, 128)
            data = [f"{word:x} " + " ".join(map(str, llrs)) for word, llrs in samples]
            result = subprocess.run([binary], input="\n".join([*header, *data, ""]),
                                    text=True, capture_output=True, check=True)
            print(name, snr, result.stdout.strip())
