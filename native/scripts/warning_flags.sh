# Sourced by every build of the port's C++ (the game, the city probe, the name tools): the compiler warnings, in one place.
# -Wall -Wextra, less the kinds the decompilation has on purpose: parameters the original's interfaces declare and an override
# does not read (unused-parameter); virtual on members of final classes, kept as the original declares them
# (unnecessary-virtual-specifier, which older clang does not know: unknown-warning-option); the original's layout fields and
# documented ids that nothing reads (unused-private-field, unused-const-variable); overloads that hide a base's, as the
# original's interfaces do (overloaded-virtual).
OCB_WARN="-Wall -Wextra -Wno-unknown-warning-option -Wno-unused-parameter -Wno-unnecessary-virtual-specifier -Wno-unused-private-field -Wno-unused-const-variable -Wno-overloaded-virtual"
