#!/usr/bin/env python3
import pathlib
import re
import subprocess

GENERIC_DEFINES = [
    "-D__BITS_PER_LONG=64",
    "-D__ARCH_WANT_RENAMEAT",
    "-D__ARCH_WANT_NEW_STAT",
    "-D__ARCH_WANT_SET_GET_RLIMIT",
    "-D__ARCH_WANT_SYS_CLONE3",
    "-D__ARCH_WANT_MEMFD_SECRET",
]


def header_path(name):
    out = subprocess.run(["cc", "-E", "-H", "-x", "c", "-"], input="#include <%s>\n" % name,
                         capture_output=True, text=True, check=True)
    return out.stderr.splitlines()[0].lstrip(". ").strip()


def names(path):
    source = pathlib.Path(path).read_text()
    return sorted(set(re.findall(r"#define __NR3264_(\w+)\s", source)) |
                  set(re.findall(r"#define __NR_(\w+)\s", source)))


def numbers(header, defines, candidates):
    source = "#include <%s>\n" % header
    source += "".join("long long v_%s = __NR_%s;\n" % (name, name) for name in candidates)
    out = subprocess.run(["cc", "-E", "-P"] + defines + ["-"], input=source,
                         capture_output=True, text=True, check=True)
    table = {}
    for match in re.finditer(r"long long v_(\w+) = ([^;]+);", out.stdout):
        expression = match.group(2).strip()
        if re.fullmatch(r"[0-9()+ ]+", expression):
            table[match.group(1)] = eval(expression)
    for name in ("syscalls", "arch_specific_syscall"):
        table.pop(name, None)
    return table


def main():
    x86 = numbers("asm/unistd_64.h", [], names(header_path("asm/unistd_64.h")))
    arm = numbers("asm-generic/unistd.h", GENERIC_DEFINES,
                  names(header_path("asm-generic/unistd.h")))
    calls = sorted(set(x86) | set(arm))
    cpp = ["#ifndef FOUNDATION_LINUX_SYSCALLS_HPP", "#define FOUNDATION_LINUX_SYSCALLS_HPP", "",
           "#include <string_view>", "", "namespace foundation {", "",
           "struct LinuxSyscall {", "    std::string_view name;", "    int x86_64;",
           "    int aarch64;", "};", "", "inline constexpr LinuxSyscall linuxSyscalls[] = {"]
    cpp += ['    {"%s", %d, %d},' % (name, x86.get(name, -1), arm.get(name, -1)) for name in calls]
    cpp += ["};", "", "} // namespace foundation", "", "#endif", ""]
    pathlib.Path("compiler/include/foundation/linux_syscalls.hpp").write_text("\n".join(cpp))
    selfhost = ["package foundation.compiler", "", "struct linuxSyscallNumber {",
                "    x86_64 u64", "    aarch64 u64", "}", "",
                "fn linuxSyscallNumbers(name String) Option<linuxSyscallNumber> {"]
    selfhost += ['    if name == "%s" return .Some(linuxSyscallNumber { x86_64 = %d aarch64 = %d })'
                 % (name, x86.get(name, -1) + 1, arm.get(name, -1) + 1) for name in calls]
    selfhost += ["    .None", "}", ""]
    pathlib.Path("compiler/selfhost/src/linux_syscalls.fn").write_text("\n".join(selfhost))


if __name__ == "__main__":
    main()
