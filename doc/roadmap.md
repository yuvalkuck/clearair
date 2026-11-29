# Project Progress Plan

[← Back to the main README](../README.md)

**Current status:** the schematic, the move to the WeAct G4 Long and the fan and alarm thresholds are done. The next open task is the sensor cylinder.

## How to read and update this list

All tasks are in one table. The closed tasks (Done and Cancelled) are at the top, in the order they were closed. The open tasks (Progress and Plan) are below them, ordered by priority: the highest priority is first.

**Statuses**

| Status | Meaning |
|---|---|
| Done | Finished. Past. |
| Progress | Being worked on now. Present. It keeps its place in the priority order. |
| Plan | Not started. Future. |
| Cancelled | Dropped. Past. |

**Order rules**

1. The top of the table is the closed block: every Done and Cancelled row, in the order they were closed, oldest first.
2. A closed row is fixed. It keeps its place and never moves, so the history stays readable.
3. When a task becomes Done or Cancelled, it goes to the end of the closed block, right under the last Done or Cancelled row.
4. Under the closed block come the open rows, Progress and Plan together, ordered by priority. The highest priority is first. They can be moved up and down when the priorities change.
5. A new task is added as Plan, at the place that matches its priority.
6. When work on a task starts, change its status to Progress. The row stays where it is: Progress rows keep the Plan priority order.

**Columns**

* **Status:** one of the four statuses above.
* **Task:** a short name.
* **Goal:** what the task includes, in more detail. It may be empty.

## Tasks

| Status | Task | Goal |
|---|---|---|
| Done | KiCad schematic | "Create" is a big word here: Claude generated it on request (`hardware/WeAct-G474CE-Long/clearair.kicad_sch`). |
| Done | Move to a WeAct G4 Long | STM32G474CEU6 Long + STLINK-V3MINIE. |
| Done | Fan and alarm thresholds | Thresholds, fan ramp, kick-start and the evacuation buzzer trigger are implemented (see [Sensor-Level Fan Control](../README.md#sensor-level-fan-control)). |
| Plan | MQ131 threshold calibration | Calibrate the MQ131 thresholds against a reference. The current values are placeholders. |
| Plan | Fan minimum speed and spin-up time | Measure the real minimum fan speed and the spin-up time on the bench. |
| Plan | Latch the alarm | Keep the alarm on once it has triggered. |
| Plan | Stale-data and loss-of-signal handling | Handle a sensor that stops sending data. |
| Plan | Sensor cylinder | Design and 3D print a cylinder that holds all the sensitive sensors, downstream of a fan with a 3M 2091 particulate filter. |
| Plan | Minimal field test | With buttons that inject the fan and alarm events. |
| Plan | Power + MCU enclosure | Design and build it (220V AC to 12V and 5V DC). |
| Plan | Full field test | With the welder. |
