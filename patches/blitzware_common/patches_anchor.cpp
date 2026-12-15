// Keeps each title's <Name>Patches object library non-empty while patches/<game>/ has no hooks
// yet. Every hook is re-derived from that title's own disassembly (CLAUDE.md §2, §3); none are
// carried over from the Condemned 2 port or from another title in the trilogy, and this folder
// (patches/blitzware_common/) holds host-side helpers only, with no guest addresses.
namespace BKPatches { void Anchor() {} }
