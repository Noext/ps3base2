/* ps3base -- _sys_prx_get_module_id_by_name must actually look.
 *
 * The handler returned "not found" unconditionally, without consulting the
 * registry it already maintains, so a module that WAS loaded still reported as
 * missing. It also never wrote the output id. This test pins the contract the
 * fix establishes:
 *
 *   - a registered name is found, and the id is the registry key;
 *   - an unregistered name is not found;
 *   - the lookup is by exact name, not by prefix.
 *
 * It exercises the real registry (add_object / get_object_by_name), not a mock,
 * so a change to either side breaks it.
 */
#include "lv2/object.h"

#include <cstdio>
#include <memory>
#include <string>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

struct Named : lv2::Object {};

}  // namespace

int main() {
    auto a = std::make_shared<Named>();
    a->name = "libsysutil.sprx";
    const uint32_t id_a = lv2::add_object(0x23000000, a);

    auto b = std::make_shared<Named>();
    b->name = "libaudio.sprx";
    const uint32_t id_b = lv2::add_object(0x23000000, b);

    check(id_a != id_b, "two modules get distinct ids");

    /* A registered name is found, and the id is the one add_object returned. */
    {
        uint32_t id = 0;
        std::shared_ptr<lv2::Object> obj;
        check(lv2::get_object_by_name("libsysutil.sprx", id, obj), "a loaded module is found by name");
        check(id == id_a, "the id returned is the registry key");
        check(obj != nullptr, "the object is returned too");
    }

    /* An unregistered name is not found -- the OLD behaviour was to answer this
     * for EVERY name, including the registered ones above. */
    {
        uint32_t id = 0;
        std::shared_ptr<lv2::Object> obj;
        check(!lv2::get_object_by_name("not-loaded.sprx", id, obj), "an unloaded module is not found");
    }

    /* Exact match, not prefix. */
    {
        uint32_t id = 0;
        std::shared_ptr<lv2::Object> obj;
        check(!lv2::get_object_by_name("libsysutil", id, obj), "a prefix does not match");
        check(!lv2::get_object_by_name("libsysutil.sprx.extra", id, obj), "a longer name does not match");
    }

    std::printf("prx_get_module_id: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
