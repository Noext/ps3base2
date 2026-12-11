#pragma once
/* Identity of the runtime binary, compiled in by tools/xbox/package.sh.
 *
 * The string is "<commit>[-dirty]-<build date>", never empty: a build made by
 * hand gets "unversioned". It is the first line of gowa.log and the shell shows
 * it on screen, so a package can never again be mistaken for another one. */
#ifndef PS3BASE_BUILD_ID
#define PS3BASE_BUILD_ID "unversioned"
#endif
