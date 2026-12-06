# Process and System Monitor (Mini htop) with Process Lifecycle and Zombie Demonstration

> **Operating Systems Lab Project — CSE-322**   
> **Team:** Sol 6.1     
> Developed by **Mehedi Hasan**  
> **ID:** 242-115-250  
> **Batch:** CSE-61st   
> **Section:** E    
> **Department:** Computer Science and Engineering (CSE)  
> **Metropolitan University, Sylhet, Bangladesh**

A Linux-based process and system monitoring application developed using **C++17**. The project demonstrates Linux process management, system monitoring, process control, parent-child relationships and process lifecycle behavior through a terminal-based interface.

The application reads process and system information directly from the Linux `/proc` filesystem and uses POSIX system calls to interact with real processes.

---

## Project Overview

This project consists of two independent programs:

| Program | Description |
|---|---|
| `bin/procmon` | An interactive terminal-based process and system monitor inspired by `htop`. |
| `bin/zombie_demo` | A demonstration program that creates a real zombie process and removes it using `waitpid()`. |

The main objective is to understand how Linux manages processes and how operating system concepts can be observed and demonstrated through practical implementation.

---

## Features

### 1. Process Monitoring

- Display running processes with PID and PPID.
- Show process name and current state.
- Display resident memory usage (RSS).
- Calculate CPU usage for individual processes.
- Automatically refresh process information at configurable intervals.
- Display process state summaries:
  - Running (R)
  - Sleeping (S)
  - Uninterruptible Sleep (D)
  - Zombie (Z)
  - Stopped (T)

### 2. System Monitoring

- Display total, used, free, and available memory.
- Read system memory information from `/proc/meminfo`.
- Monitor CPU usage and process resource consumption.

### 3. Process Management

- Sort processes by CPU usage, memory, PID, or name.
- Filter processes by name or user.
- Send signals to processes:
  - SIGTERM
  - SIGSTOP
  - SIGCONT
- View and change process priority where permitted.
- Display parent-child relationships through a process tree.

### 4. Alerts and Event Logging

- Configure CPU usage thresholds.
- Configure memory usage thresholds.
- Generate alerts when processes exceed configured thresholds.
- Log process-related events, including process starts, exits, and user-issued control actions.

### 5. Process Lifecycle Demonstration

The separate `zombie_demo` program demonstrates the lifecycle of a Linux process.

1. The parent process creates a child using `fork()`.
2. The child process terminates.
3. The parent does not immediately collect the child's exit status.
4. The child remains in the zombie state (Z).
5. The monitor displays the zombie process.
6. The parent calls `waitpid()` to collect the child's exit status and remove the zombie entry.

---

## Tech Stack

| Layer | Technology |
|---|---|
| Programming Language | C++17 |
| Compiler | GCC / g++ |
| Operating System | Ubuntu Linux |
| Build System | GNU Make |
| Process Information | Linux `/proc` filesystem |
| Process Creation | `fork()` |
| Process Control | POSIX signals and `kill()` |
| Process Synchronization | `waitpid()` |
| Priority Management | `setpriority()` / `nice` |
| Interface | Terminal-based CLI |

**Dependencies:** GCC/g++ and GNU Make. No Qt or ncurses dependency is required.

---

## Requirements

Before building the project, make sure the following are installed:

- Ubuntu Linux
- GCC / g++
- GNU Make

Install the required packages if they are missing:

```bash
sudo apt update
sudo apt install -y g++ make
```

---

## Build and Installation

Clone the repository:

```bash
git clone https://github.com/mehedi-05/Process-Monitor.git
```

Enter the project directory:

```bash
cd Process-Monitor
```

Build the project:

```bash
make
```

This generates two executable programs:

```text
bin/procmon
bin/zombie_demo
```

To remove generated build files:

```bash
make clean
```

---

## Running the Application

### Start the Process Monitor

```bash
./bin/procmon
```

The monitor starts with a default refresh interval of 2 seconds.

### Other Running Options

```bash
./bin/procmon --interval 1
```

Refresh every 1 second.

```bash
./bin/procmon --once --wait 2
```

Display a single process snapshot and exit.

```bash
./bin/procmon --help
```

Display command-line help.

---

## Keyboard Controls

The monitor supports interactive keyboard commands.

| Key | Action |
|---|---|
| `r` / Enter | Refresh process information |
| `q` | Quit the application |
| `h` | Display help |
| `i` | Change refresh interval |
| `s` | Select sorting method |
| `o` | Reverse sorting order |
| `f` | Filter processes by name |
| `u` | Filter processes by user |
| `k` | Send a signal to a process |
| `p` | View or change process priority |
| `t` | Switch between process tree and list view |
| `a` | Configure CPU and memory alerts |
| `l` | View recent log entries |
| `c` | Compare two processes |
| `z` | Display only zombie processes |
| `x` | Clear active filters |
| `n` / `b` | Navigate between pages |

---

## Demonstration

### 1. CPU Monitoring and Process Control

Open two Ubuntu terminals.

**Terminal 1 — Start the monitor**

```bash
./bin/procmon --interval 1
```

**Terminal 2 — Start a test process**

```bash
yes > /dev/null &
```

Note the PID printed by the terminal.

In the monitor:

