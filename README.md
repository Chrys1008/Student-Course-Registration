# Student Course Registration

A C++ project containing two separate Qt desktop applications (`admin_app` and `student_app`), built with CMake and backed by a shared SQLite database.

## Features

**Admin (`admin_app`)**
- Login window (default credentials: `admin` / `admin`)
- List of all student logins (IDs only, passwords are never displayed)
- Add a student login
- Change a student's ID or password
- Delete a student login (with confirmation)

**Student (`student_app`)**
- Login window with student ID and password (3 attempts)
- Placeholder home screen, ready for course list, registration and schedule views

## Project Structure

```text
.
├── Admin/
│   └── main.cpp         # Admin login + credential manager (Qt Widgets)
├── Student/
│   └── main.cpp         # Student login (Qt Widgets)
├── common/
│   └── db.h             # Shared SQLite helpers (tables, login checks, add/change/delete)
├── sqlite/              # SQLite amalgamation: sqlite3.c, sqlite3.h, sqlite3ext.h
├── CMakeLists.txt
└── README.md
```

`registration.db` is created automatically the first time either app runs. It lives next to `CMakeLists.txt` and is shared by both apps, so credentials added in Admin work immediately in Student. It should not be committed (see [Git](#git)).

## Prerequisites

- **C++17** compatible compiler (`g++`, `clang++`)
- **CMake** 3.16 or higher
- **Qt 6** with the Widgets module (developed with Qt 6.8.3)
- **SQLite amalgamation** (`sqlite3.c` and `sqlite3.h`) in `sqlite/`. It is compiled directly into both apps, so no system SQLite package is needed.

### Windows (MinGW)

Install Qt with the [Qt Online Installer](https://www.qt.io/download-qt-installer-oss), selecting:
- **Qt 6.8.3 → MinGW 13.1.0 64-bit**
- **Build Tools → MinGW 13.1.0 64-bit**

Use the MinGW compiler that ships with Qt (for example `C:/Qt/Tools/mingw1310_64`). Mixing in a different MinGW version can cause link errors or crashes at startup.

### Linux / macOS

Install Qt 6 with the Qt Online Installer or your package manager (for example `qt6-base-dev` on Debian/Ubuntu).

## Build Instructions

Replace the Qt path with the location of your own Qt installation.

### Windows (PowerShell)

```powershell
cmake -S . -B build -G "MinGW Makefiles" `
  -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64 `
  -DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe `
  -DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe
cmake --build build
```

### Linux / macOS

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=~/Qt/6.8.3/<kit>
cmake --build build
```

`<kit>` is the folder for your platform inside the Qt version directory, such as `gcc_64` on Linux or `macos` on macOS. If Qt was installed from your package manager, `-DCMAKE_PREFIX_PATH` is usually not needed.

If you change compilers or Qt versions, delete the `build/` folder first, because CMake caches those settings.

## Running the Applications

On **Windows (PowerShell)**, Qt's DLLs must be findable. Either add Qt's folders to `PATH` for the current terminal:

```powershell
$env:PATH = "C:\Qt\6.8.3\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;$env:PATH"
.\build\admin_app.exe
.\build\student_app.exe
```

or copy the DLLs next to each executable once with `windeployqt`:

```powershell
C:\Qt\6.8.3\mingw_64\bin\windeployqt.exe build\admin_app.exe
C:\Qt\6.8.3\mingw_64\bin\windeployqt.exe build\student_app.exe
```

On **Linux**:

```bash
./build/admin_app
./build/student_app
```

On **macOS**, Qt executables may be built as app bundles, in which case use `open build/admin_app.app` and `open build/student_app.app`.

*(Note: with multi-config generators such as Visual Studio, look inside `build/Debug/` or `build/Release/`.)*

## Getting Started

1. Run `admin_app` and log in with `admin` / `admin`.
2. Add a student, for example ID `1001` with any password.
3. Run `student_app` and log in with that ID and password.

## Git

Do not commit build output or local data. Add these to `.gitignore`:

```text
build/
registration.db
```

Do not commit machine-specific Qt paths either. Each developer passes their own `-DCMAKE_PREFIX_PATH`.

## Notes

- Passwords are currently stored as plain text in `registration.db`. This is fine for development, but should be replaced with salted hashes before real use.
- The default admin account is created only while the `admins` table is empty. There is no UI yet to change the admin password.
- When adding tables that reference students (such as registrations), use `ON UPDATE CASCADE ON DELETE CASCADE` and run `PRAGMA foreign_keys = ON` after opening the database, so renaming or deleting a student doesn't leave orphaned rows.