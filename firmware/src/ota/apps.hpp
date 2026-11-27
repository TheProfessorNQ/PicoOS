#pragma once
#include "format.hpp"
#include <cstdio>
#include <ff.h>
#include <string_view>
namespace picoos::ota::apps {
inline FIL file;
inline DIR dirs[12];
inline FILINFO info;
inline char backup[316], cursor[310];
inline constexpr char tmp[] = "0:/picoos/ota.tmp";
inline bool read(FIL &f, void *data, unsigned n) {
    UINT got{};
    return f_read(&f, data, n, &got) == FR_OK && got == n;
}
inline bool id_matches(const char *path, const uint8_t *id, bool &same) {
    if (f_open(&file, path, FA_READ) != FR_OK)
        return false;
    uint8_t prefix[44];
    UINT got{};
    auto r = f_read(&file, prefix, sizeof(prefix), &got);
    same = r == FR_OK && got == sizeof(prefix) && !memcmp(prefix, "CAPP", 4) &&
           !memcmp(prefix + 28, id, 16);
    return f_close(&file) == FR_OK && r == FR_OK;
}
inline bool suffix(std::string_view name, std::string_view end) {
    if (name.size() < end.size())
        return false;
    name.remove_prefix(name.size() - end.size());
    for (size_t i = 0; i < end.size(); ++i) {
        char c = name[i];
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if (c != end[i])
            return false;
    }
    return true;
}
// Reuse an existing package location by UUID. A .capp.old beside it preserves
// that location across power loss between the two renames.
struct Record {
    char slug[33]{};
    uint8_t id[16]{}, digest[32]{};
    uint32_t start{}, length{};
    char destination[sizeof(cursor)]{};
    bool diagnostic{}, matches_installed{};
};
inline Record records[128];
inline unsigned count;
inline bool find(unsigned depth, unsigned &entries) {
    if (depth == std::size(dirs) || f_opendir(&dirs[depth], cursor) != FR_OK)
        return false;
    const auto base = strlen(cursor);
    bool ok = true;
    while (ok) {
        if (f_readdir(&dirs[depth], &info) != FR_OK) {
            ok = false;
            break;
        }
        if (!info.fname[0])
            break;
        if (!strcmp(info.fname, ".") || !strcmp(info.fname, ".."))
            continue;
        if (++entries > 8192) {
            ok = false;
            break;
        }
        const auto name = std::string_view(info.fname);
        if (base + 1 + name.size() >= sizeof(cursor)) {
            ok = false;
            break;
        }
        cursor[base] = '/';
        memcpy(cursor + base + 1, name.data(), name.size() + 1);
        if (info.fattrib & AM_DIR)
            ok = find(depth + 1, entries);
        else if (suffix(name, ".capp") || suffix(name, ".capp.old")) {
            const bool old = suffix(name, ".capp.old");
            if (f_open(&file, cursor, FA_READ) != FR_OK) {
                ok = false;
            } else {
                uint8_t prefix[44];
                UINT got{};
                const auto result = f_read(&file, prefix, sizeof(prefix), &got);
                ok = f_close(&file) == FR_OK && result == FR_OK;
                if (ok && got == sizeof(prefix) && !memcmp(prefix, "CAPP", 4)) {
                    if (old) cursor[strlen(cursor) - 4] = 0;
                    for (unsigned i = 0; i < count; ++i) {
                        auto &entry = records[i];
                        if (memcmp(entry.id, prefix + 28, sizeof(entry.id))) continue;
                        if (entry.destination[0] && strcmp(entry.destination, cursor))
                            ok = false;
                        else
                            strcpy(entry.destination, cursor);
                        break;
                    }
                }
            }
        }
        cursor[base] = 0;
    }
    return f_closedir(&dirs[depth]) == FR_OK && ok;
}
inline bool mkdir_ok(const char *path) {
    const auto r = f_mkdir(path);
    return r == FR_OK || r == FR_EXIST;
}
inline bool digest_file(const char *path, unsigned length, const uint8_t *digest, uint8_t *buf) {
    if (f_open(&file, path, FA_READ) != FR_OK)
        return false;
    calc::capp::Sha256 sha;
    bool ok = f_size(&file) == length;
    for (unsigned done = 0; ok && done < length;) {
        const auto n = std::min<uint32_t>(4096u, length - done);
        ok = read(file, buf, n);
        if (ok)
            sha.update({buf, n});
        done += n;
    }
    return f_close(&file) == FR_OK && ok && !memcmp(sha.finish().data(), digest, 32);
}
// Cache the verified descriptors, so card changes between verification and
// installation can never substitute a destination, package ID or digest.
inline bool authenticate_archive(FIL &archive, const Image &image, uint8_t *buf) {
    calc::capp::Sha256 archive_hash;
    auto take = [&](void *p, unsigned length) {
        if (!read(archive, p, length))
            return false;
        archive_hash.update({static_cast<uint8_t *>(p), length});
        return true;
    };
    uint8_t num[2];
    if (!take(num, 2) || num[1] || !num[0] || num[0] > 128)
        return false;
    count = num[0];
    for (unsigned i = 0; i < count; ++i) {
        auto &entry = records[i];
        uint8_t rec[54];
        if (!take(rec, sizeof(rec)) || rec[0] > 1 || !rec[1] || rec[1] > 32 || !take(entry.slug, rec[1]))
            return false;
        entry.slug[rec[1]] = 0;
        for (unsigned j = 0; j < rec[1]; ++j) {
            char c = entry.slug[j];
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
                return false;
        }
        entry.diagnostic = rec[0];
        entry.length = le32(rec + 2);
        entry.start = f_tell(&archive);
        memcpy(entry.id, rec + 6, 16);
        memcpy(entry.digest, rec + 22, 32);
        for (unsigned j = 0; j < i; ++j)
            if (!memcmp(records[j].id, entry.id, 16) || !strcmp(records[j].slug, entry.slug))
                return false;
        if (entry.length < 44 || entry.length > f_size(&archive) - entry.start)
            return false;
        calc::capp::Sha256 package_hash;
        for (unsigned done = 0; done < entry.length;) {
            unsigned n = std::min<uint32_t>(4096u, entry.length - done);
            if (!take(buf, n) || (!done && (memcmp(buf, "CAPP", 4) || memcmp(buf + 28, entry.id, 16))))
                return false;
            package_hash.update({buf, n});
            done += n;
        }
        if (memcmp(package_hash.finish().data(), entry.digest, 32))
            return false;
    }
    return f_tell(&archive) == f_size(&archive) && archive_hash.finish() == image.app_digest;
}
// Plan uses the same destinations and file identities as the apply pass.
inline bool install(FIL &archive, uint8_t *buf,bool preflight) {
    uint64_t available=0;
    uint32_t cluster=1;
    auto allocation=[&](uint32_t size){return ((uint64_t(size)+cluster-1)/cluster)*cluster;};
    if(preflight){
        DWORD free_clusters{};FATFS* fs{};
        if(f_getfree("0:",&free_clusters,&fs)!=FR_OK || !fs || !fs->csize)return false;
        cluster=uint32_t(fs->csize)*512;
        available=uint64_t(free_clusters)*cluster;
        if(f_stat(tmp,&info)==FR_OK && !(info.fattrib&AM_DIR))available+=allocation(info.fsize);
    }
    if (!mkdir_ok("0:/apps"))
        return false;
    if (preflight) {
        // Recovery exclusively owns this mounted volume for the installation.
        // Rebuild the in-memory plan on every attempt, including after reset.
        for (unsigned i = 0; i < count; ++i) {
            records[i].destination[0] = 0;
            records[i].matches_installed = false;
        }
        strcpy(cursor, "0:/apps");
        unsigned entries = 0;
        if (!find(0, entries)) return false;
    }
    for (unsigned i = 0; i < count; ++i) {
        auto &entry = records[i];
        const auto len = entry.length, start = entry.start;
        const auto id = entry.id, digest = entry.digest;
        if (f_lseek(&archive, start) != FR_OK)
            return false;
        auto &target = entry.destination;
        if (!target[0]) {
            if (entry.diagnostic && !mkdir_ok("0:/apps/Diagnostics"))
                return false;
            std::snprintf(target, sizeof(target), "0:/apps/%s%s.capp",
                          entry.diagnostic ? "Diagnostics/" : "", entry.slug);
        }
        std::snprintf(backup, sizeof(backup), "%s.old", target);
        auto state = f_stat(target,&info);
        const auto prior_size=state==FR_OK?info.fsize:0;
        auto old=f_stat(backup,&info);
        const auto backup_size=old==FR_OK?info.fsize:0;
        if ((state != FR_OK && state != FR_NO_FILE) || (old != FR_OK && old != FR_NO_FILE))
            return false;
        bool same = false;
        if (old == FR_OK && (!id_matches(backup, id, same) || !same))
            return false;
        if (state == FR_OK) {
            if (!id_matches(target, id, same) || !same)
                return false;
            if (preflight)
                entry.matches_installed = digest_file(target, len, digest, buf);
            if (entry.matches_installed && prior_size == len) {
                if (preflight)available+=allocation(backup_size);
                if (!preflight && old == FR_OK && f_unlink(backup) != FR_OK)
                    return false;
                if (f_lseek(&archive, start + len) != FR_OK)
                    return false;
                continue;
            }
            if (old == FR_OK)
                return false;
        }
        if(preflight){
            auto needed=allocation(len);
            if(needed>available)return false;
            available=available-needed+allocation(prior_size)+allocation(backup_size);
            if(f_lseek(&archive,start+len)!=FR_OK)return false;
            continue;
        }
        auto removed = f_unlink(tmp);
        if ((removed != FR_OK && removed != FR_NO_FILE) ||
            f_open(&file, tmp, FA_CREATE_NEW | FA_WRITE) != FR_OK)
            return false;
        bool ok = true;
        calc::capp::Sha256 sha;
        for (unsigned done = 0; done < len && ok;) {
            const auto n = std::min<uint32_t>(4096u, len - done);
            UINT wrote{};
            ok = read(archive, buf, n) &&
                 (done || (!memcmp(buf, "CAPP", 4) && !memcmp(buf + 28, id, 16))) &&
                 f_write(&file, buf, n, &wrote) == FR_OK && wrote == n;
            if (ok)
                sha.update({buf, n});
            done += n;
        }
        if (f_close(&file) != FR_OK || !ok || memcmp(sha.finish().data(), digest, 32) ||
            !digest_file(tmp, len, digest, buf))
            return false;
        if (state == FR_OK && f_rename(target, backup) != FR_OK)
            return false;
        if (f_rename(tmp, target) != FR_OK)
            return false;
        if ((old == FR_OK || state == FR_OK) && f_unlink(backup) != FR_OK)
            return false;
    }
    return f_tell(&archive) == f_size(&archive);
}
} // namespace picoos::ota::apps
