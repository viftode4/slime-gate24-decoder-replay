"""Append comparator arms to the frozen, independently replayable harnesses."""
import argparse
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
FIRST = HERE.parent
GATE = FIRST / "bp-osd" / "stronger"
UCI = FIRST / "uci-grand"
LCOSD = FIRST.parent / "lcosd-lazy" / "bp-osd" / "stronger"

HEADERS = '#include "grand.hpp"\n#include "elimination.hpp"\n#include "segmented.hpp"'


def replace(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"Expected exactly one copy of {old!r}")
    return source.replace(old, new)


def gate_source(ablation=False):
    source = (GATE / "frontier.cpp").read_text()
    source = replace(source, '#include "zero.hpp"', '#include "zero.hpp"\n' + HEADERS)
    labels = '"extended_zero", "orbgrand", "partial", "segmented", "segmented8", "segment_local8"' + (', "gate16", "gate24"' if ablation else '')
    source = replace(source, '"extended_zero"}', labels + '}')
    source = replace(source, '    std::vector<int> llr(n);', '''    std::vector<int> llr(n);
    const auto orb_setup = cpu_ns();
    const Basis canonical(code, Frame(code, llr));
    const bool even = std::none_of(canonical.moves.begin(), canonical.moves.end(),
                                   [](Word move) { return parity(move); });
    const auto orb_charge = (cpu_ns() - orb_setup + frames - 1) / frames;
    const auto segmented_setup = cpu_ns();
    const SegmentedOrb<> segmentation(code, 0);
    const auto segmented_charge = (cpu_ns() - segmented_setup + frames - 1) / frames;
    const auto segment8_setup = cpu_ns();
    const SegmentedOrb<3> segmentation8(code, 0);
    const auto segment8_charge = (cpu_ns() - segment8_setup + frames - 1) / frames;
    const auto local_setup = cpu_ns();
    const SegmentedOrb<3, true> local8(code, 0);
    const auto local_charge = (cpu_ns() - local_setup + frames - 1) / frames;
    std::cerr << "Segment constraints (4/8/local) " << segmentation.constraints() << ' '
              << segmentation8.constraints() << ' ' << local8.constraints() << '\\n';''')
    source = replace(source, '            const auto charge = shared_charge;', '''            auto charge = shared_charge;
            if (arm == 3 || arm == 4) charge += orb_charge;
            if (arm == 5) charge += segmented_charge;
            if (arm == 6) charge += segment8_charge;
            if (arm == 7) charge += local_charge;''')
    source = replace(source, 'const auto deadline = start + 255000 - charge;',
                     'const auto deadline = start + (arm < 3 ? 255000 : arm >= 8 ? std::min<int64_t>(255000, limits[arm]) : limits[arm]) - charge;')
    gates = '''                } else if (arm >= 8) {
                    answer = bounded_osd(frame, Basis(code, frame), n, deadline, true,
                                         scale, arm == 8 ? 16 : 24, true, original);
''' if ablation else ""
    return replace(source, '                } else {\n                    answer = bounded_osd', gates + '''                } else if (arm == 3) {
                    answer = orbgrand(code, frame, even, 0, deadline);
                } else if (arm == 4) {
                    answer = elimination_orb(code, frame, even, 0, deadline);
                } else if (arm == 5) {
                    answer = segmentation.decode(code, frame, deadline);
                } else if (arm == 6) {
                    answer = segmentation8.decode(code, frame, deadline);
                } else if (arm == 7) {
                    answer = local8.decode(code, frame, deadline);
                } else {
                    answer = bounded_osd''')


