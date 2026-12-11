#include "common.h"

#include "cellgame_hle.h"

#include "runtime/msgdialog.h"
#include "runtime/vfs.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace fsys = std::filesystem;

/* cellGame: boot check, content permission and game-data creation.
 *
 * Every constant, key name and branch below comes from
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellGame.{cpp,h}; the pure decision logic
 * lives in cellgame_hle.h so tests/cellgame.cpp drives it directly rather than
 * a copy. What the previous version got wrong, and why it mattered:
 *
 *   - cellGameDataCheck never looked at the PARAM.SFO CATEGORY, so a directory
 *     holding the WRONG kind of data was reported as valid and the title then
 *     wrote into it. RPCS3:885-963. Now a category mismatch on an existing
 *     file is CELL_GAME_ERROR_BROKEN, and only a missing SFO is RET_NONE.
 *   - cellGamePatchCheck returned 0x8002cb0e, which is not a cellGame code at
 *     all; the real CELL_GAME_ERROR_NOTPATCH is 0x8002cb27 (cellGame.h:8-29,
 *     returned at cellGame.cpp:873).
 *   - cellGameBootCheck never wrote dirName for the HDD-game case and never
 *     read CATEGORY to pick the game type (cellGame.cpp:763-843).
 *   - cellGameGetParamString answered every id with a title-shaped string,
 *     including ids that do not exist, and answered CELL_OK when no Check had
 *     ever established an SFO. RPCS3:1547-1591 returns FAILURE for that,
 *     INVALID_ID for an unknown id, and NOTSUPPORTED when the current mode does
 *     not permit the key.
 *   - cellGameContentPermit returned CELL_OK when the temporary directory
 *     could not be moved into place. It now returns ACCESS_ERROR -- a
 *     deliberate deviation from RPCS3:1040, which logs and continues; telling
 *     a title its save area exists when it does not is the failure mode this
 *     depot's rules forbid.
 */

