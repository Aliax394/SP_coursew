\# Simple Task Manager (WinAPI, C++)



A lightweight native Windows Task Manager implemented in \*\*C++\*\* using the \*\*Windows API (WinAPI)\*\*.

This tool enumerates running processes, displays key information, and allows the user to terminate selected processes through a simple graphical interface.



---



\## 🔧 Features



\* 📌 Lists all currently running processes

\* 📊 Displays \*\*process name\*\*, \*\*PID\*\*, and \*\*memory usage\*\*

\* ❌ Allows terminating processes from the UI

\* 🔄 Manual refresh of the process list

\* Native WinAPI UI with a ListView and basic controls



---



\## 🧠 Tech Stack



\*\*Languages \& APIs\*\*



\* C++

\* WinAPI (Windows API)

\* PSAPI / ToolHelp32 (process enumeration)

\* Common Controls (ListView, Buttons)



\*\*Tools \& Environment\*\*



\* Microsoft Visual Studio (Win32 project)

\* Windows Desktop development



---



\## 🖼 Screenshot



\*(Add a screenshot of your app here to make the README more visual)\*



!\[Task Manager Screenshot](screenshot.png)



---



\## 🚀 How It Works



1\. Creates a main window and initializes common controls

2\. Uses `CreateToolhelp32Snapshot` to retrieve process information

3\. Populates a ListView with name, PID and memory usage

4\. Provides buttons to reload the list and terminate selected processes



---



\## 📋 Code Highlights



\### Listing Processes



Uses the Windows ToolHelp API to capture a snapshot of running processes:



```cpp

HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS\_SNAPPROCESS, 0);

```



Iterates through processes and fills the ListView:



```cpp

PROCESSENTRY32 pe32;

Process32First(hSnap, \&pe32);

```



\### Terminating a Process



Opens the process with `PROCESS\_TERMINATE` and calls:



```cpp

TerminateProcess(hProc, 0);

```



---



\## 🏗 Building the Project



1\. Clone the repository

2\. Open the `.cpp` file in \*\*Visual Studio\*\*

3\. Create a new \*\*Win32/Windows Desktop Project\*\*

4\. Add the source code and make sure Unicode is enabled

5\. Build and run



---



\## 📌 Prerequisites



\* Windows OS (7 / 8 / 10 / 11)

\* Microsoft Visual Studio with \*\*Desktop Development\*\* tools



---



\## 🛠 Usage



\* Open the application

\* Refresh the process list with \*\*Refresh\*\*

\* Select a process

\* Click \*\*Terminate Process\*\* to kill it



⚠️ \*Some processes may require elevated permissions; run as Administrator if needed.\*

