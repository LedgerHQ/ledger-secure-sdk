#!/usr/bin/env python3
# Compile the app with MEMORY_PROFILING=1 and feed the speculos output to this script :
# pytest --device nanosp -s -k my_special_test 2>&1 | ./valground.py
# A saved log, even from a split run, is read with a redirection to get its total test count:
# ./valground.py < pytest-logs.log

import re
import sys
from argparse import ArgumentParser, Namespace, ArgumentDefaultsHelpFormatter, RawDescriptionHelpFormatter
from typing import Optional, TextIO


# ===============================================================================
#          Summary class
# ===============================================================================
class GlobalSummary:
    max_size: int
    code_location: str

    def __init__(self):
        self.max_size = 0

    def update(self, size: int):
        self.max_size = max(size, self.max_size)

    def summary(self):
        print(f"\n{COLORS['fg_red']}{COLORS['bg_white']}=== Global ==={COLORS['all_reset']}")
        print(f"{COLORS['fg_yellow']}Higher Max overtime = {self.max_size} bytes{COLORS['all_reset']}\n")


# ===============================================================================
#          Allocation class
# ===============================================================================
class Allocation:
    size: int
    code_location: str

    def __init__(self, size: int, code_location: str):
        self.size = size
        self.code_location = code_location


# ===============================================================================
#          Memory class
# ===============================================================================
class Memory:
    allocs: dict[Allocation]
    persists: dict[Allocation]
    allocd_overtime: int
    allocd_max: int
    allocd_current: int
    alloc_count: int
    addr: int
    size: int
    test_name: str
    test_id: int
    free_errors: list[str]

    # A test can span several heap resets; its header is printed only once.
    printed_test_id: Optional[int] = None

    def __init__(self, addr: int, size: int, test_name: str, test_id: int) -> None:
        self.allocs = {}
        self.persists = {}
        self.allocd_overtime = 0
        self.allocd_max = 0
        self.allocd_current = 0
        self.alloc_count = 0
        self.addr = addr
        self.size = size
        self.test_name = test_name
        self.test_id = test_id
        self.free_errors = []

    def alloc(self, ptr: int, size: int, code_loc: str, persist: bool) -> None:
        if persist:
            self.persists[ptr] = Allocation(size, code_loc)
        else:
            self.allocs[ptr] = Allocation(size, code_loc)
        self.allocd_current += size
        self.allocd_max = max(self.allocd_max, self.allocd_current)
        self.allocd_overtime += size
        self.alloc_count += 1

    def free(self, ptr: int, code_loc: str) -> None:
        if ptr not in self.allocs and ptr not in self.persists:
            self.free_errors.append(code_loc)
            return
        if ptr in self.allocs:
            self.allocd_current -= self.allocs[ptr].size
            del self.allocs[ptr]
        else:
            self.allocd_current -= self.persists[ptr].size
            del self.persists[ptr]

    def summary(self, quiet: bool = False, reclaimed_by_reset: bool = False) -> bool:
        # Print the test name on its first segment only, not on a trailing empty one left by a
        # post-test heap reset.
        show_name = bool(self.test_name and self.test_id != Memory.printed_test_id)

        # Leading blank line is a separator before the report. In quiet mode a segment with nothing
        # to show (no name, no free error, no leak) prints nothing at all, so skip the separator
        # too -- otherwise the empty segments left by in-test/post-test heap resets pile up blanks.
        if not quiet or show_name or self.free_errors or self.allocs:
            print("")

        if show_name:
            print(f"{COLORS['fg_blue']}{COLORS['bg_white']}{self.test_name}{COLORS['all_reset']}")
            Memory.printed_test_id = self.test_id

        if len(self.free_errors) == 0:
            if not quiet:
                print(f"{COLORS['fg_green']}No memory free errors detected, congrats!{COLORS['all_reset']}")
        else:
            print(f"{COLORS['fg_red']}Free without malloc, or double free detected:")
            for code_loc in self.free_errors:
                print(f"- {code_loc}")
            print(f"{COLORS['all_reset']}", end='')

        if len(self.allocs) == 0:
            if not quiet:
                print(f"{COLORS['fg_green']}No memory leak detected, congrats!{COLORS['all_reset']}")
        else:
            if reclaimed_by_reset:
                # An in-test "init" reset the whole heap in bulk, so these still-live allocations
                # were freed by mem_utils_reset_app_heap() -> warning, not a failure.
                print(f"{COLORS['fg_yellow']}Memory leaks (warning, reclaimed by heap reset):")
            else:
                # Final summary, or a new test started without the previous one cleaning up:
                # these allocations are a genuine leak, fails.
                print(f"{COLORS['fg_red']}Memory leaks:")
            for addr, info in self.allocs.items():
                print("- [0x%.08x] %u bytes from %s" % (addr,
                                                        info.size,
                                                        info.code_location))
            print(f"{COLORS['all_reset']}", end='')

        global_summary.update(self.allocd_max)
        if not quiet:
            print("=== Summary ===")
            print("Total overtime = %u bytes" % (self.allocd_overtime))
            used_percentage = self.allocd_max / self.size * 100
            info_str = f"Max overtime = {self.allocd_max} bytes ({used_percentage:.02f}% full)"
            if used_percentage > 90:
                print(f"{COLORS['fg_yellow']}{info_str}{COLORS['all_reset']}")
            else:
                print(info_str)
            print("Allocations = %u" % (self.alloc_count))
            if len(self.persists) > 0:
                print(f"{COLORS['fg_yellow']}Persistent memory allocations:")
                for addr, info in list(self.persists.items()):
                    print(f"- {info.size} bytes from {info.code_location}")
                    del self.persists[addr]
                print(f"{COLORS['all_reset']}", end='')

        # Free errors (free without malloc / double free) always fail. Leaks fail at the final
        # summary and at a test boundary (a new test had to reset the heap to reclaim them); leaks
        # seen at an in-test "init" are reclaimed by that bulk reset and are warnings only.
        ok = len(self.free_errors) == 0
        if not reclaimed_by_reset:
            ok = ok and len(self.allocs) == 0
        return ok