namespace hle {

namespace {

using namespace cellgame;

/* What the last Check call established; RPCS3 keeps this in content_permission
 * (cellGame.cpp:50-140). ContentPermit consumes and clears it. */
struct Permission {
    CheckMode mode = CheckMode::NotSet;
    std::string dir_name;   /* HDD-game directory name, or game-data dir name */
    std::string guest_dir;  /* resolved guest directory */
    vfs::Psf sfo;
    bool exists = false;
    bool can_create = false;
    std::string temp_host;  /* HOST path of the temporary directory, if any */
};

Permission& perm() {
    static Permission p;
    return p;
}

void reset_perm() { perm() = Permission{}; }

void write_size(uint32_t ea, int32_t free_kb, int32_t size_kb, int32_t sys_kb) {
    /* CellGameContentSize { be s32 hddFreeSizeKB; be s32 sizeKB; be s32 sysSizeKB; }
     * refs/.../cellGame.h:160-165. */
    if (!ea || !vm::range_mapped(ea, 12)) return;
    vm::write32(ea, static_cast<uint32_t>(free_kb));
    vm::write32(ea + 4, static_cast<uint32_t>(size_kb));
    vm::write32(ea + 8, static_cast<uint32_t>(sys_kb));
}

bool has_nul(uint32_t ea, uint32_t len) {
    if (!ea || !vm::range_mapped(ea, len)) return false;
    return std::memchr(vm::ptr(ea), 0, len) != nullptr;
}

/* Load <guest_dir>/PARAM.SFO. False plus an empty Psf when it is missing or
 * unreadable. */
bool load_sfo(const std::string& guest_dir, vfs::Psf& sfo) {
    sfo = vfs::Psf{};
    const std::string host = vfs::host_path(guest_dir + "/PARAM.SFO");
    if (host.empty()) return false;
    return sfo.load(host);
}

bool host_file_exists(const std::string& guest_file) {
    const std::string host = vfs::host_path(guest_file);
    if (host.empty()) return false;
    std::error_code ec;
    return std::filesystem::exists(host, ec);
}

/* Rewrite the PARAM.SFO of an existing game-data directory from the values the
 * title set through cellGameSetParamString, refs/.../cellGame.cpp:1048-1053. */
bool rewrite_game_data_sfo(const std::string& guest_dir, const vfs::Psf& sfo) {
    const std::string host = vfs::host_path(guest_dir + "/PARAM.SFO");
    if (host.empty()) return false;
    return write_psf(host, game_data_entries(sfo.str("TITLE_ID"), sfo.str("TITLE"), sfo.str("VERSION")));
}

}  // namespace

/* cellGameBootCheck(type, attributes, size, dirName)
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellGame.cpp:763-843. */
HLE_FUNC(cellGame, cellGameBootCheck) {
    const uint32_t type_ea = a32(ctx, 0);
    const uint32_t attr_ea = a32(ctx, 1);
    const uint32_t size_ea = a32(ctx, 2);
    const uint32_t dir_ea = a32(ctx, 3);
    if (!type_ea || !attr_ea) return ret(ctx, ERR_PARAM);

    reset_perm();
    Permission& p = perm();

    /* Which SFO describes this boot. A disc game is /dev_bdvd/PS3_GAME's; a
     * patch or an HDD game is the mounted patch directory's, falling back to
     * the disc's when no patch is installed. */
    const std::string disc_cat = vfs::disc_sfo().str("CATEGORY");
    const bool have_patch = !vfs::patch_sfo().strings.empty();
    const vfs::Psf& chosen = (disc_cat == "DG" || !have_patch) ? vfs::disc_sfo() : vfs::patch_sfo();
    const std::string cat = chosen.str("CATEGORY");

    const BootMode m = boot_mode_from_category(cat);
    p.mode = m.mode;
    p.sfo = chosen;
    p.exists = true;
    if (m.from_patch_dir) {
        p.guest_dir = vfs::patch_root();
        p.dir_name = p.sfo.str("TITLE_ID");
    } else {
        p.guest_dir = "/dev_bdvd/PS3_GAME";
    }

    if (!vm::range_mapped(type_ea, 4) || !vm::range_mapped(attr_ea, 4)) return;
    vm::write32(type_ea, m.type);
    vm::write32(attr_ea, m.attributes);
    write_size(size_ea, HDD_FREE_SIZE_KB, SIZEKB_NOTCALC, 4);

    /* dirName is only meaningful for an HDD game (cellGame.cpp:832-836). */
    if (m.type == GAMETYPE_HDD && dir_ea) put_str(dir_ea, p.dir_name, DIRNAME_SIZE);

    LOG_INFO("cellGame", "cellGameBootCheck -> type %u attrs 0x%x (CATEGORY '%s', dir '%s')",
             m.type, m.attributes, cat.c_str(), p.dir_name.c_str());
    ret(ctx, RET_OK);
}

/* cellGamePatchCheck(size, reserved)
 * refs/.../cellGame.cpp:845-883. */
HLE_FUNC(cellGame, cellGamePatchCheck) {
    const uint32_t size_ea = a32(ctx, 0);
    const std::string cat = vfs::patch_sfo().str("CATEGORY");
    if (cat != "GD") {
        LOG_INFO("cellGame", "cellGamePatchCheck -> not a patch (CATEGORY '%s')", cat.c_str());
        return ret(ctx, ERR_NOTPATCH);
    }
    Permission& p = perm();
    p.mode = CheckMode::Patch;
    p.dir_name = vfs::patch_sfo().str("TITLE_ID");
    p.guest_dir = vfs::patch_root();
    p.sfo = vfs::patch_sfo();
    p.exists = true;
    write_size(size_ea, HDD_FREE_SIZE_KB, SIZEKB_NOTCALC, 0);
    LOG_INFO("cellGame", "cellGamePatchCheck -> patch data at '%s'", p.guest_dir.c_str());
    ret(ctx, RET_OK);
}

/* cellGameDataCheck(type, dirName, size)
 * refs/.../cellGame.cpp:885-963. */
HLE_FUNC(cellGame, cellGameDataCheck) {
    const uint32_t type = a32(ctx, 0);
    const uint32_t dir_ea = a32(ctx, 1);
    const uint32_t size_ea = a32(ctx, 2);
    const std::string name = dir_ea ? gstr(dir_ea, DIRNAME_SIZE) : std::string();

    /* cellGame.cpp:891-895: type must be 1..3, and only DISC may omit dirName. */
    if (type < GAMETYPE_DISC || type > GAMETYPE_GAMEDATA || (type != GAMETYPE_DISC && name.empty())) {
        LOG_WARN("cellGame", "cellGameDataCheck(%u, '%s') -> PARAM", type, name.c_str());
        return ret(ctx, ERR_PARAM);
    }

    const std::string dir = type == GAMETYPE_DISC ? std::string("/dev_bdvd/PS3_GAME")
                                                  : "/dev_hdd0/game/" + name;
    Permission& p = perm();
    vfs::Psf sfo;
    const bool have_sfo = load_sfo(dir, sfo);
    const bool file_present = host_file_exists(dir + "/PARAM.SFO");

    /* Establish permission state BEFORE the category verdict, exactly as
     * RPCS3 does (cellGame.cpp:945-963): dir/can_create/mode/exists/sfo are
     * set even when the category mismatches, and only the return code is
     * BROKEN. A following cellGameContentPermit must therefore still hand
     * back this directory's paths. Measured on SSX: DataCheck(GAMEDATA,
     * own install dir) -> BROKEN (CATEGORY HG), then ContentPermit must
     * yield /dev_hdd0/game/NPUB30892(+/USRDIR), not empty paths. */
    p.dir_name = name;
    p.can_create = type == GAMETYPE_GAMEDATA;
    p.mode = CheckMode::GameData;
    p.guest_dir = dir;
    p.exists = have_sfo;
    if (have_sfo) p.sfo = sfo;

    /* cellGame.cpp:914-933. */
    const CategoryMatch match = check_category(type, sfo.str("CATEGORY"), have_sfo && file_present);
    if (match == CategoryMatch::Mismatch) {
        LOG_WARN("cellGame", "cellGameDataCheck(%u, '%s') -> BROKEN (CATEGORY '%s')",
                 type, name.c_str(), sfo.str("CATEGORY").c_str());
        return ret(ctx, ERR_BROKEN);
    }

    write_size(size_ea, HDD_FREE_SIZE_KB, have_sfo ? SIZEKB_NOTCALC : 0, 0);

    if (!have_sfo) {
        LOG_INFO("cellGame", "cellGameDataCheck(%u, '%s') -> none", type, name.c_str());
        return ret(ctx, RET_NONE);
    }
    LOG_INFO("cellGame", "cellGameDataCheck(%u, '%s') -> '%s' (CATEGORY '%s')",
             type, name.c_str(), dir.c_str(), sfo.str("CATEGORY").c_str());
    ret(ctx, RET_OK);
}

/* cellGameContentPermit(contentInfoPath, usrdirPath)
 * refs/.../cellGame.cpp:964-1067.
 *
 * This is the call that turns "you may use this directory" into a real
 * directory: the temporary one created by cellGameCreateGameData is renamed
 * into place with its PARAM.SFO written first. RPCS3 logs a failed rename and
 * still returns CELL_OK (cellGame.cpp:1040-1045); we return ACCESS_ERROR,
 * because a title told it may write where nothing exists fails much later and
 * somewhere else entirely. */
HLE_FUNC(cellGame, cellGameContentPermit) {
    const uint32_t info_ea = a32(ctx, 0);
    const uint32_t usrdir_ea = a32(ctx, 1);
    if (!info_ea || !usrdir_ea) return ret(ctx, ERR_PARAM);

    Permission& p = perm();
    const std::string dir = p.dir_name.empty() ? std::string("/dev_bdvd/PS3_GAME")
                                               : "/dev_hdd0/game/" + p.dir_name;

    if (p.temp_host.empty() && !p.exists) {
        /* Nothing checked and nothing created: firmware hands back empty paths
         * (cellGame.cpp:992-997). Returning OK here is truthful because the
         * paths are the answer, and they say "no directory". */
        put_str(info_ea, "", GAME_PATH_MAX);
        put_str(usrdir_ea, "", GAME_PATH_MAX);
        reset_perm();
        LOG_INFO("cellGame", "cellGameContentPermit -> no content permission");
        return ret(ctx, RET_OK);
    }

    int32_t rc = RET_OK;
    if (!p.temp_host.empty()) {
        const bool wrote = write_psf(p.temp_host + "/PARAM.SFO",
                                     game_data_entries(p.sfo.str("TITLE_ID"), p.sfo.str("TITLE"),
                                                       p.sfo.str("VERSION")));
        std::error_code ec;
        const std::string final_host = vfs::host_path(dir);
        if (!wrote) {
            ec = std::make_error_code(std::errc::io_error);
        } else if (final_host.empty()) {
            ec = std::make_error_code(std::errc::no_such_file_or_directory);
        } else {
            std::filesystem::rename(p.temp_host, final_host, ec);
        }
        if (ec) {
            LOG_ERROR("cellGame", "could not move game data '%s' to '%s' (%s)",
                      p.temp_host.c_str(), final_host.c_str(), ec.message().c_str());
            rc = ERR_ACCESS;
        } else {
            LOG_INFO("cellGame", "game data created at '%s'", dir.c_str());
            p.exists = true;
        }
        p.temp_host.clear();
    } else if (p.can_create && !p.exists) {
        /* RPCS3 rewrites the SFO only on the create path (new_data in
         * cellGameDataCheckCreate2 assigns CATEGORY GD); ContentPermit's
         * can_create branch updates an existing game-data SFO from values
         * the title set. Rewriting an installed HG SFO here would turn the
         * title's own folder into GD -- measured on SSX at run12, where the
         * next DataCheck read GD instead of HG. Only rewrite when no SFO
         * was present at check time. */
        if (!rewrite_game_data_sfo(dir, p.sfo))
            LOG_WARN("cellGame", "cellGameContentPermit: could not rewrite '%s/PARAM.SFO'", dir.c_str());
    }

    if (rc == RET_OK) {
        put_str(info_ea, dir, GAME_PATH_MAX);
        put_str(usrdir_ea, dir + "/USRDIR", GAME_PATH_MAX);
        LOG_INFO("cellGame", "cellGameContentPermit -> '%s'", dir.c_str());
    }
    reset_perm();
    ret(ctx, rc);
}

/* cellGameCreateGameData(init, tmp_contentInfoPath, tmp_usrdirPath)
 * refs/.../cellGame.cpp:1267-1334.
 *
 * CellGameSetInitParams (refs/.../cellGame.h:170-177):
 *   char title[128]; char titleId[10]; char reserved0[2]; char version[6];
 *   char reserved1[66]; so titleId sits at +128 and version at +140. */
HLE_FUNC(cellGame, cellGameCreateGameData) {
    const uint32_t init_ea = a32(ctx, 0);
    const uint32_t info_ea = a32(ctx, 1);
    const uint32_t usrdir_ea = a32(ctx, 2);
    if (!init_ea) return ret(ctx, ERR_PARAM);

    Permission& p = perm();
    if (p.dir_name.empty()) return ret(ctx, ERR_FAILURE);
    if (!p.can_create) return ret(ctx, ERR_NOTSUPPORTED);
    if (p.exists) return ret(ctx, ERR_EXIST);

    static uint32_t counter = 0;
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::steady_clock::now().time_since_epoch()).count();
    const std::string dir_name = "_GDATA_" + std::to_string(++counter) + std::to_string(now);
    const std::string guest_info = "/dev_hdd0/game/" + dir_name;
    const std::string guest_usrdir = guest_info + "/USRDIR";

