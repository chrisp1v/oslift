// Forwarders: an isolation: overload whose older entry point this OS has, reached by moving the
// argument registers past the dropped parameter down by two (shuffle), or a typed-throws dispatch
// thunk reaching its protocol extension member by rotating the error buffer past Self's metadata
// and witness table (rotate); with its Tu record.
//
//   shuffle  a forwarder to the older entry point with the isolated parameter's registers closed
//            up; the report's "target", "first" and "count" say to what and which registers
//   rotate   a dispatch thunk's forwarder to its protocol extension member; "target" and "first",
//            the register the error buffer arrives in
#include "mklayer.h"
#include "mklayer_arm64.h"
#include "abirewrite.h"

#include <dlfcn.h>
#include <ptrauth.h>
#include <stdlib.h>
#include <string.h>

// A forwarder's 24 bytes in __DATA: its async function pointer -- relative entry and context size
// -- then the forwarder's own offset from the record, which the bind copies into the entry, and
// the target's entry point, which the forwarder loads and branches to. Writable, unlike the stubs'
// records in __TEXT, because the size is only known once the target is.
#define FWD_UNIT 24u

// ---- the plan ----

// The integer registers a function's context adds after its formal parameters -- generic metadata
// and witness tables -- or -1 with `why` set. Counted high on purpose. A method of a generic
// struct is passed its Self metadata, one register (swiftc 6.4 hands TaskGroup<T>.next(isolation:)
// the TaskGroup<T> metadata in x3), and this counts the type's key arguments, of which there is at
// least one; an imported protocol has no witness table and is counted as having one. Too many
// only moves a register nothing reads, or refuses; too few would leave an argument behind.
static int context_registers(const char *sym, const struct abi_signature *sig, char *why,
                             size_t whylen) {
	const char *body = !strncmp(sym, "_$s", 3) ? sym + 3 : !strncmp(sym, "$s", 2) ? sym + 2 : NULL;
	char member[160];
	snprintf(member, sizeof member, "%zu%s", strlen(sig->member), sig->member);
	const char *m = body ? strstr(body, member) : NULL;
	while (m && m > body && m[-1] >= '0' && m[-1] <= '9') m = strstr(m + 1, member);
	if (!m) {
		snprintf(why, whylen, "its member name is not spelled out in the mangling");
		return -1;
	}
	char ctx[512];
	size_t cl = (size_t)(m - body);
	if (!cl || cl >= sizeof ctx) { snprintf(why, whylen, "no context"); return -1; }
	memcpy(ctx, body, cl);
	ctx[cl] = 0;
	// A module: the standard library's `s`, or one length-prefixed name and nothing after it.
	if (!strcmp(ctx, "s")) return 0;
	char *after;
	unsigned long idl = strtoul(ctx, &after, 10);
	if (after != ctx && strlen(after) == idl) return 0;

	char name[600];
	if (sig->thunk) {
		snprintf(name, sizeof name, "$s%sMp", ctx);
		if (!os_sym(name)) {
			snprintf(why, whylen, "a dispatch thunk of a protocol this OS has no descriptor for");
			return -1;
		}
		return 2;                                     // Self's metadata and witness table
	}
	if (sig->extension[0]) {
		char ext[96];
		if (!strcmp(sig->extension, "Swift")) snprintf(ext, sizeof ext, "sE");
		else snprintf(ext, sizeof ext, "%zu%sE", strlen(sig->extension), sig->extension);
		size_t el = strlen(ext);
		if (cl <= el || strcmp(ctx + cl - el, ext)) {
			snprintf(why, whylen, "an extension whose module this cannot find in the mangling");
			return -1;
		}
		ctx[cl - el] = 0;
		snprintf(name, sizeof name, "$s%sMp", ctx);
		// An imported protocol has no Swift descriptor, but its kind is in the mangling.
		if (ctx[cl - el - 1] == 'P' || os_sym(name)) return 2;
		snprintf(why, whylen, "an extension of a type, whose constraints this does not read");
		return -1;
	}
	snprintf(name, sizeof name, "$s%sMn", ctx);
	const uint32_t *desc = os_sym(name);
	if (!desc) {
		snprintf(why, whylen, "no descriptor on this OS for its context, %s", ctx);
		return -1;
	}
	if (!(desc[0] & 0x80)) return 0;                  // not generic
	// NumKeyArguments, in the generic header that follows the descriptor proper: 28 bytes of
	// struct or enum, then the instantiation cache and pattern, NumParams and NumRequirements.
	// A generic class's methods take its arguments from self, which no probe has checked a
	// shuffle with, so a class is refused rather than counted.
	switch (desc[0] & 0x1f) {
	case 17: case 18: return ((const uint16_t *)(const void *)desc)[20];
	}
	snprintf(why, whylen, "a context of descriptor kind %u%s", desc[0] & 0x1f,
	         (desc[0] & 0x1f) == 16 ? ", a generic class, whose methods no probe has checked" : "");
	return -1;
}

