# Rewertyn-Bulk-Image-to-MP4-Video-GeneratorPL
Copyright (c) 2025 Marcin Matysek (RewertynPL) under MIT License
double (*tab)[10];
I. Project Design Assumptions (Business & Functional Level)
1. Project Name and Purpose
Project Name: Rewertyn Bulk Image-to-MP4 Video GeneratorPL

Main Goal/Mission: To automate the mass conversion of image collections (organized in nested directories) into standardized MP4 video slideshows. The tool addresses the need to quickly visualize datasets, archive photo sequences, or create time-lapse previews without manual editing, leveraging powerful external engines (FFmpeg and ImageMagick) through a simple user interface.

2. Description of Functionality
Key Modules and Functions:

GUI Configuration Module: A native Windows interface allowing users to define:

Max Frames: Limit the number of images processed per folder.

Video Quality: Selection between Ultra (Lossless), High, Medium, and Low presets.

File System Crawler: Recursively scans the directory where the application is launched to find subfolders containing images.

Orchestration Engine: Manages the workflow of preparing images, creating temporary workspaces, and cleaning up after processing.

External Tool Wrapper: Acts as a bridge to execute system commands for ImageMagick (image normalization) and FFmpeg (video encoding).

Logging System: Provides real-time text feedback within the application window regarding the current directory being processed and any errors encountered.

Usage Scenarios (Happy Paths):

Standard Batch Processing: A user places the .exe file in a root folder containing 50 subfolders of photos. They select "High Quality" and set "Max Frames" to 20. The system generates 50 distinct MP4 files in an output_MP4 folder, preserving the directory structure.

Dataset Review: A developer needs to review thousands of AI-generated images. They set the quality to "Low" for speed. The tool quickly generates lightweight video previews for every folder, allowing for rapid visual inspection.

3. Non-Functional Assumptions (Quality Requirements)
Performance: The application utilizes a Background Worker Thread architecture. This ensures that the heavy file I/O and encoding processes do not freeze the User Interface (GUI), allowing the window to be moved or minimized during operation.

Dependencies: The system is strictly dependent on external tools. It requires ffmpeg and magick (ImageMagick) to be installed and accessible in the system's global environment PATH.

Robustness: The system includes self-protection mechanisms, such as ignoring its own output directories (output_MP4) and temporary folders (_temp_frames) to effectively prevent infinite recursion loops.

II. Technical Specification (Architectural Level)
1. Technology Stack
Programming Language: C++ (Standard C++17 or newer recommended due to std::filesystem).

Main Frameworks & Libraries:

Win32 API: For GUI creation, message handling, and window management.

Standard Template Library (STL): Specifically std::filesystem, std::thread, std::vector, and std::atomic.

External Engines (Runtime Dependencies):

FFmpeg: For video encoding (libx264 codec).

ImageMagick: For image processing and normalization.

Database: None. The file system serves as the data source and destination.

2. System Architecture (High Level)
Architecture Schema: Monolithic Desktop Application with Helper Thread.

The Main Thread handles the Window Message Loop (UI).

A single detached Worker Thread executes the business logic sequentially.

The application acts as a "Shell Wrapper" or "GUI Frontend" for CLI tools.

Data Flow:

Input: Application scans the disk for .jpg/.jpeg files in subdirectories.

Preprocessing: Selected images are copied and normalized by ImageMagick into a local _temp_frames directory.

Processing: FFmpeg reads the sequence from _temp_frames and encodes it into an .mp4 file.

Output: The result is saved to output_MP4/[RelativePath]/[FolderName].mp4.

Cleanup: Temporary files are deleted.

3. Code Structure and Conventions
Key Files: The solution is contained within a single translation unit (likely main.cpp).

Key Components:

wWinMain: Application entry point and message loop.

WindowProc: Handles UI events (WM_CREATE, WM_COMMAND).

ProcessingThread: The core logic function containing the directory iterator and system calls.

Settings: A simple POD (Plain Old Data) struct to pass UI configuration to the worker thread.

Design Patterns:

Command Pattern: Encapsulated in the executeCommand helper, which abstracts the complexity of _wsystem calls.

Worker Thread Pattern: Offloading blocking tasks to std::thread to maintain UI responsiveness.

4. Data Model (Entities)
Since there is no database, the entities are logical representations within the file system and memory:

Settings Object:

maxFrames (int): User limit on images.

crf (int): FFmpeg quality factor (lower is better).

preset (wstring): FFmpeg compression speed (e.g., "slow", "fast").

File System Entities:

Source Directory: The container of raw images.

Temp Frame: Intermediate JPG file (frame_X.jpg).

Target Video: Final MP4 output.

5. Implementation Details
State Management:

Global std::atomic<bool> isRunning prevents the user from spawning multiple processing threads simultaneously.

UI controls (hBtnStart) are explicitly disabled/enabled during the process lifecycle.

External Integrations:

FFmpeg Command: ffmpeg -y -framerate 5/6 -i ... -c:v libx264 ...

Note: Framerate is hardcoded to 5/6 (~0.83 fps), meaning each image lasts exactly 1.2 seconds.

ImageMagick Command: magick "input.jpg" -quality 100 "temp.jpg"

Error Handling:

Startup Checks: The thread immediately checks for the existence of magick and ffmpeg commands via _wsystem return codes.

Command Execution: If an external command returns a non-zero exit code, it is logged, and the specific file/frame is skipped or flagged as a failure in the GUI log.