    const std::string host_info = vfs::host_path(guest_info);
    const std::string host_usrdir = vfs::host_path(guest_usrdir);
    if (host_info.empty()) return ret(ctx, ERR_ACCESS);
    std::error_code ec;
    std::filesystem::create_directories(host_info, ec);
    if (ec) {
        LOG_ERROR("cellGame", "cellGameCreateGameData: cannot create '%s' (%s)",
                  guest_info.c_str(), ec.message().c_str());
        return ret(ctx, ERR_ACCESS);
    }
    std::filesystem::create_directories(host_usrdir, ec);
    if (ec) {
        LOG_ERROR("cellGame", "cellGameCreateGameData: cannot create '%s' (%s)",
                  guest_usrdir.c_str(), ec.message().c_str());
        return ret(ctx, ERR_ACCESS);
    }

    if (info_ea) put_str(info_ea, guest_info, GAME_PATH_MAX);
    if (usrdir_ea) put_str(usrdir_ea, guest_usrdir, GAME_PATH_MAX);
    p.temp_host = host_info;
    p.sfo = vfs::Psf{};
    p.sfo.strings["CATEGORY"] = "GD";
    p.sfo.strings["TITLE_ID"] = gstr(init_ea + 128, SYSP_TITLEID_SIZE);
    p.sfo.strings["TITLE"] = gstr(init_ea, SYSP_TITLE_SIZE);
    p.sfo.strings["VERSION"] = gstr(init_ea + 140, SYSP_VERSION_SIZE);