// Where `p` is, if a forwarder may branch there: the Swift runtime, a library the app links, or
// the pack, whose hand-written forwards are what a rotation usually reaches. NULL otherwise.
static const char *forward_library(const void *p) {
	Dl_info info;
	if (!p || !dladdr(ptrauth_strip(p, ptrauth_key_function_pointer), &info) || !info.dli_fname)
		return NULL;
	if (!strncmp(info.dli_fname, "/usr/lib/swift/", 15)) return info.dli_fname;
	if (pack_image && !strcmp(info.dli_fname, pack_image)) return info.dli_fname;
	for (unsigned i = 0; i < n_app_libs; i++)
		if (!strcmp(app_libs[i], info.dli_fname)) return info.dli_fname;
	return NULL;
}

// An async target as the bind will find it: its entry and its Tu record in one library that is
// one of the above, the record leading to that entry and declaring a frame. Returns the library,
// or NULL with `why` set. `lookup` is the pack's handle for a target the pack defines.
static const char *async_target(void *lookup, const char *target, char *why, size_t whylen) {
	char tu[8192];
	const char *bare = target[0] == '_' ? target + 1 : target;
	snprintf(tu, sizeof tu, "%sTu", bare);
	void *fn = dlsym(lookup, bare);
	const int32_t *rec = dlsym(lookup, tu);
	if (!fn || !rec) {
		snprintf(why, whylen, "%s does not resolve", fn ? "its Tu record" : "it");
		return NULL;
	}
	if (lookup != RTLD_DEFAULT && pack_stub(fn)) {
		snprintf(why, whylen, "the pack only stubs it");
		return NULL;
	}
	const char *lib = forward_library(fn);
	const char *tulib = forward_library(rec);
	if (!lib || !tulib || strcmp(lib, tulib)) {
		snprintf(why, whylen, "it is not in the runtime, the app's libraries or the pack");
		return NULL;
	}
	const char *entry = (const char *)rec + rec[0];
	if ((const void *)entry != ptrauth_strip(fn, ptrauth_key_function_pointer)) {
		snprintf(why, whylen, "its Tu record leads somewhere other than its entry point");
		return NULL;
	}
	if (!rec[1]) {
		snprintf(why, whylen, "its Tu record declares no context size");
		return NULL;
	}
	return lib;
}

struct plan { int alias, first, count; };