# ===============================================================================
#          Init colors
# ===============================================================================
def init_colors(enable_colors: bool) -> dict[str, str]:
    """Initialize color variables based on colorama availability

    ARGS:
        enable_colors (bool): Flag to enable or disable colors
    """
    colors = {
        'fg_green': '',
        'fg_red': '',
        'all_reset': '',
        'fg_yellow': '',
        'fg_blue': '',
        'bg_white': ''
    }

    if enable_colors:
        try:
            import colorama
            colorama.init()  # Initialize colorama
            colors.update({
                'fg_green': colorama.Fore.GREEN,
                'fg_red': colorama.Fore.RED,
                'all_reset': colorama.Fore.RESET + colorama.Back.RESET,
                'fg_yellow': colorama.Fore.YELLOW,
                'fg_blue': colorama.Fore.BLUE,
                'bg_white': colorama.Back.WHITE
            })
        except ImportError:
            print("To use colors, please install colorama: pip install colorama")

    return colors


# ===============================================================================
#          Parameters
# ===============================================================================
class CustomFormatter(ArgumentDefaultsHelpFormatter, RawDescriptionHelpFormatter):
    """Custom formatter that combines ArgumentDefaultsHelpFormatter and RawDescriptionHelpFormatter"""
    pass

def init_parser() -> Namespace:
    """Initialize the argument parser for command line arguments"""
    epilog = "Compile the app with MEMORY_PROFILING=1 and feed the speculos output to this script.\n"
    epilog += "Example usage: pytest --device nanosp -s -k my_special_test 2>&1 | ./valground.py"
    epilog += "\nSaved log (total of split runs): ./valground.py < pytest-logs.log"
    epilog += "\nWith a pipe, progress is relative to each split group."
    parser = ArgumentParser(description="Analyze memory allocations to determine leaks.",
                            formatter_class=CustomFormatter,
                            epilog=epilog)
    parser.add_argument("--quiet", "-q", action='store_true', help="Quiet logs to minimum.")
    parser.add_argument("--colors", "-c", action='store_true', help="Enable colored output.")
    return parser.parse_args()