    LOG_INFO("cellGame", "cellGameCreateGameData('%s') -> temporary '%s'",
             p.dir_name.c_str(), guest_info.c_str());
    ret(ctx, RET_OK);
}

/* cellGameGetParamInt(id, value)
 * refs/.../cellGame.cpp:1419-1460. Three integer keys only: PARENTAL_LEVEL (102),
 * RESOLUTION (103), SOUND_FORMAT (104) (refs/.../cellGame.h:97-99). An id outside
 * that set is INVALID_ID, and a key the SFO does not carry yields 0 -- the reference
 * reads psf::get_integer(perm.sfo, key, 0) and only warns.
 *
 * This title asks for PARENTAL_LEVEL (102) right after boot; the import used to be
 * unimplemented, and the title read the error code as its own value and walked into
 * cellGameContentErrorDialog(102, -41937664) -- the "Not enough free space" box that
 * ended the run. */
HLE_FUNC(cellGame, cellGameGetParamInt) {
    const uint32_t id = a32(ctx, 0);
    const uint32_t value_ea = a32(ctx, 1);
    if (!value_ea) return ret(ctx, ERR_PARAM);

    Permission& p = perm();
    if (p.mode == CheckMode::NotSet) {
        LOG_WARN("cellGame", "cellGameGetParamInt(%u): no Check established content permission", id);
        return ret(ctx, ERR_FAILURE);
    }
    const char* key = nullptr;
    if (id == 102) key = "PARENTAL_LEVEL";
    else if (id == 103) key = "RESOLUTION";
    else if (id == 104) key = "SOUND_FORMAT";
    if (!key) {
        LOG_WARN("cellGame", "cellGameGetParamInt: invalid id %u", id);
        return ret(ctx, ERR_INVALID_ID);
    }
    if (!vm::range_mapped(value_ea, 4)) return ret(ctx, ERR_PARAM);
    const uint32_t value = p.sfo.num(key);
    if (!value) LOG_INFO("cellGame", "cellGameGetParamInt(%u): key '%s' absent", id, key);
    vm::write32(value_ea, value);
    LOG_INFO("cellGame", "cellGameGetParamInt(%u) -> %u", id, value);
    ret(ctx, RET_OK);
}