// Whether `newer`, an isolation: overload, is `older` with the isolated parameter taken out of the
// registers, and which registers that moves. Both signatures are read off the OS's demangler and
// have to agree on everything else -- parameters, result, effects and generic clause -- since the
// name edit alone does not say the older one is the same function.
static int plan_shuffle(const char *newer, const char *older, struct plan *p, char *why,
                        size_t whylen) {
	char *dn = demangle_sym(newer), *dold = demangle_sym(older);
	struct abi_signature *ns = malloc(sizeof *ns), *os = malloc(sizeof *os);
	int ok = 0;
	if (!dn || !dold || !ns || !os) {
		snprintf(why, whylen, "this OS's demangler cannot read %s", dn ? "the older name" : "it");
	} else if (!abirewrite_signature(newer, dn, ns)) {
		snprintf(why, whylen, "%s", ns->why);
	} else if (!abirewrite_signature(older, dold, os)) {
		snprintf(why, whylen, "the older one: %s", os->why);
	} else if (ns->iso < 0 || os->iso >= 0) {
		snprintf(why, whylen, "the isolated parameter is not where the name edit put it");
	} else if (!ns->async) {
		snprintf(why, whylen, "not async; every isolation: overload measured is");
	} else if (ns->thunk) {
		// witness_method passes Self's metadata and witness table where method convention does,
		// but no probe has run a shuffle through a dispatch thunk.
		snprintf(why, whylen, "a dispatch thunk, which no probe has checked a shuffle through");
	} else if (!ns->indirect && strcmp(ns->result, "()")) {
		// A direct result comes back in registers and moves no argument, but the probes have
		// only checked void and indirect results, so that is all this takes.
		snprintf(why, whylen, "a direct result, which no probe has checked a shuffle with");
	} else if (strcmp(ns->params, os->params) || strcmp(ns->result, os->result) ||
	           strcmp(ns->generics, os->generics) || strcmp(ns->member, os->member) ||
	           strcmp(ns->extension, os->extension) || ns->async != os->async ||
	           ns->throws != os->throws || ns->thunk != os->thunk) {
		snprintf(why, whylen, "the older signature differs in more than the isolated parameter");
	} else {
		int ctx = context_registers(newer, ns, why, whylen);
		int total = ctx < 0 ? 0 : ns->formal + ctx + ns->own_generic;
		if (ctx < 0) {
			// why is set
		} else if (total > 8) {
			snprintf(why, whylen, "%d argument registers, which spills past x7", total);
		} else {
			p->first = ns->iso;
			p->count = total - (ns->iso + 2);
			p->alias = p->count == 0;
			ok = 1;
		}
	}
	free(dn); free(dold); free(ns); free(os);
	return ok;
}

// Whether `thunk`, a typed-throws dispatch thunk, can reach `member`, its protocol extension
// member, by rotation, and from which register. witness_method passes the indirect error buffer
// before Self's metadata and witness table, and method convention after them. tools/thunkgen.py
// measured that off the body with otool; on the phone tools/fwdprobe's rotate.spy hands a
// recording member the same x0-x5 through this rotation as through a direct call. Where the three
// start is read off the signature: after the indirect result and every formal parameter.
static int plan_rotate(const char *thunk, const char *member, struct plan *p, char *why,
                       size_t whylen) {
	char *ut = abirewrite_untyped_throws(thunk), *um = abirewrite_untyped_throws(member);
	char *dt = ut ? demangle_sym(ut) : NULL, *dm = um ? demangle_sym(um) : NULL;
	struct abi_signature *ts = malloc(sizeof *ts), *ms = malloc(sizeof *ms);
	int ok = 0;
	why[0] = 0;
	if (!ut || !um) {
		snprintf(why, whylen, "no typed throws clause to rotate the buffer of");
	} else if (!dt || !dm || !ts || !ms) {
		snprintf(why, whylen, "this OS's demangler cannot read it even untyped");
	} else if (!abirewrite_signature(ut, dt, ts)) {
		snprintf(why, whylen, "%s", ts->why);
	} else if (!abirewrite_signature(um, dm, ms)) {
		snprintf(why, whylen, "the member: %s", ms->why);
	} else if (!ts->thunk || ms->thunk || !ms->extension[0]) {
		snprintf(why, whylen, "not a dispatch thunk and an extension member");
	} else if (ts->own_generic || ms->own_generic) {
		snprintf(why, whylen, "generic parameters of its own, which sit beside Self's");
	} else if (strcmp(ts->params, ms->params) || strcmp(ts->result, ms->result) ||
	           strcmp(ts->member, ms->member) || ts->async != ms->async || ts->iso != ms->iso) {
		snprintf(why, whylen, "the member's signature is not the requirement's");
	} else if (!ts->async) {
		snprintf(why, whylen, "not async, so there is no Tu record to size the target from");
	} else if (context_registers(ut, ts, why, whylen) != 2 ||
	           context_registers(um, ms, why, whylen) != 2) {
		if (!*why) snprintf(why, whylen, "not Self's metadata and witness table alone");
	} else if (ts->formal + 3 > 8) {
		snprintf(why, whylen, "the error buffer, Self and its witness table spill past x7");
	} else {
		p->first = ts->formal;
		p->count = 3;
		p->alias = 0;
		ok = 1;
	}
	free(ut); free(um); free(dt); free(dm); free(ts); free(ms);
	return ok;
}

