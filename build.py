import argparse
import shutil
import subprocess
import sys
from enum import Enum
from pathlib import Path
from typing import LiteralString

COMPILER = ""
STD="-std=c++20"
INC="-I./include -isystem ./include/lib"
WARNINGS="-Wall -Wextra -Wconversion -Wsign-conversion -Wpedantic -Werror -fno-exceptions"
COMPILER_SPECIFIC = "-MMD"
LINKER_SPECIFIC=""

COMPILE_FLAGS=""
COMPILE_FLAGS_FILENAME = ".compile_flags"
LINK_FLAGS=""
LINK_FLAGS_FILENAME = ".link_flags"

class BuildMode(Enum):
    RELEASE = 0
    DEBUG = 1
    
MODE=BuildMode.RELEASE
DEBUG_FLAGS="-g -O0"
RELEASE_FLAGS="-O3 -flto -DNDEBUG"

SOURCE_FOLDER=Path("./src")
INCLUDE_FOLDER=Path("./include")
BUILD_FOLDER=Path("./build")
DEBUG_BUILD_FOLDER=(BUILD_FOLDER / "debug")
RELEASE_BUILD_FOLDER=(BUILD_FOLDER / "release")
BIN_BUILD_FOLDER=(BUILD_FOLDER / "bin")
CPP_FILES=[]
OBJECT_FILES=[]
BUILD_FLAGS_CHANGED=False

def build_file_changed(fileName: str, currentFlags: str) -> bool:
    build_file = DEBUG_BUILD_FOLDER / fileName if is_debug_mode() else RELEASE_BUILD_FOLDER / fileName
    if not build_file.exists():
        return True

    with open(build_file, "r") as f:
        flags = f.read()
        if flags != currentFlags:
            return True
    return False


def set_build_flags_changed():
    global BUILD_FLAGS_CHANGED
    BUILD_FLAGS_CHANGED = build_file_changed(COMPILE_FLAGS_FILENAME, COMPILE_FLAGS)
    if BUILD_FLAGS_CHANGED:
        return
    BUILD_FLAGS_CHANGED = build_file_changed(LINK_FLAGS_FILENAME, LINK_FLAGS)


def write_build_flags(fileName: str, flags: str):
    build_file = DEBUG_BUILD_FOLDER / fileName if is_debug_mode() else RELEASE_BUILD_FOLDER / fileName
    with open(build_file, "w") as f:
        f.write(flags)


def build_compile_flags():
    global COMPILE_FLAGS
    COMPILE_FLAGS = f"{COMPILER} {STD} {INC} {WARNINGS} {COMPILER_SPECIFIC} -c "
    if is_debug_mode():
        COMPILE_FLAGS += DEBUG_FLAGS
    else:
        COMPILE_FLAGS += RELEASE_FLAGS
    

def build_link_flags():
    global LINK_FLAGS
    LINK_FLAGS = f"{COMPILER} {LINKER_SPECIFIC} -o "

    if is_debug_mode():
        LINK_FLAGS += f"{BIN_BUILD_FOLDER}/debug "
        LINK_FLAGS += DEBUG_FLAGS
    else:
        LINK_FLAGS += f"{BIN_BUILD_FOLDER}/release "
        LINK_FLAGS += RELEASE_FLAGS


def set_build_flags():
    build_compile_flags()
    build_link_flags()
    set_build_flags_changed()


def create_main_build_directories():
    BUILD_FOLDER.mkdir(exist_ok=True)
    DEBUG_BUILD_FOLDER.mkdir(exist_ok=True)
    RELEASE_BUILD_FOLDER.mkdir(exist_ok=True)
    BIN_BUILD_FOLDER.mkdir(exist_ok=True)

def is_debug_mode() -> bool:
    global MODE
    return MODE == BuildMode.DEBUG


def to_object_path(path: Path) -> Path:
    build_folder = DEBUG_BUILD_FOLDER if is_debug_mode() else RELEASE_BUILD_FOLDER
    target_path = path if path.is_dir() else path.with_suffix(".o")
    return build_folder / target_path


def build_compile_command(file: str) -> list[str]:
    command = f"{COMPILE_FLAGS} {file} -o "
    command += f"{to_object_path(Path(file))}"

    return command.split()


