/* ps3base -- the game profile.

 * A profile carries IDENTITY ONLY: which guest image to boot, and under which
 * title id its data lives. That is the whole contract, and it is deliberate.
 *
 * The runtime must behave identically for every title, the way the console
 * does: one loader, one LV2, one VFS, one RSX, one SPU. There is no
 * "if this game" anywhere in runtime/src, and no profile may add one. If a
 * title needs a fix, the runtime is wrong FOR EVERY TITLE and the fix belongs
 * in the generic code -- never behind a title check.
 *
 * Consequences of the rule, recorded here because they were learned the hard
 * way:
 *   - a profile cannot install hooks by guest address: a console has no
 *     per-title patch list, and a watchpoint is an operator diagnostic that
 *     belongs in a declarative file, not in a title's identity;
 *   - a profile cannot install SPU natives: handwritten rewrites of one
 *     title's jobs are lift artefacts, selected by their code, not by the
 *     name of the game being booted;
 *   - a profile cannot choose argv[0] or the disc-vs-installed path: those
 *     follow the SFO metadata of the image actually loaded.
 */
#ifndef PS3BASE_GAME_PROFILE_H
#define PS3BASE_GAME_PROFILE_H

#include <cstdint>
#include <string>

namespace game {

class Profile {
public:
    virtual ~Profile() = default;

    /* Short identifier: matches the image name in recomp/images.json. This is
     * the only thing the runtime asks, and it names no behaviour. */
    virtual const char* name() const = 0;

    /* The title id the data tree is keyed on, when the profile knows it ahead
     * of the SFO. Empty means "read it from the image's PARAM.SFO", which is
     * what a generic boot does. */
    virtual const char* title_id() const { return ""; }
};

/* The profile in force. Never null: an empty profile is the default. */
const Profile& current();
void set_profile(const Profile* p);

/* The empty profile -- what a title with no identity layer gets. */
const Profile& empty_profile();

/* Register a profile at static-init time. One file per title does this; adding
 * a title never edits the runtime. */
struct Registrar {
    explicit Registrar(const Profile* p);
};

/* Look a profile up by image name. Only the profiles this build was configured
 * with exist; anything else gets the empty one. */
const Profile* find(const std::string& name);

/* How many profiles this build compiled in, and the first of them. */
unsigned profiles_available();
const Profile* first_profile();

}  // namespace game

#endif
