# The simulated air

One program, `meshcom-air`: every node connects to it with MeshCom's own external-radio protocol (the seam
of `../radio/SEAM.md`); a plain text mesh file says which node hears which.
Usage, files in the run folder and the clock lines: top of `src/main.cpp`. Mesh file: top of `src/layout.h`.
Do not replace `X.radio`, `X.port` or `X.clock` while the air runs: it removes what lies there when it ends.
The rules of the air (overlap and capture, time on air, busy, loss by seed): top of `src/air.h`.
Capture has one constant (`kCaptureCdb`, 6 dB) and no setting. It compares the first frame with each frame that
overlaps it alone, not with their sum. Not modelled: a real receiver can still change to a much stronger frame
during the first one's preamble.

Build: `pio run -e linux_air`. Rule checks: `pio test -e native_softnode -f test_softnode_air`
(`test/test_softnode_air`): the rules alone, no sockets, no firmware; each rule next to its control.
What happens in the same microsecond happens in the order it was made: frames in the order they were sent,
receivers of one frame in the order of their `node` lines. So a run on the simulated clock repeats exactly
with the same mesh file, seed, inputs and deterministic node execution.

Run a mesh: `tools/run_mesh.py meshes/real2.mesh --dir <run folder> -D bin=<dir of meshcom-air>
-D node_bin=<path of meshcom-node> -D seed=1 [--replay]` starts the air and one node per `node` line, waits for
the simulated time to pass and checks the `expect` lines against `air.log` and the nodes' output. A mesh is one
file: the air reads its lines (seed, node, link: top of `src/layout.h`), the runner reads its five words (top of
`tools/run_mesh.py`), and the air refuses every other line; `meshcom-air --mesh <file> --dir <folder>` starts the air
alone with the same file. `--replay` runs twice, the second time in another time zone and on one core, and fails on
any difference in `air.log` or in what a node prints. A node that says `[NET ]...network on` fails the run.
A run folder takes one runner at a time: a second one ends with `FAIL another run uses this --dir`. In it the
runner makes `run` and, with `--replay`, `first`; one that no run left, or where an air still runs, is not
touched and ends the runner with a `FAIL` line that names it. Another `-D seed` gives another run. `meshes/`:
`real2`, `real3`, `real5`, `real20` = two, three (a line), five (a line: a text crosses two hops and its ACK
comes back) and twenty real nodes; `hidden3` = three with a slow link and the outer two hidden from each other:
their texts, sent a tenth of a second apart, are both lost at the node between them, and A's and B's lists of
heard stations show the signal values of the link between them (read by `checks/air_links.py`); `cable2` = one
real node and a cable's end, read by `checks/air_cable.py`.
The run folder may lie anywhere. Under `/dev/shm` all that the nodes write stays in memory; the result is the
same as on disk (`real20`: the same `air.log`).
`checks/air_stall.py` (full set) runs `real2` under `--clock real` beside a name server that never answers: node
A, held by its question for a name, prints B's frame (`--setinfo on`) within 6 seconds of the frame, also when it
is started under a user's own longer wait for a name (`RES_OPTIONS`, 8 seconds).

A real board in the simulated mesh: `meshcom-air-cable --a <socket of a mesh node> --b <our bridge>` (top
of `src/cable.cpp`). The mesh file calls that node a cable's end (`node X cable`, as in `meshes/cable2.mesh`). A
cable cannot follow the simulated clock: such a mesh runs under `--clock real`, and under `--clock sim` the air
refuses it with one line (`checks/air_cable.py`). The same file carries a frame each way between the real node
and our bridge on a simulated LoRaHAM daemon (`tools/check` with `--bridge` and `--lhpc`), and a frame from each
side sent before the cable is there does not cross. A text the node sends while the bridge is away is dropped
and does not go out when the bridge is back. An address that cannot work ends the cable with one line; while
a side is not up, the cable prints the radio client's reason (`NOT UP why=<word>`). The cable carries no signal
values: a node in the mesh sees those of the mesh file's link to the cable's end. It was not run with a radio.

The one clock (rules: top of `src/main.cpp`): at one time the frames that end come first, in the order they
were made; then the requests of every node that waits for that time are read, in the order of the `node` lines;
both twice, so that a result made by a later node still reaches an earlier one at that time. The air checks
its own promise and ends with exit code 5 when a
frame or the end of a node's own frame reaches that node before the free time it was given (its mesh: `real3`).
What ends a run that does not go on: the air gives a node 30 real seconds for one step and then ends with exit
code 3 (`no WAIT from <node>` in `air.err`); and the air says `air at N s` when its clock reaches a new second,
so the runner's `--limit` counts the real seconds since the last such line, not those of the run (default 300).
On one busy PC the 240 simulated seconds of `real20` took between 21 and over 300 real seconds (24 Dec 2026).
A node asks the air only when something can reach it: twenty stand-in nodes of the prototype ran 45 simulated
seconds in 3 real seconds (10 on a busy PC); asking every millisecond gave the same `air.log` in 284 seconds
(measured 24 Dec 2026).

Server side of the seam = our bridge's session code, unchanged (`LICENCES.md`), with `src/sim_backend.*` in the
place of the LoRaHAM daemon. So a node meets the same handshake, timeouts and results as at the real bridge.
