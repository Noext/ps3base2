#pragma once
/* Identity of the shell binary (Grove.exe), compiled in by
 * tools/xbox/build-shell.sh from the value tools/xbox/package.sh passes.
 * "unversioned" means the shell was built by hand: it is then refused by the
 * packaging script, because a shell that cannot say which commit it is is how
 * a wrong shell got installed before. */
#ifndef GROVE_BUILD_ID
#define GROVE_BUILD_ID "unversioned"
#endif
