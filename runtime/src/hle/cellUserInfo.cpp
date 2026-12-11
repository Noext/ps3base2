/* ps3base -- cellUserInfo: who is logged in.

 * A title calls these at startup to learn the account it should save under and
 * whose trophies to load. Returning ENOSYS gave the caller a null list, and the
 * trophy thread then dereferenced a field of a structure nobody had filled --
 * a crash an address away from the honest cause.
 *
 * There is one user here: id 1, name "User". That is a complete answer for a
 * single-account machine, and a title that reads it gets a usable structure
 * rather than zeros.
 */
#include "common.h"

#include <cstdint>
#include <cstring>
#include <string>

namespace hle {

namespace {

/* The console values. Both were doubled-or-worse here: USERNAME_SIZE was 128 against the
 * real 64, and USER_MAX was 64 against the real 16. That made write_userstat memset 128
 * bytes into a 64-byte name field, and the list loop write 256 bytes into a 64-byte array --
 * 64 and 192 bytes past what the caller allocated. Neither is a value this title exercises
 * (cellUserInfo is cited zero times in the lifted tree), so it stayed latent. */
constexpr uint32_t kUsernameSize = 64;   /* CELL_USERINFO_USERNAME_SIZE */
constexpr uint32_t kUserMax = 16;        /* CELL_USERINFO_USER_MAX */

/* CellUserInfoUserStat: u32 id, char name[64]. */
void write_userstat(uint32_t ea, uint32_t id, const char* name)
{
    /* CellUserInfoUserStat is u32 id followed by char name[64], so this writes 68 bytes. The
     * caller only checked ea non-zero. vm::write32 alone is safe by construction; the memset
     * below is not, because it goes through vm::ptr. Guard here, where it cannot be forgotten. */
    if (!vm::range_mapped(ea, 4 + kUsernameSize)) return;
    vm::write32(ea, id);
    char* dst = reinterpret_cast<char*>(vm::ptr(ea + 4));
    std::memset(dst, 0, kUsernameSize);
    const size_t n = std::strlen(name);
    std::memcpy(dst, name, n < kUsernameSize ? n : kUsernameSize);
}

}  // namespace

/* cellUserInfoGetList( u32* listNum, CellUserInfoUserList* listBuf,
 *                      u32* currentUserId ) */
HLE_FUNC(cellUserInfo, cellUserInfoGetList) {
    const uint32_t list_num = a32(ctx, 0);
    const uint32_t list_buf = a32(ctx, 1);
    const uint32_t current = a32(ctx, 2);

    if (!list_num) {
        if (list_buf || !current) return ret(ctx, static_cast<int32_t>(0x8002c303));
        /* `current` was only null-checked here while the same pointer is
         * range-checked twelve lines below for the other branch: a caller
         * passing a non-null but unmapped pointer faulted on this path. */
        if (!vm::range_mapped(current, 4)) return ret(ctx, static_cast<int32_t>(0x8002c303));
        vm::write32(current, 1);
        return ret(ctx, 0);
    }

    /* list_buf is CellUserInfoUserList: kUserMax u32 ids, 64 bytes. Written with only
     * a null check here, while the constants bug (14) was about the same struct. */
    if (list_buf && !vm::range_mapped(list_buf, kUserMax * 4)) return ret(ctx, static_cast<int32_t>(0x8002c303));
    if (list_buf) {
        /* One user, and the list is an array of u32 ids. */
        vm::write32(list_buf, 1);
        for (uint32_t i = 1; i < kUserMax; i++) vm::write32(list_buf + i * 4, 0);
    }
    /* `list_num` is the caller's field for "how many users", and it was never
     * range-checked -- only tested for null at the top of the handler. A caller
     * passing a non-null but unmapped pointer faulted here, after list_buf had
     * already been written. */
    if (!vm::range_mapped(list_num, 4)) return ret(ctx, static_cast<int32_t>(0x8002c303));
    vm::write32(list_num, 1);
    if (current && !vm::range_mapped(current, 4)) return ret(ctx, static_cast<int32_t>(0x8002c303));
    vm::write32(current, 1);
    LOG_INFO("cellUserInfo", "GetList -> 1 user (id 1)");
    ret(ctx, 0);
}

/* cellUserInfoGetStat( u32 id, CellUserInfoUserStat* stat ) */
HLE_FUNC(cellUserInfo, cellUserInfoGetStat) {
    const uint32_t id = a32(ctx, 0);
    const uint32_t stat = a32(ctx, 1);
    if (id == 0 || id > kUserMax) return ret(ctx, static_cast<int32_t>(0x8002c303));
    if (!stat) return ret(ctx, static_cast<int32_t>(0x8002c303));
    write_userstat(stat, 1, "User");
    LOG_INFO("cellUserInfo", "GetStat(%u) -> id 1, name 'User'", id);
    ret(ctx, 0);
}

/* cellUserInfoSelectUser_SetList and friends exist but are only reached when a
 * title lets the player pick an account. Nothing here offers a choice, so the
 * list is the one user and the selection is not offered.
 */
HLE_FUNC(cellUserInfo, cellUserInfoSelectUser_SetList) {
    ret(ctx, 0);
}

}  // namespace hle