// Shuffle and rotate: a forwarder where the calling conventions differ by registers this can name.
// An isolation: overload whose older entry point this OS has is that entry with the isolated
// parameter's two registers taken out, so the registers after it move down by two and the call
// goes on, async context and all, to the older one -- which gives up SE-0420's isolation
// inheritance, as the hand-written forwards do; the caller hops back to its own actor after
// the call either way. A typed-throws dispatch thunk reaches its protocol extension member by
// rotating three registers, as tools/thunkgen.py's do.
//
// The target must resolve, with its Tu record, into the Swift runtime, a library the app links
// or the pack, and every register is counted from the signature the OS's demangler prints;
// what is off the allow-list keeps whatever it had. If nothing follows the isolated parameter
// the older entry point takes the same registers, and the symbol is an alias instead. A
// function and its Tu record go together, and a Tu record whose entry is not in the gap gets
// an entry of its own, not exported.
void fwd_plan(void) {
	for (unsigned i = 0, have = nsyms; i < have; i++) {
		if (!fallback_kind(syms[i].kind)) continue;
		const char *name = syms[i].name;
		size_t ln = strlen(name);
		int is_tu = ends(name, "Tu");
		char base[8192], tu[8192];
		snprintf(base, sizeof base, "%.*s", (int)(is_tu ? ln - 2 : ln), name);
		snprintf(tu, sizeof tu, "%sTu", base);
		int fi = is_tu ? find_sym(base) : (int)i;
		int ti = is_tu ? (int)i : find_sym(tu);
		if (is_tu && fi >= 0) continue;                    // taken with its entry
		if ((fi >= 0 && !fallback_kind(syms[fi].kind)) || (ti >= 0 && !fallback_kind(syms[ti].kind)))
			continue;
		int typed = abirewrite_typed_throws(base);
		int rotate = ends(base, "Tj") && typed;
		char *older[5];
		size_t n = rotate ? 0 : abirewrite_older(base, older, 4);
		if (!rotate && !n) continue;

		char why[256] = "";
		struct plan p = {0};
		char *target = NULL;
		const char *lib = NULL;
		int planned = 0;
		if (rotate) {
			target = abirewrite_method_sibling(base);
			if (!target) snprintf(why, sizeof why, "no protocol extension member to reach");
			lib = target ? async_target(RTLD_DEFAULT, target, why, sizeof why) : NULL;
			if (target && !lib && pack_handle)
				lib = async_target(pack_handle, target, why, sizeof why);
			// A member in the gap is the pack's to answer. One this layer answers itself is a
			// stub, which an app's lookup finds ahead of the pack's -- and the bind with it, which
			// would leave the thunk on its abort stub while the report called it a rotation.
			int mi = target ? find_sym(target) : -1;
			if (lib && mi >= 0 && syms[mi].kind != K_SKIP) {
				snprintf(why, sizeof why, "the member is in the gap and the pack does not answer it");
				lib = NULL;
			}
			if (lib) planned = plan_rotate(base, target, &p, why, sizeof why);
		} else if (typed) {
			snprintf(why, sizeof why, "typed throws, whose error buffer is one more argument");
			for (size_t k = 0; k < n; k++) free(older[k]);
		} else {
			// abi.py's spelling first, then the one that knows the parameter list's shape.
			char *dn = demangle_sym(base);
			struct abi_signature *sig = malloc(sizeof *sig);
			if (dn && sig && abirewrite_signature(base, dn, sig)) {
				char *shaped = abirewrite_older_shaped(base, sig);
				if (shaped) older[n++] = shaped;
			}
			free(dn);
			free(sig);
			for (size_t k = 0; k < n; k++) {
				if (!lib && (lib = async_target(RTLD_DEFAULT, older[k], why, sizeof why)))
					target = older[k];
				else
					free(older[k]);
			}
			if (lib) planned = plan_shuffle(base, target, &p, why, sizeof why);
		}
		if (!planned) {
			fprintf(stderr, "   not forwarded, left as it was: %s\n      %s%s%s\n", base,
			        target ? target : "", target ? ": " : "", why);
			stats.n_fwd_refused++;
			free(target);
			continue;
		}
		int os_lib = !pack_image || strcmp(lib, pack_image);
		if (p.alias) {
			// The same registers: the older name is the same function to its callers.
			unsigned ord = os_lib ? lib_ordinal(lib) : 0;
			if (!ord) { free(target); stats.n_fwd_refused++; continue; }
			if (fi >= 0) {
				syms[fi].kind = K_ALIAS; syms[fi].target = strdup(target);
				syms[fi].ordinal = ord; syms[fi].edited = 1;
				stats.n_fwd_alias++;
			}
			if (ti >= 0) {
				char rec[8192];
				snprintf(rec, sizeof rec, "%sTu", target);
				syms[ti].kind = K_ALIAS; syms[ti].target = strdup(rec);
				syms[ti].ordinal = ord; syms[ti].edited = 1;
				stats.n_fwd_alias++;
			}
			stats.n_alias += (fi >= 0) + (ti >= 0);
			fprintf(stderr, "   alias, nothing after the isolated parameter: %s\n      -> %s\n",
			        base, target);
			free(target);
			continue;
		}
		if (fi < 0) {
			fi = (int)add_sym(base);
			syms[fi].hidden = 1;
			syms[fi].synthetic = 1;
		}
		syms[fi].kind = K_FWD;
		syms[fi].fwd = rotate ? FWD_ROTATE : FWD_SHUFFLE;
		syms[fi].fwd_first = p.first;
		syms[fi].fwd_count = p.count;
		syms[fi].target = target;
		syms[fi].fwd_lib = strdup(lib);
		if (ti >= 0) { syms[ti].kind = K_FWD_TU; syms[ti].entry = (unsigned)fi; }
		// A load command for an OS library makes sure it is mapped by the time the bind runs; the
		// pack is loaded by whatever loads the shim, and naming it here would load it into
		// processes that never asked for it.
		if (os_lib) lib_ordinal(lib);
		if (rotate) {
			stats.n_rotate++;
			fprintf(stderr, "   rotate x%d-x%d: %s\n      -> %s\n", p.first, p.first + 2, base,
			        target);
		} else {
			stats.n_shuffle++;
			fprintf(stderr, "   shuffle x%d-x%d down to x%d: %s\n      -> %s\n", p.first + 2,
			        p.first + 1 + p.count, p.first, base, target);
		}
	}
}

