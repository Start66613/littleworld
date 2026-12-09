# Localized precipitation cleanup

These sparse, source- and destination-digested RGB565 edits are for the exact public sample weather plates. They replace recognizable flattened rain lines and bright stationary bead highlights rather than recoloring whole scenes. Original room and courtyard paintings, masks, foreground actors and commercial/private cards are not overwritten. Exact approved courtyard geometry is carried forward into the resulting wet-layout index; unknown assets are left untouched.

The four room edits use ChatGPT's rain-free outdoor views strictly inside the original glass panes; foliage and room furniture in front of them, the framing and the curtains are protected. The four courtyard edits use a narrow rain-line and umbrella-bead mask with local context and registered clean donors; the generated whole-scene retouches were not substituted. Tiny highlights indistinguishable from wet reflections can remain. Both source and resulting plates have individually verified digests.

The packager checks both hashes before publishing any patch. Each sorted record is a base-128 pixel-index gap followed by a little-endian RGB565 value. The stream is zlib-compressed and Base85-encoded, split into consecutive parts for version control.