/* cellGameGetSizeKB(size)
 * refs/.../cellGame.cpp:1630-1687. Reports the size of the GAMEDATA directory in
 * KiB, the directory cellGameDataCheck established. The reference zeroes the output
 * first, then walks the directory: an absent directory is CELL_OK with size 0, a
 * walk that fails on a present directory is ACCESS_ERROR.
 *
 * This title calls it on its boot path (import index 93, and cellGameDataCheck is
 * 92 right before it). It was unimplemented, so the title read whatever the output
 * slot held and its own "is there room" arithmetic went negative --
 * cellGameContentErrorDialog(102, -41937664), the "Not enough free space" box that
 * ended every run. -41937664 is exactly -(40*1024*1024 - 256), the free-space
 * constant this port reports, read out of a slot that was never written. */
HLE_FUNC(cellGame, cellGameGetSizeKB) {
    const uint32_t size_ea = a32(ctx, 0);
    if (!size_ea) return ret(ctx, ERR_PARAM);
    if (!vm::range_mapped(size_ea, 4)) return ret(ctx, ERR_PARAM);
    /* Always reset to 0 at start, is the reference's own comment. */
    vm::write32(size_ea, 0);

    Permission& p = perm();
    if (p.mode == CheckMode::NotSet) {
        LOG_WARN("cellGame", "cellGameGetSizeKB: no Check established content permission");
        return ret(ctx, ERR_FAILURE);
    }

    const std::string host =
        !p.temp_host.empty() ? p.temp_host : vfs::host_path(p.guest_dir);
    std::error_code ec;
    if (host.empty() || !fsys::exists(host, ec)) {
        /* refs/.../cellGame.cpp:1672-1675: a missing directory is CELL_OK, size 0. */
        LOG_INFO("cellGame", "cellGameGetSizeKB -> 0 (no directory at '%s')", p.guest_dir.c_str());
        ret(ctx, RET_OK);
        return;
    }

    uint64_t bytes = 0;
    bool bad = false;
    for (const auto& de : fsys::recursive_directory_iterator(host, ec)) {
        if (ec) { bad = true; break; }
        if (!de.is_regular_file(ec) || ec) continue;
        const auto n = de.file_size(ec);
        if (ec) continue;
        bytes += static_cast<uint64_t>(n);
    }
    if (bad || ec) {
        LOG_WARN("cellGame", "cellGameGetSizeKB: cannot walk '%s'", host.c_str());
        return ret(ctx, ERR_ACCESS);
    }
    const uint32_t kb = static_cast<uint32_t>(bytes / 1024);
    vm::write32(size_ea, kb);
    LOG_INFO("cellGame", "cellGameGetSizeKB -> %u KiB ('%s', %llu bytes)", kb, p.guest_dir.c_str(),
             static_cast<unsigned long long>(bytes));
    ret(ctx, RET_OK);
}

