# AI Usage Log

## AI Assistance Disclosure

| Item | Detail |
|---|---|
| AI Tools Used | Claude and ChatGPT |
| Purpose of AI Assistance | Used AI tools as development and learning assistants during the project. |
| Areas Where AI Help Was Used | Project architecture planning, code generation, debugging assistance, test development, documentation preparation, and explanations of Operating System concepts. |
| Student Contribution | Reviewed the generated code, studied the implementation, checked project requirements, ran the project on an Ubuntu environment, executed available tests, and reviewed the behavior of important features. |
| Testing and Verification | Build and test results were checked on the student's Ubuntu environment. The recorded test results are documented in `docs/TEST_REPORT.md`. |
| Learning and Understanding | Used code explanations and AI-assisted discussions to understand process management, `/proc`, Linux system calls, signals, process states, CPU monitoring, and zombie process handling. |
| Limitations | Some features and hardware-specific behaviors were not independently verified. Refer to `docs/TEST_REPORT.md` for details. |
| Student Responsibility | The student is responsible for understanding the complete project, reviewing the implementation, explaining the code, and demonstrating the system during the presentation and viva. |


## Student Contribution and Verification

| Activity | Student's Contribution / Verification |
|---|---|
| Build Verification | Built the project on Ubuntu using the provided Makefile and checked the build output. |
| Unit Testing | Ran `make test` as the `nobody` user and verified that all 23 unit tests passed with 0 failures. Running as root resulted in 22 passed and 1 skipped. |
| Zombie Process Demonstration | Ran the zombie process demonstration on Ubuntu and observed the zombie state and its cleanup using `waitpid()`. |
| Source Code Review | Reviewed selected source files with AI assistance and studied important functions, system calls, and implementation details. |
| Feature Verification | Tested important interactive features, including process monitoring, filtering, sorting, and process control. |
| Documentation Review | Reviewed the project documentation and studied the explanations of the implemented OS concepts. |

## Detailed AI Usage Record

| Date | AI Assistance / Task | How the Output Was Used | Student's Contribution / Learning |
|---|---|---|---|
| 18-11-2026 | Project architecture and planning | Used AI assistance to plan the project structure and required components. | Reviewed the proposed structure against project requirements. |
| 19-11-2026 | Process monitoring implementation | Used AI-generated code and explanations for process monitoring. | Studied `/proc`, process information, and CPU monitoring. |
| 21-11-2026 | Process control implementation | Used AI assistance to implement Linux process-control functionality. | Studied signal handling, PID validation, and process-control behavior. |
| 23-11-2026 | Zombie process demonstration | Used AI assistance to develop the zombie process demonstration. | Ran the demonstration and studied `fork()` and `waitpid()`. |
| 25-11-2026 | Testing and debugging | Used AI assistance to develop and troubleshoot tests. | Ran `make test` on Ubuntu and verified 23 passing tests. |
| 27-11-2026 | Documentation preparation | Used AI assistance to prepare project documentation. | Reviewed the documentation and studied the OS concepts. |
| 29-11-2026 | Source code review | Used AI assistance to review selected source files and identify possible improvements. | Reviewed code logic and studied important implementation details. |
| 05-12-2026 | Final review and preparation | Used AI assistance to review project requirements and prepare for demonstration and viva. | Reviewed test results, project features, and important OS concepts. |