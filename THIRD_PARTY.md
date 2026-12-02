# Third-party components and acknowledgements

KairoPad does not vendor platform SDKs in this repository.

Planned build-time dependencies (not redistributed here):

- OpenOrbis PS4 Toolchain — use and license terms from its upstream project.
- GoldHEN Plugin SDK — use and license terms from its upstream project.
- PS4 system libraries — provided by the target platform SDK/runtime; not included here.

## D3vilPS4 migration provenance

The first PS4 keyboard/mouse backend is a clean KairoPad implementation based
on the user's own D3vilPS4 test code and observed device behavior. The migration
notes identify reconstructed ABI details and the exact behavior carried over.
The old D3vilPS4 source tree is not copied into this repository.

The D3vilPS4 project also contained files derived from PS4-AnyController. Its
upstream license is MIT and refers to a separate `NOTICE` file. That NOTICE was
not present in the migration archive supplied for this port. Therefore KairoPad
does not yet copy or vendor the PS4-AnyController VDA, Klog watcher, or Klog
parser sources. Obtain the complete upstream NOTICE and preserve its
attributions before porting any of those files.

Before adding any copied source, binary, font, icon, or library, record its
origin, version, license, and required notices in this file. Do not copy code
from other keyboard/controller bridge projects into KairoPad without reviewing
its license and preserving all required attribution.
