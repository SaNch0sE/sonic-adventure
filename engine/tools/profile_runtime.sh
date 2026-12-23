#!/bin/bash
# LLVM's profile runtime for the PlayStation Vita, which a recording build links (NATIVE_PROFILE=record).
# usage: engine/tools/profile_runtime.sh LLVM_PROJECT OUT.a
# LLVM_PROJECT is LLVM's source at the version clang --version gives, as a profile's format is that version's. Only its
# compiler-rt/lib/profile and compiler-rt/include are read. The Vita takes the program's sections as Linux does, with
# what newlib lacks written here: there are no build IDs, and no file is mapped, which only the modes this port doesn't use
# ask for. env: VITASDK, CC (clang), AR (arm-vita-eabi-ar)
set -e
[ $# = 2 ] || { sed -n '2,/^set /p' "$0" | sed '$d'; exit 2; }
src=$1/compiler-rt; out=$2
[ -f "$src/lib/profile/InstrProfiling.c" ] || { echo "$1: no compiler-rt/lib/profile" >&2; exit 1; }
: "${VITASDK:?}"
work=$(mktemp -d); trap 'rm -rf "${work:?}"' EXIT
mkdir "$work/sys"; : > "$work/elf.h"; : > "$work/link.h"
cat > "$work/sys/mman.h" <<'C'
#include <sys/types.h>
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_FIXED 0x10
#define MAP_FAILED ((void *)-1)
#define MADV_DONTNEED 4
void *mmap(void *at, size_t size, int protection, int flags, int file, off_t offset);
int munmap(void *at, size_t size);
int madvise(void *at, size_t size, int advice);
C
cat > "$work/lacking.c" <<'C'
#include <errno.h>
#include <sys/mman.h>
void *mmap(void *at, size_t size, int protection, int flags, int file, off_t offset)
{
    errno = ENOSYS;
    return MAP_FAILED;
}
int munmap(void *at, size_t size) { return 0; }
int madvise(void *at, size_t size, int advice) { return 0; }
int getpagesize(void) { return 4096; }
int lprofGetHostName(char *name, int size) { return -1; }
/* what counted code asks for, so that the runtime is linked. LLVM's own writes the counts as the program exits, which
 * the Vita's never does: engine/vita/runner.c writes them */
int __llvm_profile_runtime;
C
flags=(--target=armv7a-none-eabihf -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -fno-short-enums -O2 -w -nostdlibinc
    -I"$work" -isystem "$VITASDK/arm-vita-eabi/include" -DCOMPILER_RT_HAS_ATOMICS=1 -I"$src/include" -I"$src/lib/profile")
for file in "$work/lacking.c" "$src"/lib/profile/InstrProfiling{,Buffer,File,Internal,Merge,MergeFile,NameVar,PlatformLinux,Util,Value,VersionVar,Writer}.c; do
    linux=(); case $file in *PlatformLinux.c) linux=(-D__linux__) ;; esac
    "${CC:-clang}" "${flags[@]}" "${linux[@]}" -c "$file" -o "$work/$(basename "$file" .c).o"
done
rm -f "$out"; "${AR:-$VITASDK/bin/arm-vita-eabi-ar}" rcs "$out" "$work"/*.o
echo "$out"
