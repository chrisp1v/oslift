// Installing oslift's dyld hook into another process, which has to happen before dyld resolves
// the main executable's imports: the only window is a process launched suspended.
#ifndef OSLIFT_HOOKCORE_H
#define OSLIFT_HOOKCORE_H

#include <mach/mach.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>

#ifndef OSLIFT_DYLD_PATH
#define OSLIFT_DYLD_PATH "/var/jb/basebin/gen/dyld"
#endif

#define OSLIFT_SYM_RESOLVE_SYMBOL \
	"__ZNK5dyld46Loader13resolveSymbolER11DiagnosticsRNS_12RuntimeStateEiPKcbbU13block_" \
	"pointerFvjjRKNS0_14ResolvedSymbolEEb"
#define OSLIFT_SYM_MAKE_SEGMENTS_READ_ONLY \
	"__ZNK5dyld46Loader20makeSegmentsReadOnlyERNS_12RuntimeStateE"

// Offset of `symbol` within the dyld at `dyld_path`, or 0. Never hardcoded: Dopamine
// regenerates gen/dyld on every jailbreak. dyld's __TEXT has vmaddr 0, so a symbol's value is
// also its offset from the load address.
uint64_t oslift_symbol_offset(const char *dyld_path, const char *symbol);

// Base address of dyld inside `task`, or 0. dyld_all_image_infos cannot be used instead: this
// early it still holds uninitialised garbage.
uint64_t oslift_find_dyld(task_t task);

// Patches resolveSymbol in `task` so every two-level import is resolved by dyld's own flat
// search, which reaches oslift's shim, and one nothing supplies binds to 0 instead of failing the
// launch. Requires the process to have been marked debugged first, or writing its text fails.
// True without writing anything when the hook is already there.
bool oslift_install_hook(task_t task, uint64_t dyld_base, uint64_t resolve_offset);

// Whether resolveSymbol in `task` already branches to a hook: the process was hooked before, by
// this daemon or an earlier run of it.
bool oslift_hook_installed(task_t task, uint64_t dyld_base, uint64_t resolve_offset);

// Neutralises dyld4::Loader::makeSegmentsReadOnly, leaving __DATA_CONST writable.
bool oslift_keep_data_const_writable(task_t task, uint64_t dyld_base, uint64_t offset);

// Marks `pid` as debugged via the jailbreak, permitting invalid code pages in it.
bool oslift_set_debugged(pid_t pid, char **envp);

#endif
