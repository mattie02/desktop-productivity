#include <cassert>
#include <string>
#include <vector>
#include "line_framer.h"

int main() {
    LineFramer<32> framer;
    std::vector<std::string> received;
    auto feed = [&](const std::string& input) {
        for (char ch : input) framer.append(ch, [&](const LineFrame<32>& frame) {
            assert(frame.bytes[frame.length] == '\0');
            received.emplace_back(frame.bytes, frame.length);
        });
    };
    feed("\n{\"type\":");
    assert(received.empty());
    feed("\"ping\"}\r\n");
    assert(received.size() == 1 && received.back() == "{\"type\":\"ping\"}");
    feed(std::string(32, 'a') + "\n");
    assert(received.back().size() == 32);
    auto count = received.size();
    feed(std::string(33, 'x') + "{\"type\":\"reset\"}\n");
    assert(received.size() == count && framer.oversizedFrames == 1);
    feed("{\"type\":\"ping\"}\n");
    assert(received.size() == count + 1);
    // A disconnect must discard a partial previous connection's message.
    feed("{\"type\":\"old");
    framer.reset();
    feed("{\"type\":\"new\"}\n");
    assert(received.back() == "{\"type\":\"new\"}");
    // Overflow state also clears when a connection is reset.
    feed(std::string(80, 'z'));
    framer.reset();
    feed("ok\n");
    assert(received.back() == "ok");
}
