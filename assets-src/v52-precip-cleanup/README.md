# Localized precipitation cleanup

These sparse, source- and destination-digested RGB565 edits are for the exact public sample weather plates. They replace recognizable flattened rain lines and bright stationary bead highlights rather than recoloring whole scenes. Original room and courtyard paintings, masks, foreground actors and commercial/private cards are not overwritten. Exact approved courtyard geometry is carried forward into the resulting wet-layout index; unknown assets are left untouched.

ChatGPT supplied clean retouch references; pixels from the proposed whole-scene retouches were not imported because they changed faces and fine details. Integrated patches use local donor pixels from the original plate and a selective rain mask. Very faint marks next to protected details and the static reflections intentionally remain.

The packager checks both hashes before publishing any patch. Each sorted record is a base-128 pixel-index gap followed by a little-endian RGB565 value. The stream is zlib-compressed and Base85-encoded, split into consecutive parts for version control.
