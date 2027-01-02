# The core: what is faked or missing, and what it costs a user

Counted in MeshCom's headless file set at 2d81b305 (names / uses): console and serial 22 / 1110, time 14 / 984,
FreeRTOS 35 / 405, pins and ADC 31 / 351, ESP system calls 105 / 317, heap 12 / 119, I2C and SPI 15 / 79,
the `ESP` object 10 / 41, random 4 / 20.

Rule: a stand-in is kept only for a name that MeshCom or one of its libraries uses at the pin. A newer
MeshCom that uses one more name fails the build with that name; the answer is one line back.

## Works as on the board
- `setup()` and `loop()`, tasks, queues, semaphores, mutexes, `delay`, `millis`, `micros`, wall time,
  `random`, `esp_random`: real, on one clock and one seed per node. FreeRTOS task notifications, software
  timers, counting semaphores and event groups are not there: this firmware version uses none.
- `Serial`: the console on stdin and stdout. `Serial1`, `Serial2`: a device, FIFO or file named by
  `serial1=<path>` / `serial2=<path>`; a real line is set to raw bytes at the firmware's speed, works both
  ways and follows `updateBaudRate()`. A FIFO or file is only read: what MeshCom writes to a GPS receiver (a
  question for its type, which sentences to send, 38400 baud) is dropped there. A path that cannot be opened
  is named on stderr (`node: serial1=<path>: <reason>`) and the node goes on without it; a speed that the line
  refuses, or that has no name here, is named too, once (`node: serial1=<path>: cannot be set to <speed>
  baud`), and the line is read as it is; a line that takes only a part of the setting and reports no error is
  not noticed. A device that is not there at the start, or goes away while the node runs (a USB receiver
  pulled), is tried again once a second (`lost, opening it again`, and `opened` with its first byte); a FIFO
  or file that has nothing for now stays open. A file is read from its end at the first open, later from where
  it was read last, at most 64 KB before its end.
- GPS: with the PC's clock, from a live feed on `serial1=<path>` (as `gpspipe -r > fifo` gives it). MeshCom
  looks for a receiver once, when GPS is switched on: a board's is wired. For a USB receiver, a FIFO or a file that
  begins to speak after that, `main.cpp` (`gps_that_speaks_later`) gives `--gps reset`, at most once in 10 minutes.
- `ESP.restart()`, `esp_restart()`: shutdown handlers run, then the program starts again with the same
  arguments and its clock at 0 (a `--clock_start_ms` is not handed on).
- The hardware address: made once from the seed, kept in `<folder>/mac` (6 bytes). A missing `mac` is
  made new; one that cannot be read or holds another number of bytes ends the node with exit 73
  (`node: <folder>/mac: no hardware address can be read from it`) and stays as it is.

## Different from the board
- Tasks take turns only where they wait (delay, queue, semaphore, end of a `loop()` pass). The two cores are
  accepted and not used; a priority only decides which ready task is next. Cost: a task that never waits stops the node; on the board the
  watchdog would restart it, here the hang guard ends the node with exit 70 after 60 s (`--hang_s`, real
  clock only). MeshCom's own tasks all wait.
- Critical sections and `vTaskSuspendAll` do nothing: with one task running at a time nothing can get in.
- A mutex has no owner and no priority inheritance: any task can give it, and the task that holds it is
  not moved ahead while a task of higher priority waits for it.
- With the simulated clock, time moves when all tasks wait, and 1 us per clock reading; a `loop()` pass costs
  `loop_step_us` (1000). Cost: none for a user (`--clock=real` is the PC's clock).
- Deep sleep (`--deepsleep`) ends the node (exit 0): wake-up by a pin does not exist. Light sleep and wake-up by
  a timer are not there: MeshCom uses them only in builds with a battery guard (`BAT_UVLO_SUPPORT`) or for a
  board of its light sleep list (`MC_LP_LIGHT_SLEEP`, `src/lowpower_profile.h`); this build is neither.
- `millis()` has 32 bits as on the board, but the firmware keeps such values in `unsigned long`, 64 bits
  here. So one hour before `millis()` would start again at 0 (after 49.7 days) the node writes
  `node: restart before the 32-bit clock wrap` and restarts through the firmware's own restart. Cost: a
  restart about every 49.7 days that a board does not make.
- Reset reason: always "power on". Cost: the firmware's crash and brown-out notes after a restart never show.
- `vTaskDelete` of another task takes it out of the schedule; its thread stays parked until the node ends.
- GPS from a recording: a recording that lies whole in a file gave no fix, neither with the PC's clock (300
  and 3,000 sentence pairs, 40 s each) nor with the simulated clock (3,000 pairs, 120 simulated seconds,
  every report without a fix). With the simulated clock nothing feeds the port at simulated times, so there is
  no GPS. Cost: a mesh run on the simulated clock has no position or date from GPS.

## Answers "not there"
- Watchdog (`esp_task_wdt_*`): accepted; feeding it is a sign of life for the hang guard. Cost: a hung node
  is ended, not restarted by itself; restarting is the job of whoever starts it (systemd `Restart=`).
- Heap numbers: always 8 MB free, no PSRAM. Cost: the heap lines of the firmware's log and page say nothing;
  the PC's memory is not the limit the firmware guards against.
- Pins, ADC, PWM, interrupts: writes go nowhere, reads give LOW / 0, no interrupt ever comes. Cost: no button,
  no LED, no battery voltage (shows 0), no relay or sensor on a pin.
- I2C (`Wire`): every address answers "nobody there". Cost: no display, no BME/INA/RTC sensors; the firmware
  reports them as not found and goes on.
- SPI: a single value reads as 0, a buffer stays as it was. The radio never goes through it: the node uses MeshCom's
  external-radio backend (`radio/`). RadioLib is compiled in unchanged only because the firmware's files name its
  types.
- Bluetooth: off through MeshCom's own switch `DISABLE_BLE`; `NimBLEDevice.h` here holds only the names the
  main file uses outside that switch. Cost: no phone app over Bluetooth; the page and the network ports stay.
- Chip facts (`ESP.getChipModel` and friends): "Linux", revision 0, 4 MB flash, package 0.
- `xTaskGetHandle(name)`: NULL. `uxTaskGetStackHighWaterMark`: always 8192 (Linux grows task stacks itself).
- `setTxBufferSize`: 0, there is no driver buffer; console writes go out at once. A console pipe that is
  full because nobody reads it (`meshcom-node | less`) makes the node wait, and the hang guard ends it
  with exit 70 after `--hang_s`. With the simulated clock there is no hang guard: the node waits until
  somebody reads. A closed pipe or a full serial line drops the output.

## Bends for a PC compiler (no cost to a user)
- `char` is unsigned as on the ESP32 (`-funsigned-char`); `unix` is freed for MeshCom's variable of that name;
  `std::__cxx11::string` (esp32_main.cpp:2925) gets its GCC 8 place back; `sniprintf` is `snprintf`.
- One fetched library, SparkFun's u-blox GNSS, is written for newlib's `strchr()` and needs `-fpermissive`
  against glibc's (`build.py`). The node is built optimised (`-O2`), as every board build is optimised too:
  MeshCom's sensor code names variables of sensors a board leaves out in branches that only the optimiser
  removes, so without it the node does not link (`platformio.ini`).
- `long` and pointers are 64 bit here, 32 bit on the board: what that costs is the restart before the clock wrap,
  above.