/* cellGameGetParamString(id, buf, bufsize)
 * refs/.../cellGame.cpp:1547-1591. */
HLE_FUNC(cellGame, cellGameGetParamString) {
    const uint32_t id = a32(ctx, 0);
    const uint32_t buf = a32(ctx, 1);
    const uint32_t bufsize = a32(ctx, 2);
    if (!buf || !bufsize) return ret(ctx, ERR_PARAM);

    Permission& p = perm();
    if (p.mode == CheckMode::NotSet) {
        LOG_WARN("cellGame", "cellGameGetParamString(%u): no Check established content permission", id);
        return ret(ctx, ERR_FAILURE);
    }
    const StringKey key = key_for(id);
    if (!key.name) {
        LOG_WARN("cellGame", "cellGameGetParamString: invalid id %u", id);
        return ret(ctx, ERR_INVALID_ID);
    }
    if (!key_supported(key, false, p.mode)) {
        LOG_INFO("cellGame", "cellGameGetParamString(%u): key '%s' not supported in this mode",
                 id, key.name);
        return ret(ctx, ERR_NOTSUPPORTED);
    }
    const std::string value = p.sfo.str(key.name);
    if (value.empty()) LOG_INFO("cellGame", "cellGameGetParamString(%u): key '%s' absent", id, key.name);
    put_str(buf, value, bufsize);
    LOG_INFO("cellGame", "cellGameGetParamString(%u) -> '%s'", id, value.c_str());
    ret(ctx, RET_OK);
}

/* cellGameSetParamString(id, buf)
 * refs/.../cellGame.cpp:1593-1628. Not in this title's 343-import table, but
 * part of the module and on the game-data creation path. */
HLE_FUNC(cellGame, cellGameSetParamString) {
    const uint32_t id = a32(ctx, 0);
    const uint32_t buf = a32(ctx, 1);
    if (!buf) return ret(ctx, ERR_PARAM);

    Permission& p = perm();
    if (p.mode == CheckMode::NotSet) return ret(ctx, ERR_FAILURE);
    const StringKey key = key_for(id);
    if (!key.name) return ret(ctx, ERR_INVALID_ID);
    if (!p.can_create || !key_supported(key, true, p.mode)) return ret(ctx, ERR_NOTSUPPORTED);
    p.sfo.strings[key.name] = gstr(buf, key.max);
    LOG_INFO("cellGame", "cellGameSetParamString(%u, '%s')", id, p.sfo.strings[key.name].c_str());
    ret(ctx, RET_OK);
}

