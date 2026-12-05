# Project Proposal (summary of the approved documents)

**Final title:** Process and System Monitor (Mini htop) with Process Lifecycle and Zombie Demonstration (Sol 6.1)

**Source documents received and read:** (1) proposal slides `Linux_Process_Management_and_Lifecycle_Proposal.pptx` (7 slides, "Process Explorer"), (2) completed project form, (3) teacher's Sol 6.1 specification, (4) Common Rules sheet. Priority used: teacher > Common Rules > proposal > form.

**Note for submission:** the proposal slides list two people (Mehedi Hasan, ID 242-115-250, and A T M Fayjur Rahman Adil, ID 242-115-208), while this implementation was requested as an *individual* project. Check with your teacher which is correct before submitting.

**Teacher decisions (from the specification):** the monitor (14 Oct) and lifecycle demo (29 Oct) submissions are merged into one project; Qt/GUI not approved; C++17 + g++ + Makefile on Ubuntu reading `/proc`; ncurses optional; demo = `yes > /dev/null &`, show CPU near 100 %, kill it from the tool, then run the zombie program and show state Z.

**Scope:** MVP (process list, auto-refresh, memory summary, state counts, error handling, terminal UI) + advanced (CPU %, sort/filter, signals, priority, tree, alerts + log, lifecycle demo, help). Optional: compare two processes (done), ncurses (not done).

**OS concepts:** process management, process states, parent/child, system calls (`fork`, `waitpid`, `kill`, `getpriority`, `setpriority`, `poll`), `/proc`, signals, zombie vs orphan.
