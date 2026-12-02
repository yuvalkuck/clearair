# Project Progress Plan

[← Back to the main README](../README.md)

**Current status:** the schematic, the move to the WeAct G4 Long and the fan and alarm thresholds are done. The next open task is the MQ131 threshold calibration.

## How to read and update this list

The tasks are in two tables. The open tasks (Progress and Plan) are first, ordered by priority: the highest priority is at the top. The closed tasks (Done and Cancelled) are second, in the order they were closed.

**Statuses**

| Status | Meaning |
|---|---|
| Progress | Being worked on now. It keeps its place in the priority order. |
| Plan | Not started. |
| Done | Finished. |
| Cancelled | Dropped. |

**Order rules**

1. The open tasks table has the Progress and Plan rows together, ordered by priority, highest first. A row can be moved up or down when the priorities change.
2. A new task is added to the open tasks table as Plan, at the place that matches its priority.
3. When work on a task starts, change its status to Progress. The row stays where it is.
4. When a task becomes Done or Cancelled, it leaves the open tasks table and goes to the end of the closed tasks table, right under the last row.
5. A closed row is fixed. It keeps its place and never moves, so the history stays readable.

**Columns**

* **Status:** one of the four statuses above.
* **Task:** a short name.
* **Goal:** what the task includes, in more detail. It may be empty.

## Open tasks

| Status | Task | Goal |
|---|---|---|
| Plan | MQ131 threshold calibration | Calibrate the MQ131 thresholds against a reference. The current values are placeholders. |
| Plan | Fan minimum speed and spin-up time | Measure the real minimum fan speed and the spin-up time on the bench. |
| Plan | Latch the alarm | Keep the alarm on once it has triggered. |
| Plan | Stale-data and loss-of-signal handling | Handle a sensor that stops sending data. |
| Plan | Sensor cylinder | Design and 3D print a cylinder that holds all the sensitive sensors, downstream of a fan with a 3M 2091 particulate filter. |
| Plan | Minimal field test | With buttons that inject the fan and alarm events. |
| Plan | Power + MCU enclosure | Design and build it (220V AC to 12V and 5V DC). |
| Plan | Full field test | With the welder. |

## Closed tasks

| Status | Task | Goal |
|---|---|---|
| Done | KiCad schematic | "Create" is a big word here: Claude generated it on request (`hardware/WeAct-G474CE-Long/clearair.kicad_sch`). |
| Done | Move to a WeAct G4 Long | STM32G474CEU6 Long + STLINK-V3MINIE. |
| Done | Fan and alarm thresholds | Thresholds, fan ramp, kick-start and the evacuation buzzer trigger are implemented (see [Sensor-Level Fan Control](../README.md#sensor-level-fan-control)). |