# A pytest node ID whose test name starts with "test"; the short summary prefixes it with an outcome.
TEST_LINE_RE = re.compile(
    r"^(?!(?:PASSED|FAILED|ERROR|SKIPPED|XFAIL(?:ED)?|XPASS(?:ED)?) )"
    r"(?=\S)[^:\r\n]+?\.py::(?:[^\s:\[]+::)*test[^\s:\[]*(?:\[.*?\])?(?=\s|$)"
)
COLLECTED_RE = re.compile(
    r"^(?:collecting \.\.\. )?collected (\d+) items?"
    r"(?: / \d+ errors?)?"
    r"(?: / \d+ deselected)?"
    r"(?: / \d+ skipped)?"
    r"(?: / (\d+) selected)?$"
)


def selected_tests(line: str) -> Optional[int]:
    match = COLLECTED_RE.fullmatch(line)
    if match is None:
        return None
    return int(match.group(2) or match.group(1))


def count_selected_tests(stream: TextIO) -> Optional[int]:
    """Total of tests selected by every pytest run of a seekable input, None otherwise.

    A split run logs one collection summary per group: the total is their sum.
    """
    if not stream.seekable():
        return None
    start = stream.tell()
    total = None
    for line in stream:
        count = selected_tests(line.rstrip())
        if count is not None:
            total = (total or 0) + count
    stream.seek(start)
    return total


# ===============================================================================
#          Main entry
# ===============================================================================
def main() -> None:
    mem: Optional[Memory] = None

    # Arguments parsing
    # -----------------
    args = init_parser()

    # Initialize colors once at module level
    global COLORS
    COLORS = init_colors(args.colors)

   # Processing
    # ----------
    ret_code = 0
    testnb = 0
    test_name = ""
    total = count_selected_tests(sys.stdin)
    group_start = 0
    nb_tests = total
    for line in sys.stdin:
        line = line.rstrip()

        count = selected_tests(line)
        if count is not None:
            print(line.removeprefix("collecting ... "))
            if total is None:
                group_start = testnb
                nb_tests = count
            continue
        test = TEST_LINE_RE.match(line)
        if test is not None:
            testnb += 1
            denominator = nb_tests if nb_tests is not None else "?"
            test_name = f"[{testnb - group_start}/{denominator}] - {test.group()}"
            continue

        scheme = "seproxyhal: printf: "
        if line.startswith(scheme):
            line = line[len(scheme):]
            scheme = "==MP "
            if line.startswith(scheme):
                line = line[len(scheme):]
                words = line.split(";")
                assert len(words) > 2

                if words[0] == "init":
                    # An "init" resets the app heap. If it happens within the current test, the
                    # previous segment's still-live allocations were reclaimed in bulk by that
                    # reset -> warning only. If a new test has started since this Memory was
                    # created, the previous test's allocations were never cleaned
                    # up by that test and only survive thanks to this new test's reset -> genuine
                    # leak, fail.
                    if mem is not None:
                        reclaimed_by_reset = mem.test_id == testnb
                        if mem.summary(args.quiet, reclaimed_by_reset) is False:
                            ret_code = 1
                    mem = Memory(int(words[1], base=0), int(words[2], base=0), test_name, testnb)
                elif words[0] in ("alloc", "persist"):
                    addr = int(words[2], base=0)
                    # A failed allocation (out of memory) may be logged with address 0x0; it is not
                    # a live allocation and has nothing to free, so skip it to avoid a phantom leak.
                    if addr != 0:
                        mem.alloc(addr, int(words[1], base=0), words[3], words[0] == "persist")
                elif words[0] == "free":
                    mem.free(int(words[1], base=0), words[2])
                else:
                    assert False

    if mem is None:
        print(f"{COLORS['fg_red']}No memory profiling was found.{COLORS['all_reset']}")
    else:
        if mem.summary(args.quiet) is False:
            ret_code = 1
        global_summary.summary()
    sys.exit(ret_code)


global_summary = GlobalSummary()

if __name__ == "__main__":
    main()