// ---- the kinds ----

static const char *fwd_outcome(const struct sym *s, const char **hazard) {
	*hazard = NULL;
	return s->fwd == FWD_ROTATE ? "rotate" : "shuffle";
}

static const char *fwd_tu_outcome(const struct sym *s, const char **hazard) {
	return fwd_outcome(&syms[s->entry], hazard);
}

// What a forwarder reaches and which registers it moves, so trylayer can hold the code to it
// without deriving the plan a second time.
static void fwd_report(FILE *f, const struct sym *s) {
	const struct sym *e = s->kind == K_FWD ? s : &syms[s->entry];
	fputs(", \"target\": ", f);
	put_json_string(f, e->target);
	fprintf(f, ", \"first\": %d", e->fwd_first);
	if (e->fwd == FWD_SHUFFLE) fprintf(f, ", \"count\": %d", e->fwd_count);
}

// The forwarder's name is its abort stub's, which it falls back on while unarmed.
const struct kind kind_fwd = { "forwarder", EXPORT_ADDR, IN_TEXT, always_names_itself, 0,
                               fwd_outcome, fwd_report };
const struct kind kind_fwd_tu = { "forwarder's Tu record", EXPORT_ADDR, IN_DATA, NULL, 0,
                                  fwd_tu_outcome, fwd_report };

// ---- __TEXT: the forwarders ----

// Its abort stub, which names it, then the forwarder itself -- load the target out of the unit,
// fall back on the stub while that is empty, move the registers, branch.
static uint64_t fwd_code_size(const struct sym *s) {
	unsigned moves = s->fwd == FWD_ROTATE ? 4 : (unsigned)s->fwd_count;
	return 12 + 4 * (3 + moves + 1);
}

static uint64_t place_code(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_FWD) continue;
		syms[i].tramp_addr = reserve(&at, 4, fwd_code_size(&syms[i]));
		syms[i].addr = syms[i].tramp_addr + 12;
	}
	return at;
}

