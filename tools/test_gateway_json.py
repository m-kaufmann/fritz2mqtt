"""Test gateway JSON against ArduinoJson from an existing ESPHome build."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
library = root / "firmware/.esphome/build/fritz2mqtt/managed_components/bblanchon__arduinojson/src"
if not library.is_dir():
    raise SystemExit("Run esphome compile firmware/esp32.yaml first")
with tempfile.TemporaryDirectory() as folder:
    path = Path(folder)
    stub = path / "esphome/components/json/json_util.h"
    stub.parent.mkdir(parents=True)
    stub.write_text("""#pragma once
#include <functional>
#include <string>
#include <ArduinoJson.h>
namespace esphome::json {
using json_build_t = std::function<void(JsonObject)>;
inline ArduinoJson::Allocator *heap_json_allocator() {
 return ArduinoJson::detail::DefaultAllocator::instance();
}
}
""")
    binary = path / "json-test"
    subprocess.run(["clang++", "-std=c++17", "-fsanitize=address,undefined",
                    "-I", str(path), "-I", str(library), "-I", str(root / "components/fritzbox_aha"),
                    str(root / "tests/gateway_json_test.cpp"), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