def get_cpp_files():
    global CPP_FILES, SOURCE_FOLDER, MODE
    CPP_FILES=[]

    if not SOURCE_FOLDER.is_dir():
        print(f"Source folder invalid: {SOURCE_FOLDER}")
        exit(1)

    for path, dirs, files in SOURCE_FOLDER.walk():
        for file in files:
            if file.endswith(".cpp"):
                CPP_FILES.append(f"{path}/{file}")

        object_file_dir = to_object_path(path)

        if not object_file_dir.is_dir():
            object_file_dir.mkdir(parents=True, exist_ok=True)


def get_object_files():
    global OBJECT_FILES, BUILD_FOLDER
    OBJECT_FILES=[]

    if not BUILD_FOLDER.is_dir():
        print(f"Build folder invalid: {BUILD_FOLDER}")
        exit(1)

    for file in CPP_FILES:
        OBJECT_FILES.append(to_object_path(Path(file)))


def parse_dep_file(path: Path) -> list[str]:
    dep_line = ""
    with path.open("r") as f:
        dep_line = f.read()
    dep_line = dep_line.replace("\\\n", " ")

    dependancies = dep_line.split(":", 1)
    if len(dependancies) != 2:
        print(f"Something is wrong with {path} dependancy file.")
        exit(1)

    return dependancies[1].split()


def needs_compilation(src_file: str) -> bool:
    global BUILD_FLAGS_CHANGED
    if BUILD_FLAGS_CHANGED:
        return True

    src_path = Path(src_file)
    object_path = to_object_path(src_path)
    dep_path = object_path.with_suffix(".d")

    if not object_path.exists() or not dep_path.exists():
        return True

    ob_last_modified = object_path.stat().st_mtime

    dependancies = parse_dep_file(dep_path)
    for file in dependancies:
        if not Path(file).exists():
            return True
        if Path(file).stat().st_mtime > ob_last_modified:
            return True

    return False


def compile_files():
    get_cpp_files()

    print("[1/2] Compiling project files...")
    for file in CPP_FILES:
        if not needs_compilation(file):
            continue

        print(f"  -> {file}")
        result = subprocess.run(build_compile_command(file))
        if result.returncode != 0:
            print(f"Compiling {file} failed!")
            exit(result.returncode)

    get_object_files()

    bin_path = BIN_BUILD_FOLDER / ("debug" if is_debug_mode() else "release")
    if bin_path.exists() and all(obj.stat().st_mtime <= bin_path.stat().st_mtime for obj in OBJECT_FILES):
        print("Nothing needs building. Done!")
        exit(0)


def build_link_command() -> list[str] | list[LiteralString]:
    global LINK_FLAGS

    command_list = LINK_FLAGS.split()
    command_list.extend(OBJECT_FILES)

    return command_list


def link_object_files():
    print("[2/2] Linking project files...")
    result = subprocess.run(build_link_command())
    if result.returncode != 0:
        print(f"Linking failed!")
        exit(result.returncode)


def cleanup():
    write_build_flags(COMPILE_FLAGS_FILENAME, COMPILE_FLAGS)
    write_build_flags(LINK_FLAGS_FILENAME, LINK_FLAGS)


def resolve_compiler(requested: str | None) -> str:
    if requested:
        if shutil.which(requested) is None:
            print(f"Requested compiler '{requested}' not found in PATH.", file=sys.stderr)
            sys.exit(1)
        return requested

    for candidate in ("clang++", "g++"):
        if shutil.which(candidate) is not None:
            return candidate

    print("No supported C++ compiler found in PATH (tried clang++, g++).", file=sys.stderr)
    sys.exit(1)


def main():
    global MODE, BUILD_FOLDER, COMPILER
    parser = argparse.ArgumentParser()
    parser.add_argument("build_mode", 
                        help="Build mode: debug (d) or release (r). Defaults to release.",
                        choices=["debug", "release", "d", "r"], 
                        default="r", nargs="?")
    parser.add_argument(
        "-c",
        "--compiler",
        help="C++ compiler to use (defaults to clang++, then g++).",
        default=None,
    )
    args = parser.parse_args()

    COMPILER = resolve_compiler(args.compiler)
    if args.build_mode:
        MODE = BuildMode.DEBUG if args.build_mode == "debug" or args.build_mode == "d" else BuildMode.RELEASE

    print(f"Building in {"debug" if is_debug_mode() else "release"} mode with {COMPILER}...")

    create_main_build_directories()
    set_build_flags()
    compile_files()
    link_object_files()
    cleanup()

    print(f"Done! Project built in {"debug" if is_debug_mode() else "release"} mode with {COMPILER}.")

if __name__ == "__main__":
    main()