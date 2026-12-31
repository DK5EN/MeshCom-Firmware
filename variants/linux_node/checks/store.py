"""Proofs of the saved settings on the built node: what the firmware saves survives a hard stop, a
person can edit the files while the node is stopped, every folder has its own settings, a damaged
file stops the node. The store alone is checked in test/test_softnode_store; here the firmware uses it.
"""
import subprocess
import unittest

import softnode

READY = "sys.ready has_ip="  # the firmware's line when its start is through
RADIO = "radio.state what=extradio"  # the firmware's line when its radio is set up, after the settings are read
SETTINGS = "nvs/Credentials.txt"  # the namespace MeshCom keeps its settings in
FACTORY = "XX0XXX-00"  # MeshCom's call of a node nobody has set up


class Settings(softnode.Case):
    def node(self, run, folder):
        """Start a node without network on self.work/<folder>; back when the firmware's setup is through."""
        process = self.start(run, "--net_off=1", folder=folder)
        self.assertTrue(self.wait_line(f"{run}.out", READY, 30), f"{run}: the node did not come up")
        return process

    def hard_stop(self, process):
        """End the node like a pulled plug for the process: no chance to save anything."""
        process.kill()
        process.wait()

    def call(self, run, process):
        """The call the running node answers to the firmware's console command --info."""
        process.stdin.write(b"--info\n")
        process.stdin.flush()
        line = self.wait_line(f"{run}.out", "Call: <", 10)
        self.assertTrue(line, f"{run}: no answer to --info")
        return line.split("Call: <")[1].split(">")[0]

    def lines(self, folder):
        return (self.work / folder / SETTINGS).read_text().splitlines()

    def set_call(self, run, folder, call):
        """A node on `folder` gets `call` by the firmware's own console command; back when the file has it."""
        process = self.node(run, folder)
        process.stdin.write(f"--setcall {call}\n".encode())
        process.stdin.flush()
        # The firmware answers first and saves then: the file is the sign, not the answer.
        self.assertTrue(self.wait_line(f"{folder}/{SETTINGS}", f"str node_call {call}", 10),
                        f"{run}: the call did not reach {SETTINGS}")
        return process

    def test_what_the_firmware_saves_survives_a_hard_stop(self):
        first = self.node("new", "node")
        self.assertIn("str node_call ", self.lines("node"), "a new node saves its settings with an empty call")
        self.assertEqual(self.call("new", first), FACTORY)
        self.hard_stop(first)
        self.hard_stop(self.set_call("set", "node", "XX0AAA-12"))
        self.assertEqual([file.name for file in (self.work / "node/nvs").iterdir() if file.suffix != ".txt"], [],
                         "a half-written file is left")
        self.assertEqual(self.call("again", self.node("again", "node")), "XX0AAA-12")

    def test_a_file_edited_while_the_node_is_stopped_is_used(self):
        self.hard_stop(self.set_call("set", "node", "XX0AAA-12"))
        file = self.work / "node" / SETTINGS
        saved = file.read_text()
        file.write_text(saved.replace("str node_call XX0AAA-12\n", "str node_call XX0BBB-7\n"))
        edited = self.node("edited", "node")
        self.assertEqual(self.call("edited", edited), "XX0BBB-7")
        self.hard_stop(edited)
        # Control: an edit the store cannot read (a type it does not know) stops the node; it is not
        # skipped and the node does not start with the firmware's defaults instead.
        file.write_text(saved.replace("str node_call XX0AAA-12\n", "text node_call XX0BBB-7\n"))
        refused = self.start("refused", "--net_off=1", folder="node", stdin=subprocess.DEVNULL)
        self.assertEqual(refused.wait(timeout=30), 78)

    def test_a_file_with_a_few_keys_is_used_and_the_rest_are_defaults(self):
        self.hard_stop(self.node("new", "new"))
        (self.work / "few/nvs").mkdir(parents=True)
        # Two keys, because the firmware takes a file with a call and no network mode for an older
        # node's and leaves that mode unset (0), where a new node gets 2 (src/esp32/esp32_flash.cpp).
        (self.work / "few" / SETTINGS).write_text("str node_call XX0CCC-3\ni32 node_honly 2\nend 2\n")
        few = self.node("few", "few")
        self.assertEqual(self.call("few", few), "XX0CCC-3")
        self.hard_stop(few)
        # The firmware saved its whole list again: all of it is what a new node has, but the call.
        self.assertEqual([line for line in self.lines("few") if line != "str node_call XX0CCC-3"],
                         [line for line in self.lines("new") if line != "str node_call "])

    def test_a_second_folder_has_its_own_settings(self):
        first = self.set_call("first", "one", "XX0AAA-12")
        second = self.node("second", "two")
        self.assertEqual(self.call("second", second), FACTORY)
        self.assertEqual(self.call("first", first), "XX0AAA-12")

    def test_a_damaged_file_stops_the_node_and_stays_untouched(self):
        good = self.node("good", "node")
        self.assertTrue(self.wait_line("good.out", RADIO + ' text="enabled,', 10))  # not its "config-error"
        self.hard_stop(good)
        file = self.work / "node" / SETTINGS
        whole = file.read_bytes()
        cut = whole[:len(whole) // 2].rstrip(b"\n")[:-1]  # ends inside a line
        file.write_bytes(cut)
        stopped = subprocess.run([softnode.NODE, f"--dir={self.work / 'node'}", "--net_off=1"],
                                 stdin=subprocess.DEVNULL, capture_output=True, timeout=30)
        self.assertEqual(stopped.returncode, 78)
        self.assertRegex(stopped.stderr.decode(), r"nvs/Credentials\.txt line \d+: the file is cut off inside a line")
        self.assertEqual(file.read_bytes(), cut)
        # It stopped at the firmware's first read of its settings, before radio and network. Control:
        # the good start above printed both lines.
        self.assertNotIn(RADIO.encode(), stopped.stdout + stopped.stderr)
        self.assertNotIn(READY.encode(), stopped.stdout + stopped.stderr)


if __name__ == "__main__":
    unittest.main()
