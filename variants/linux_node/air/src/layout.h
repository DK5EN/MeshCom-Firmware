// layout.h — the air's lines of a mesh file: the plain text that says which node hears which.
//
//   seed 42
//   node A                                   one line per node
//   node B start=7000                        this node is switched on 7 s after the air's start
//   node X cable                             a cable's end (meshcom-air-cable): a bridge, a board
//   link A B loss=0.1 delay=20 rssi=-95 snr=7.5     both directions
//   link A > X rssi=-110                            one direction only
//
// loss is a share 0..1, delay and start are in ms, rssi in dBm, snr in dB. start works with
// --clock sim only: the node's own clock begins at that time of the air. A cable's end
// cannot follow the air's clock: the air refuses such a file under --clock sim. Two nodes with
// no link line do not hear each other. '#' starts a comment. The same file holds the lines
// of tools/run_mesh.py (until, run, args, input, expect): the air skips a line that begins
// with one of these five words and reads none of it. Any other line the parser does not
// understand is an error with its line number.
#ifndef AIR_LAYOUT_H
#define AIR_LAYOUT_H

#include <cstdint>
#include <istream>
#include <string>
#include <vector>

namespace air {

struct Link {
    bool heard = false;
    double loss = 0.0;          // share of frames lost on this link, 0..1
    uint64_t delay_us = 0;      // added to every frame on this link
    int16_t rssi_cdbm = -8000;  // what the receiver reads, centi-dBm
    int16_t snr_cdb = 1000;     // centi-dB
};

struct Layout {
    uint64_t seed = 1;
    std::vector<std::string> nodes;
    std::vector<uint64_t> start_us;  // per node: when it is switched on, air time
    std::vector<int> cable_line;     // per node: the line that calls it a cable's end, 0 = it is none
    std::vector<Link> links;  // links[from * nodes.size() + to]

    int size() const { return static_cast<int>(nodes.size()); }
    int index(const std::string& name) const;  // -1 = no such node
    const Link& link(int from, int to) const { return links[from * nodes.size() + to]; }
};

// Returns false and a message naming the line in `err` on any error.
bool parse_layout(std::istream& in, Layout& out, std::string& err);
bool load_layout(const std::string& path, Layout& out, std::string& err);

}  // namespace air

#endif  // AIR_LAYOUT_H