// x16 and x17 are the intra-procedure-call registers, free at a call boundary and never an
// argument, so the target and a rotation's spare both fit without touching anything the callee
// reads. Everything the plan does not name -- x20 self, x21, x22 the async context, x30 --
// reaches the target as the caller left it.
static void emit_code(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_FWD) continue;
		emit_at(syms[i].tramp_addr);
		int64_t stub = (int64_t)syms[i].tramp_addr, pc = (int64_t)syms[i].addr;
		uint64_t slot = syms[i].unit_addr + 16;
		uint32_t ins[16];
		unsigned k = 0;
		ins[k++] = adrp(0, stub, (int64_t)syms[i].name_at);
		ins[k++] = add_imm(0, 0, (unsigned)(syms[i].name_at & 0xfff));
		ins[k++] = b_to(stub + 8, (int64_t)stub_abort_tail);
		ins[k++] = adrp(16, pc, (int64_t)slot);
		ins[k++] = ldr_x(16, 16, (unsigned)(slot & 0xfff));
		// cbz x16 back to the abort stub, while the bind has not armed it.
		ins[k++] = 0xb4000000u | (((uint32_t)((stub - (pc + 8)) >> 2) & 0x7ffff) << 5) | 16u;
		int f = syms[i].fwd_first;
		if (syms[i].fwd == FWD_ROTATE) {
			// witness_method: error buffer, Self metadata, witness table. method: Self metadata,
			// witness table, error buffer.
			ins[k++] = mov_x(17, (unsigned)f);
			ins[k++] = mov_x((unsigned)f, (unsigned)f + 1);
			ins[k++] = mov_x((unsigned)f + 1, (unsigned)f + 2);
			ins[k++] = mov_x((unsigned)f + 2, 17);
		} else {
			// Upwards, so a register is read before it is written over.
			for (int r = f; r < f + syms[i].fwd_count; r++)
				ins[k++] = mov_x((unsigned)r, (unsigned)r + 2);
		}
		ins[k++] = br_x(16);
		put(ins, k * sizeof *ins);
	}
}

const struct piece fwd_code = { "forwarders", IN_TEXT, place_code, emit_code };

// ---- __DATA: their units ----

// A unit, its Tu record at the front, and one bind naming its target's Tu record and the library
// it is in. The Tu symbol, where the app imports it, is the unit.
static uint64_t place_units(uint64_t at) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_FWD) continue;
		syms[i].unit_addr = reserve(&at, 8, FWD_UNIT);
		bind_reserve(1, strlen(syms[i].target) + 3 + strlen(syms[i].fwd_lib) + 1);
	}
	for (unsigned i = 0; i < nsyms; i++)
		if (syms[i].kind == K_FWD_TU) syms[i].addr = syms[syms[i].entry].unit_addr;
	return at;
}

// Each unit starts on its abort stub with the size every stub's record declares, so a process
// whose binds are never filled reaches the stub rather than a frame of the wrong size.
static void emit_units(void) {
	for (unsigned i = 0; i < nsyms; i++) {
		if (syms[i].kind != K_FWD) continue;
		emit_at(syms[i].unit_addr);
		int64_t rec = (int64_t)syms[i].unit_addr;
		int32_t unit[4] = { (int32_t)((int64_t)syms[i].tramp_addr - rec),
		                    (int32_t)ASYNC_CONTEXT_SIZE,
		                    (int32_t)((int64_t)syms[i].addr - rec),
		                    0 };
		uint64_t target = 0;
		put(unit, sizeof unit);
		put(&target, sizeof target);
		// "<target>Tu", then the library it has to be in. No leading underscore: dlsym adds one.
		const char *t = syms[i].target[0] == '_' ? syms[i].target + 1 : syms[i].target;
		char tu[8192];
		snprintf(tu, sizeof tu, "%sTu", t);
		uint32_t at_name = bind_str(tu);
		bind_str(syms[i].fwd_lib);
		add_bind(syms[i].unit_addr, BIND_TU_SIZE, at_name);
	}
}

const struct piece fwd_units = { "forwarder units", IN_DATA, place_units, emit_units };
