# Computing the gap on the phone

A layer generated at spawn has to know the gap before the app runs, so this is the one piece whose
cost matters as much as its correctness. `shim/ondevice/osliftgap.c` is that piece, run by the
daemon as its own process so the frameworks it opens die with it. Given the bundle it writes the gap
(`--gap`), the libraries it opened (`--libs`, which `mklayer` and `osliftfamily` open again so
`dlsym` can see alias targets), the libraries this OS lacks (`--absent`, for `mkstubdylib`), every
import (`--syms`, so `mklayer` can keep those this OS has on its own definition), the selectors the
bundle's images name (`--selectors`, for the Objective-C method stand-ins) and the same gap as a
per-library report (`--json`, the form `tools/gapscan.py` writes). The figures below were measured
on the first Goodnotes bundle, when this was proved. Asking dyld -- open the OS libraries the bundle imports
from, then `dlsym` every OS symbol it imports -- reproduces the gap the Mac computes offline,
exactly:

    dlopen   100 of 105 libraries (5 failed)   0.015 s
    dlsym    12344 symbols, 508 unresolved     0.274 s
    total                                      0.289 s   (22.2 us per symbol)

    offline gap:    508
    device gap:     508
    identical sets: True

Not 508 by coincidence: the same 508 symbols. And the 5 libraries that will not open are the
frameworks this OS does not have, which is the list of stand-in frameworks a layer needs anyway.

## the input is the part to get right

The first attempt at this concluded that `dlsym` was an unsound oracle, disagreeing with the
baseline on 31 of 508 and flagging 1089 symbols the baseline did not. Both numbers were artifacts
of feeding it the wrong list.

`nm -u` on the main executable gives 12497 undefined symbols, which looks like the right input and
is not. It does not enumerate the chained-fixups import table -- which is what `machoimports.py`
exists to read -- and it covers only the main binary, while `gapscan.py` works over
`bundle_machos`: the executable plus every Mach-O under `Frameworks`, `PlugIns` and `Extensions`.
For Goodnotes that is 59 Mach-Os and 12344 OS imports from 105 OS dylibs.

So the 31 "disagreements" were imports of the app's *extensions*, never tested -- which is why they
were WidgetKit, ImagePlayground and CoreML symbols, and why `dladdr` reported them as resolving
nowhere when asked directly. The 1089 extra were `nm -u` output that is not an OS import at all.
Run over `gapscan.os_imports` across `bundle_machos`, the two agree symbol for symbol.

The lesson is narrow and worth keeping: the gap is defined by the chained-fixups import table over
the whole bundle, and anything else that looks like a list of imports will be quietly wrong rather
than obviously wrong.

## an @rpath library the bundle leaves out

An image names its own frameworks by `@rpath/`, and those were skipped as the app's. One Swift
library is named the same way and is not: an app built for an iOS older than 26 that uses `Span`
links `@rpath/libswiftCompatibilitySpan.dylib`, a back-deployment library, and carries it in
`Frameworks/`; built for 26 the same code imports those records from `libswiftCore` instead
(measured with swiftc against the 27.0 SDK at both deployment targets). The App Store thins each app
for the OS the device reports, and its variant for iOS 26 leaves the library out, since that OS has
it under `/usr/lib/swift`: Goodnotes 7.1.34 served as `1:iPhone12,1:18` has it, served as
`1:iPhone12,1:26` (with Claimed iOS set to 26.0) the same executable has no copy and stops in dyld
on 16.5 and 17.0 alike. What the apps take from it is a couple of type records -- `OutputSpan`'s
metadata accessor for Goodnotes, `Span`'s accessor and descriptor for ChatGPT -- which the layer
already writes with their frozen layouts.

So an `@rpath` name is resolved as dyld resolves it: through the image's `LC_RPATH`s and then the
executable's, `@executable_path` and `@loader_path` standing for their directories. A copy inside
the bundle is the app's own, as before. Otherwise the first rpath outside the bundle that is an OS
path names the library (`/usr/lib/swift/libswiftCompatibilitySpan.dylib`), so it is tested on this
OS and its imports enter the gap like any other's, and `--absent` gives it a third column, the
`@rpath` name. The daemon writes that stand-in into the layer's own directory rather than the shared
one, where it would come ahead of the copy another app ships (`docs/ondevice-launch.md`).

## what this does not settle

`dlsym` answers from the images a process has loaded, so it needs the libraries opened first. That
is cheap here -- 15ms, because they are all in the shared cache already -- but it means the oracle
depends on what `os_imports` says to open. Reading the cache's export tries directly, the way
`build_baseline.py` does through ipsw, needs nothing opened and answers for every dylib in the
cache. It is the more obviously correct design; it is no longer the necessary one.