1. Press `f` and enter `yes` to filter the process.
2. Observe its CPU usage.
3. Press `k` to open process control.
4. Enter the process PID.
5. Select `SIGTERM`.
6. Confirm the action.

Verify that the process has exited:

```bash
ps -p PID
```

Replace `PID` with the actual process ID.

### 2. Zombie Process Demonstration

Open two Ubuntu terminals.

**Terminal 1 — Start the monitor**

```bash
./bin/procmon --interval 1
```

Press `z` to filter zombie processes.

**Terminal 2 — Start the zombie demonstration**

```bash
./bin/zombie_demo
```

The demonstration creates a child process that exits while its parent temporarily does not collect its exit status.

Observe the following:

1. The child process appears in the monitor.
2. Its process state becomes `Z` (Zombie).
3. The parent process waits for user input.
4. Press Enter in Terminal 2.
5. The parent calls `waitpid()` to collect the child's exit status.
6. The zombie entry disappears from the monitor.

For detailed demonstration instructions, see `docs/DEMO_GUIDE.md`.

---

## Testing

The project includes unit tests and additional testing scripts.

Run the unit test suite:

```bash
make test
```

Run the integration tests:

```bash
bash tests/integration_tests.sh
```

Run the pseudo-terminal tests:

```bash
python3 tests/pty_test.py
```

The test suite covers areas such as:

- `/proc` parsing
- CPU usage calculation
- Process tree construction
- Alert handling
- Real process monitoring
- Process control and signals

See `docs/TEST_REPORT.md` for the documented testing information.

---

## Operating System Concepts Demonstrated

| OS Concept | Implementation |
|---|---|
| Process Management | Monitoring and controlling Linux processes |
| Process Identification | PID and PPID |
| Process States | Running, sleeping, stopped, and zombie states |
| Process Creation | `fork()` |
| Process Synchronization | `waitpid()` |
| Inter-Process Relationships | Parent-child process tree |
| Process Termination | `SIGTERM` |
| Process Suspension and Resumption | `SIGSTOP` and `SIGCONT` |
| Process Priority | `setpriority()` / `nice` |
| System Calls | Linux/POSIX process-related system calls |
| Memory Management Information | `/proc/meminfo` and process RSS |

---

## CPU and Memory Calculation

### CPU Usage

CPU usage is calculated using the difference in process CPU ticks between two samples.

```text
Process Ticks = utime + stime

CPU % = (Change in Process Ticks / Change in Total CPU Ticks)
        × Number of Online CPUs × 100
```

The first sample is handled separately to avoid division by zero.

### Memory Usage

System memory information is obtained from `/proc/meminfo`.

```text
Used Memory = MemTotal - MemAvailable
Free Memory = MemFree
```

Free memory and available memory represent different measurements.

---


## Project Structure

```text
Process-Monitor/
│
├── Makefile
├── README.md
├── .gitignore
├── Process_Monitor_Presentation_Slides.pptx
│
├── docs/
│   ├── AI_USAGE_LOG.md
│   ├── CODE_EXPLANATIONS.md
│   ├── DEMO_GUIDE.md
│   ├── DESIGN.md
│   ├── PROPOSAL.md
│   ├── TEST_REPORT.md
│   └── Process_Monitor_Presentation_Slides.pdf
│
├── examples/
│   ├── sample_meminfo.txt
│   └── sample_stat_lines.txt
│
├── include/
│   ├── control.hpp
│   ├── cpu_tracker.hpp
│   ├── events.hpp
│   ├── logger.hpp
│   ├── proc_reader.hpp
│   ├── process_tree.hpp
│   ├── process_view.hpp
│   ├── raii.hpp
│   ├── terminal.hpp
│   └── ui.hpp
│
├── src/
│   ├── control.cpp
│   ├── cpu_tracker.cpp
│   ├── events.cpp
│   ├── logger.cpp
│   ├── main.cpp
│   ├── proc_reader.cpp
│   ├── process_tree.cpp
│   ├── process_view.cpp
│   ├── terminal.cpp
│   ├── ui.cpp
│   └── zombie_demo.cpp
│
└── tests/
    ├── integration_tests.sh
    ├── pty_test.py
    └── test_units.cpp
```

---

## Documentation

Additional project documentation is available in the `docs/` directory.

| File | Description |
|---|---|
| `PROPOSAL.md` | Project proposal and objectives |
| `DESIGN.md` | System design and architecture |
| `CODE_EXPLANATIONS.md` | Explanations of important code components |
| `DEMO_GUIDE.md` | Step-by-step project demonstration |
| `TEST_REPORT.md` | Testing information and results |
| `AI_USAGE_LOG.md` | Record of AI assistance and usage |

---

## Limitations

- The application is designed for Linux-based systems because it reads information directly from `/proc`.
- Some process-control operations require appropriate permissions.
- Process information can change or disappear during monitoring.
- The optional ncurses interface is not included.
- Results may vary depending on the Linux environment and system configuration.

---

## Author

**Mehedi Hasan**  
ID: 242-115-250  
Department of Computer Science and Engineering (CSE)  
Metropolitan University, Sylhet, Bangladesh

**Project:** Process and System Monitor (Mini htop) with Process Lifecycle and Zombie Demonstration  
**Course:** Operating Systems   
**Course Code:** CSE-322