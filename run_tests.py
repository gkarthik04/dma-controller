"""Build the design with Icarus Verilog and run all cocotb tests."""
import sys
from pathlib import Path

from cocotb_tools.runner import get_results, get_runner

root = Path(__file__).resolve().parent
sys.path.insert(0, str(root / "tb"))

runner = get_runner("icarus")
runner.build(sources=sorted((root / "rtl").glob("*.v")), hdl_toplevel="top",
             build_dir=root / "build", always=True, timescale=("1ns", "1ns"))
results = runner.test(hdl_toplevel="top", test_module="test_dma",
                      build_dir=root / "build", test_dir=root / "build", seed=1234)
total, failed = get_results(results)
sys.exit(1 if failed else 0)
