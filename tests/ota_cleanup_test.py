"""Execute the vendored non-200 OTA failure branch against counted handles."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "components/http_request/ota/ota_http_request.cpp").read_text()
start = source.index("  if (container == nullptr || container->status_code != HTTP_STATUS_OK)")
end = source.index("  // we will compute MD5", start)
branch = source[start:end]
harness = """
#include <memory>
#include <cassert>
#include <iostream>
constexpr int HTTP_STATUS_OK=200,OTA_CONNECTION_ERROR=1;
int handles=0;
struct Container {
 int status_code;
 explicit Container(int status):status_code(status){++handles;}
 void end(){--handles;}
};
int probe(std::shared_ptr<Container> container) {
BRANCH
 container->end();return 0;
}
int main() {
 assert(probe(nullptr)==OTA_CONNECTION_ERROR);
 for(int i=0;i<5;++i)assert(probe(std::make_shared<Container>(503))==OTA_CONNECTION_ERROR);
 assert(handles==0);
 assert(probe(std::make_shared<Container>(200))==0 && handles==0);
 std::cout<<"PASS: non-200 OTA cleanup, null response and successful response\\n";
}
""".replace("BRANCH", branch)
with tempfile.TemporaryDirectory() as folder:
    path = Path(folder)
    (path / "ota.cpp").write_text(harness)
    subprocess.run(["clang++", "-std=c++17", "-fsanitize=address,undefined",
                    str(path / "ota.cpp"), "-o", str(path / "ota")], check=True)
    subprocess.run([str(path / "ota")], check=True)