/* cellGameContentErrorDialog(type, errNeedSizeKB, dirName)
 * refs/.../cellGame.cpp:1709-1757.
 *
 * The type set is validated first, then dirName must be NUL-terminated inside
 * 32 bytes, then the dialog opens. RPCS3 open_exit_dialog terminates the
 * application for the *_EXIT types; this runtime does not terminate a guest
 * for a dialog, so those types still raise the dialog and the log says the
 * termination was not acted upon. */
HLE_FUNC(cellGame, cellGameContentErrorDialog) {
    const uint32_t type = a32(ctx, 0);
    const int32_t need_kb = s32(ctx, 1);
    const uint32_t dir_ea = a32(ctx, 2);

    if (!content_error_type_valid(type)) {
        LOG_WARN("cellGame", "cellGameContentErrorDialog: invalid type %u", type);
        return ret(ctx, ERR_PARAM);
    }
    std::string name;
    if (dir_ea) {
        if (!has_nul(dir_ea, DIRNAME_SIZE)) return ret(ctx, ERR_PARAM);
        name = gstr(dir_ea, DIRNAME_SIZE);
    }

    char msg[160];
    switch (type) {
    case 0: std::snprintf(msg, sizeof msg, "Game data is corrupted."); break;
    case 1: std::snprintf(msg, sizeof msg, "HDD game data is corrupted."); break;
    case 2: std::snprintf(msg, sizeof msg, "Not enough free space (%d KB).", need_kb); break;
    case 100: std::snprintf(msg, sizeof msg, "Game data is corrupted. The application will be terminated."); break;
    case 101: std::snprintf(msg, sizeof msg, "HDD game data is corrupted. The application will be terminated."); break;
    default: std::snprintf(msg, sizeof msg, "Not enough free space. The application will be terminated."); break;
    }
    std::string text = msg;
    if (!name.empty()) text += "\n" + name;
    if (content_error_type_exits(type))
        LOG_WARN("cellGame",
                 "cellGameContentErrorDialog type %u asks for termination; this runtime does not terminate "
                 "a guest, showing the dialog instead",
                 type);
    LOG_WARN("cellGame", "cellGameContentErrorDialog(%u, %d, '%s')", type, need_kb, name.c_str());
    /* BUTTON_TYPE_OK, as the firmware content-error dialog
     * (refs/.../cellMsgDialog.h:26-52). */
    ret(ctx, msgdialog::open(2u << 4, text.c_str(), 0, 0));
}

/* cellGameGetDiscContentInfoUpdatePath(updatePath) -- the last cellGame import
 * without a handler, out of 11.
 *
 * refs/rpcs3/.../cellGame.cpp:1685-1695 answers CELL_OK after writing NOTHING:
 * it is a todo() followed by a null check. A caller therefore receives success
 * and an untouched buffer, and cannot tell the two apart -- the fake success
 * D-002 forbids, inherited from the reference rather than invented here.
 *
 * The honest answer is that this runtime has no update path to report: the
 * disc-content update it would name is a PSN concept and nothing here produces
 * one. CELL_GAME_ERROR_NOTSUPPORTED says that in the caller's own enum, which is
 * what matters -- a title branching on the cellGame codes understands it, where
 * ENOSYS (what an unhandled import used to get) is not a member of that enum at
 * all. */
HLE_FUNC(cellGame, cellGameGetDiscContentInfoUpdatePath) {
    const uint32_t update_path = a32(ctx, 0);
    if (!update_path || !vm::range_mapped(update_path, 1)) return ret(ctx, ERR_PARAM);
    LOG_INFO("cellGame", "cellGameGetDiscContentInfoUpdatePath: no disc-content update path -> NOTSUPPORTED");
    ret(ctx, ERR_NOTSUPPORTED);
}

}  // namespace hle