def uci_source(soft_lcosd=False, projected_ablation=False):
    source = (UCI / "hybrid.cpp").read_text()
    source = replace(source, '#include "grand.hpp"', HEADERS)
    source = replace(source, 'orb_arm, scl4_dai, arms', 'orb_arm, scl4_dai, partial, segmented, segmented8, segment_local8, arms')
    source = replace(source, 'argc != 6', 'argc != 10')
    source = replace(source, '"orbgrand", "scl4_dai"}', '"orbgrand", "scl4_dai", "partial", "segmented", "segmented8", "segment_local8"}')
    source = replace(source, '    mipp::vector<float> aligned(n);', '''    const auto segmented_setup = cpu_ns();
    const SegmentedOrb<> segmentation(code, fixed_zero);
    const auto segmented_charge = (cpu_ns() - segmented_setup + frames - 1) / frames;
    const auto segment8_setup = cpu_ns();
    const SegmentedOrb<3> segmentation8(code, fixed_zero);
    const auto segment8_charge = (cpu_ns() - segment8_setup + frames - 1) / frames;
    const auto local_setup = cpu_ns();
    const SegmentedOrb<3, true> local8(code, fixed_zero);
    const auto local_charge = (cpu_ns() - local_setup + frames - 1) / frames;
    std::cerr << "Segment constraints (4/8/local) " << segmentation.constraints() << ' '
              << segmentation8.constraints() << ' ' << local8.constraints() << '\\n';
    mipp::vector<float> aligned(n);''')
    source = replace(source, 'if (arm == orb_arm) charge += orb_charge;', '''if (arm == orb_arm || arm == partial) charge += orb_charge;
            if (arm == segmented) charge += segmented_charge;
            if (arm == segmented8) charge += segment8_charge;
            if (arm == segment_local8) charge += local_charge;''')
    source = replace(source, '                } else if (arm == projected) {', '''                } else if (arm >= partial) {
                    const Frame frame(code, llr);
                    const auto deadline = time + limits[arm] - charge;
                    if (arm == partial) {
                        word ^= elimination_orb(code, frame, even_code, fixed_zero, deadline).correction;
                    } else if (arm == segmented) {
                        word ^= segmentation.decode(code, frame, deadline).correction;
                    } else if (arm == segmented8) {
                        word ^= segmentation8.decode(code, frame, deadline).correction;
                    } else {
                        word ^= local8.decode(code, frame, deadline).correction;
                    }
                } else if (arm == projected) {''')
    if not (soft_lcosd or projected_ablation):
        return source

    source = replace(source, '#include "segmented.hpp"', '#include "segmented.hpp"\n#include "lcosd.hpp"')
    source = replace(source, 'segmented8, segment_local8, arms', 'segmented8, segment_local8, lc2, lc4, arms')
    source = replace(source, 'argc != 10', 'argc != 12')
    source = replace(source, '"segmented8", "segment_local8"}', '"segmented8", "segment_local8", "lc2", "lc4"}')
    source = replace(source, '                } else if (arm >= partial) {', '''                } else if (arm == lc2 || arm == lc4) {
                    const auto frame = search_frame();
                    const Basis basis(code, frame);
                    const auto deadline = time + limits[arm] - charge;
                    const auto answer = arm == lc2 ? lc_osd<2>(frame, basis, n, scale, deadline)
                                                   : lc_osd<4>(frame, basis, n, scale, deadline);
                    word ^= answer.correction;
                } else if (arm >= partial) {''')
    if not projected_ablation:
        return source

    source = replace(source, 'lc2, lc4, arms', 'lc2, lc4, gate16, gate24, gate24_short, arms')
    source = replace(source, 'argc != 12', 'argc != 15')
    source = replace(source, '"lc2", "lc4"}', '"lc2", "lc4", "gate16", "gate24", "gate24_short"}')
    source = replace(source, '\n}\n}\n\nint main', '''
}

void short_projected_search(const Frame& frame, const Basis& basis, Word center,
                            const CostTable& scorer, const QuantizedBound& bound,
                            int64_t deadline, Answer& best, double) {
    projected_triples(frame, basis, center, scorer, bound,
                      std::min(deadline, cpu_ns() + 16000), best);
}
}

int main''')
    return replace(source, '                } else if (arm == lc2 || arm == lc4) {', '''                } else if (arm >= gate16) {
                    const auto frame = search_frame();
                    const Basis basis(code, frame);
                    const auto deadline = time + std::min(projected_ns, limits[arm]) - charge;
                    const int gate = arm == gate16 ? 16 : 24;
                    const auto search = arm == gate24_short ? short_projected_search : projected_search;
                    word ^= bounded_osd(frame, basis, n, deadline, true, scale, gate, true, search).correction;
                } else if (arm == lc2 || arm == lc4) {''')


def build(output, aff, library, soft_lcosd=False, projected_ablation=False):
    flags = ["g++", "-std=c++20", "-O3", "-march=native", "-pthread", f"-I{HERE}", f"-I{UCI}"]
    with tempfile.TemporaryDirectory() as temp:
        temp = Path(temp)
        gate = temp / "gate.cpp"
        gate.write_text(gate_source(projected_ablation))
        subprocess.run([*flags, f"-I{GATE}", gate, "-o", output / "gate"], check=True)
        if aff is None:
            return

        subprocess.run(["python3", FIRST / "uci-rate-matched" / "derive-ordered.py", temp], check=True)
        hybrid = temp / "hybrid.cpp"
        hybrid.write_text(uci_source(soft_lcosd, projected_ablation))
        includes = ["include", "lib/MIPP/include", "lib/streampu/include",
                    "lib/streampu/lib/rang/include", "lib/streampu/lib/json/include"]
        sources = ["Tools/Code/Polar/Pattern_polar_parser.cpp", "Tools/Code/Polar/fb_assert.cpp",
                   "Module/Decoder/Decoder.cpp"]
        subprocess.run([*flags, f"-I{temp}", f"-I{LCOSD}", f"-I{FIRST / 'production-comparator' / 'signed-zero'}",
                        *(f"-I{aff / name}" for name in includes), *(aff / "src" / name for name in sources),
                        hybrid, library, "-o", output / "uci"], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--aff", type=Path)
    parser.add_argument("--library", type=Path)
    parser.add_argument("--soft-lcosd", action="store_true", help="add soft LC-OSD to the UCI binary")
    parser.add_argument("--projected-ablation", action="store_true", help="add LC-OSD and projected search ablations")
    args = parser.parse_args()
    if bool(args.aff) != bool(args.library):
        parser.error("--aff and --library must be supplied together")
    if (args.soft_lcosd or args.projected_ablation) and not args.aff:
        parser.error("UCI comparator options require --aff and --library")
    args.output.mkdir(parents=True, exist_ok=True)
    build(args.output, args.aff, args.library, args.soft_lcosd, args.projected_ablation)
