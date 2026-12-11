"""Command line: qfw extract | info | ls | get | put | text."""
import argparse
import sys
from pathlib import Path

from qfw import bst
from qfw.image import Firmware, extract_from_exe


def split_partition_path(path):
    label, _, inner = path.partition("/")
    return label, inner


def save_checked(firmware, output):
    firmware.fix_checksum()
    Path(output).write_bytes(firmware.data)
    written = Firmware(Path(output).read_bytes())
    if not written.checksum_ok():
        raise SystemExit(f"{output}: checksum wrong after writing")
    print(f"wrote {output}, checksum {written.stored_checksum():#010x}")


def command_extract(arguments):
    name, content = extract_from_exe(Path(arguments.exe).read_bytes())
    output = Path(arguments.directory) / name
    output.write_bytes(content)
    print(f"wrote {output} ({len(content)} bytes)")


def command_info(arguments):
    firmware = Firmware(Path(arguments.image).read_bytes())
    status = "ok" if firmware.checksum_ok() else f"WRONG, computed {firmware.computed_checksum():#010x}"
    print(f"size {len(firmware.data)}, version {firmware.version()} ({firmware.version_word().hex(' ')})")
    print(f"trailer names {firmware.trailer_names()}")
    print(f"byte sum {firmware.stored_checksum():#010x}: {status}")
    for offset, entry, segments in firmware.elf_images():
        print(f"ELF at {offset:#x}, entry {entry:#x}")
        for file_offset, address, file_size, memory_size in segments:
            packed = " (compressed)" if firmware.is_compressed(file_offset, file_size, memory_size) else ""
            print(f"    {address:#010x} from {file_offset:#x}, {file_size:#x} bytes in file, {memory_size:#x} in memory{packed}")
    for volume in firmware.fat_partitions():
        print(f"FAT16 {volume.label} at {volume.base:#x}, {len(volume.files())} files")


def command_ls(arguments):
    firmware = Firmware(Path(arguments.image).read_bytes())
    for volume in firmware.fat_partitions():
        for entry in volume.files():
            print(f"{volume.label}/{entry.path:44s} {entry.size:9d}")


def command_get(arguments):
    firmware = Firmware(Path(arguments.image).read_bytes())
    label, inner = split_partition_path(arguments.path)
    Path(arguments.output).write_bytes(firmware.partition(label).read(inner))


def command_put(arguments):
    firmware = Firmware(Path(arguments.image).read_bytes())
    label, inner = split_partition_path(arguments.path)
    firmware.partition(label).replace(inner, Path(arguments.file).read_bytes())
    save_checked(firmware, arguments.output)


def language_path(language):
    return f"STRING/{language.upper()}.BST"


def command_text(arguments):
    firmware = Firmware(Path(arguments.image).read_bytes())
    volume = firmware.partition("RESOURCE_A")
    header, strings = bst.decode(volume.read(language_path(arguments.language)))
    if arguments.set is None:
        for index, text in enumerate(strings):
            if arguments.grep is None or arguments.grep.lower() in text.lower():
                print(f"{index:4d} {text!r}")
        return
    index, text = arguments.set
    strings[int(index)] = text
    volume.replace(language_path(arguments.language), bst.encode(header, strings))
    save_checked(firmware, arguments.output)


def main(argv=None):
    parser = argparse.ArgumentParser(prog="qfw", description=__doc__)
    commands = parser.add_subparsers(required=True)

    extract = commands.add_parser("extract", help="take fwdc601p.bin out of Pentax's .EXE updater")
    extract.add_argument("exe")
    extract.add_argument("directory")
    extract.set_defaults(run=command_extract)

    info = commands.add_parser("info", help="checksum, version, ELF images and FAT partitions")
    info.add_argument("image")
    info.set_defaults(run=command_info)

    listing = commands.add_parser("ls", help="list the files in the FAT partitions")
    listing.add_argument("image")
    listing.set_defaults(run=command_ls)

    get = commands.add_parser("get", help="copy a file out, e.g. RESOURCE_A/FD_TEMP.BIN")
    get.add_argument("image")
    get.add_argument("path")
    get.add_argument("output")
    get.set_defaults(run=command_get)

    put = commands.add_parser("put", help="replace a file in place and fix the checksum")
    put.add_argument("image")
    put.add_argument("path")
    put.add_argument("file")
    put.add_argument("output")
    put.set_defaults(run=command_put)

    text = commands.add_parser("text", help="show menu text, or change one string and fix the checksum")
    text.add_argument("image")
    text.add_argument("language", help="file name in STRING/, e.g. ENGLISH")
    text.add_argument("--grep")
    text.add_argument("--set", nargs=2, metavar=("INDEX", "TEXT"))
    text.add_argument("--output")
    text.set_defaults(run=command_text)

    arguments = parser.parse_args(argv)
    if getattr(arguments, "set", None) is not None and not arguments.output:
        parser.error("--set needs --output")
    arguments.run(arguments)
    return 0


if __name__ == "__main__":
    sys.exit(main())
